// SPDX-License-Identifier: GPL-3.0-only
#include "SkinView.h"

#include <QDragEnterEvent>
#include <QDropEvent>
#include <QEnterEvent>
#include <QFileInfo>
#include <QFont>
#include <QFontMetrics>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPolygonF>
#include <QTimer>
#include <QTransform>
#include <QUrl>
#include <QVector>
#include <QtMath>

#include <algorithm>

namespace {

// Model units follow the vanilla skin: legs 12, body 12, head 8. The camera
// looks at the middle of the body from a fixed distance, so a 140 lp widget
// shows the whole character at roughly 120 lp.
constexpr float kCameraDistance = 48.0f;
constexpr float kLookAtY = 16.0f;
constexpr float kWalkCycleSeconds = 1.6f;

// Interaction numbers from design 7.2.4: 0.35 deg/lp, a 3 lp click threshold,
// 3 s without interaction before the angle eases back over 1.2 s.
constexpr float kDegreesPerLp = 0.35f;
constexpr float kPitchDegreesPerLp = 0.28f;
constexpr float kClickThresholdLp = 3.0f;
constexpr double kIdleSeconds = 3.0;
constexpr double kReturnSeconds = 1.2;

// Two-axis rotation: pitch is a camera tilt, clamped so the ground plane never
// becomes visible. The spin after a release decays by 10% per 16 ms frame and
// is hard-capped so the character always comes to rest.
constexpr float kPitchLimit = 28.0f;
constexpr float kMaxSpinDegreesPerSecond = 260.0f;
constexpr double kSpinDecayPerFrame = 0.90;
constexpr double kMaxSpinSeconds = 1.5;
constexpr float kSpinStopVelocity = 1.2f; // deg/s, below this the spin is over

// The outer skin layer sits half a model unit proud of the base box on every
// axis, which is the vanilla hat/jacket offset at this scale.
constexpr float kOverlayInflate = 1.0f;

const QColor kDefaultHead(QStringLiteral("#C8977D"));
const QColor kDefaultBody(QStringLiteral("#2F8F86"));
const QColor kDefaultArms(QStringLiteral("#3C9C92"));
const QColor kDefaultLegs(QStringLiteral("#3C3F73"));

double smoothStep(double t)
{
    t = qBound(0.0, t, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

// A skin drop is exactly one local .png file. Everything else (a folder, a
// remote URL, a multi-file selection, a renamed bitmap) is rejected before any
// decoding, so the drop path cannot become an upload of the wrong thing.
bool dropSkinPath(const QMimeData *mime, QString *path)
{
    if (mime == nullptr || !mime->hasUrls())
        return false;
    const QList<QUrl> urls = mime->urls();
    if (urls.size() != 1 || !urls.first().isLocalFile())
        return false;
    const QString local = urls.first().toLocalFile();
    if (!local.endsWith(QLatin1String(".png"), Qt::CaseInsensitive))
        return false;
    if (!QFileInfo(local).isFile())
        return false;
    if (path != nullptr)
        *path = local;
    return true;
}

} // namespace

SkinView::SkinView(QWidget *parent)
    : QWidget(parent)
    , m_timer(new QTimer(this))
    , m_headColor(kDefaultHead)
    , m_bodyColor(kDefaultBody)
    , m_armColor(kDefaultArms)
    , m_legColor(kDefaultLegs)
{
    setObjectName(QStringLiteral("skinView"));
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_OpaquePaintEvent, false);
    setCursor(Qt::OpenHandCursor);
    setMouseTracking(true);
    setAcceptDrops(true);
    setToolTip(tr("Húzd el a karaktert a forgatáshoz, ejts rá egy .png skint, vagy kattints a skin szerkesztéséhez."));
    setFocusPolicy(Qt::NoFocus);

    m_timer->setInterval(16);
    connect(m_timer, &QTimer::timeout, this, [this]() {
        advanceAnimation(m_timer->interval() / 1000.0);
        update();
        syncTimer();
    });
}

QSize SkinView::sizeHint() const
{
    return QSize(360, 500);
}

void SkinView::setUiScale(qreal scale)
{
    const qreal bounded = qBound(0.75, scale, 1.8);
    if (qFuzzyCompare(bounded, m_uiScale))
        return;
    m_uiScale = bounded;
    update();
}

qreal SkinView::uiScale() const
{
    return m_uiScale;
}

void SkinView::setNameTag(const QString &text)
{
    if (m_nameTag == text)
        return;
    m_nameTag = text;
    update();
}

QString SkinView::nameTag() const
{
    return m_nameTag;
}

void SkinView::setNameTagVisible(bool visible)
{
    if (m_nameTagVisible == visible)
        return;
    m_nameTagVisible = visible;
    update();
}

void SkinView::setSkinImage(const QImage &image)
{
    // Only the two vanilla layouts have a defined UV table; anything else is
    // ignored instead of sampling the wrong pixels.
    if (image.isNull() || image.width() != 64
        || (image.height() != 64 && image.height() != 32))
        return;
    m_skin = image;
    m_hasSkin = true;
    m_legacySkin = image.height() < 64;
    update();
}

bool SkinView::hasSkinImage() const
{
    return m_hasSkin;
}

void SkinView::setYawDegrees(float degrees)
{
    m_yaw = degrees;
    // Direct manipulation also cancels a running idle return.
    m_idleSeconds = 0.0;
    m_returning = false;
    syncTimer();
    update();
}

float SkinView::yawDegrees() const
{
    return m_yaw;
}

void SkinView::setPitchDegrees(float degrees)
{
    m_pitch = qBound(-kPitchLimit, degrees, kPitchLimit);
    // Direct manipulation also cancels a running idle return.
    m_idleSeconds = 0.0;
    m_returning = false;
    m_spinning = false;
    syncTimer();
    update();
}

float SkinView::pitchDegrees() const
{
    return m_pitch;
}

void SkinView::setWalking(bool walking)
{
    m_walking = walking;
    syncTimer();
    update();
}

bool SkinView::isWalking() const
{
    // The stored flag is the caller's wish; reduced motion parks the character
    // without losing that wish, so turning the switch back on resumes the walk.
    return m_walking && !m_reducedMotion;
}

void SkinView::setReducedMotion(bool reduced)
{
    if (m_reducedMotion == reduced)
        return;
    m_reducedMotion = reduced;
    if (m_reducedMotion) {
        // Park the character: freeze the walk phase, drop any inertia and stop
        // the idle return instead of easing it. m_walking keeps the caller's
        // wish so the walk resumes when the switch goes back off.
        m_yawVelocity = 0.0f;
        m_pitchVelocity = 0.0f;
        m_spinning = false;
        m_spinSeconds = 0.0;
        m_returning = false;
        m_returnSeconds = 0.0;
        m_idleSeconds = 0.0;
    }
    syncTimer();
    update();
}

bool SkinView::reducedMotion() const
{
    return m_reducedMotion;
}

void SkinView::advanceAnimation(double seconds)
{
    // Reduced motion: no self-running animation at all. The manual drag is the
    // only way the character moves.
    if (m_reducedMotion)
        return;

    const double cycle = seconds / kWalkCycleSeconds;
    m_phase += static_cast<float>(cycle * 2.0 * M_PI);
    if (m_phase > static_cast<float>(2.0 * M_PI))
        m_phase -= static_cast<float>(2.0 * M_PI);

    // The idle countdown and the return are advanced here too, so the tests
    // never wait on wall time and a resumed window cannot jump.
    if (m_dragging || seconds < 0.0)
        return;

    // Inertia: after a release the last angular velocity decays, so the
    // character keeps turning for a moment instead of stopping dead. The idle
    // countdown restarts only once the spin has settled.
    if (m_spinning) {
        double left = seconds;
        while (left > 0.0) {
            const double step = qMin(left, 0.05);
            const double decay = qPow(kSpinDecayPerFrame, step * 60.0);
            m_yawVelocity = static_cast<float>(m_yawVelocity * decay);
            m_pitchVelocity = static_cast<float>(m_pitchVelocity * decay);
            m_yaw += m_yawVelocity * static_cast<float>(step);
            m_pitch = qBound(-kPitchLimit,
                             m_pitch + m_pitchVelocity * static_cast<float>(step), kPitchLimit);
            if (qAbs(m_pitch) >= kPitchLimit - 0.001f)
                m_pitchVelocity = 0.0f;
            m_spinSeconds += step;
            left -= step;
            if (qAbs(m_yawVelocity) < kSpinStopVelocity
                && qAbs(m_pitchVelocity) < kSpinStopVelocity)
                break;
            if (m_spinSeconds >= kMaxSpinSeconds)
                break;
        }
        if (qAbs(m_yawVelocity) < kSpinStopVelocity
            && qAbs(m_pitchVelocity) < kSpinStopVelocity)
            m_yawVelocity = m_pitchVelocity = 0.0f;
        if (m_spinSeconds >= kMaxSpinSeconds)
            m_yawVelocity = m_pitchVelocity = 0.0f;
        if (m_yawVelocity == 0.0f && m_pitchVelocity == 0.0f) {
            m_spinning = false;
            m_spinSeconds = 0.0;
            m_idleSeconds = 0.0;
        }
        return;
    }

    double remaining = seconds;
    if (!m_returning) {
        const double toThreshold = kIdleSeconds - m_idleSeconds;
        if (remaining < toThreshold) {
            m_idleSeconds += remaining;
            return;
        }
        m_idleSeconds = kIdleSeconds;
        remaining -= qMax(0.0, toThreshold);
        if (qAbs(m_yaw) < 0.0001f && qAbs(m_pitch) < 0.0001f)
            return; // already at rest, nothing to ease
        m_returning = true;
        m_returnFromYaw = m_yaw;
        m_returnFromPitch = m_pitch;
        m_returnSeconds = 0.0;
    }

    m_returnSeconds = qMin(kReturnSeconds, m_returnSeconds + remaining);
    const double t = m_returnSeconds / kReturnSeconds;
    const float eased = static_cast<float>(1.0 - smoothStep(t));
    m_yaw = m_returnFromYaw * eased;
    m_pitch = m_returnFromPitch * eased;
    if (m_returnSeconds >= kReturnSeconds) {
        m_yaw = 0.0f;
        m_pitch = 0.0f;
        m_returning = false;
        m_returnSeconds = 0.0;
    }
}

float SkinView::walkPhase() const
{
    return m_phase;
}

void SkinView::setOutlineColor(const QColor &color)
{
    if (!color.isValid() || m_outlineColor == color)
        return;
    m_outlineColor = color;
    if (m_hovered)
        update();
}

bool SkinView::isHovered() const
{
    return m_hovered;
}

void SkinView::setHovered(bool hovered)
{
    if (m_hovered == hovered)
        return;
    m_hovered = hovered;
    update();
}

void SkinView::setHoveredForTesting(bool hovered)
{
    setHovered(hovered);
}

bool SkinView::needsTimer() const
{
    // With reduced motion the widget never animates by itself, so it must not
    // keep a 60 fps timer alive either.
    if (m_reducedMotion)
        return false;
    // A parked window must not spin: the timer only runs for a walk, a drag,
    // inertia or a pending idle return.
    return m_walking || m_dragging || m_spinning || m_returning || qAbs(m_yaw) > 0.0001f
           || qAbs(m_pitch) > 0.0001f;
}

void SkinView::syncTimer()
{
    if (m_timer == nullptr)
        return;
    if (isVisible() && needsTimer())
        m_timer->start();
    else
        m_timer->stop();
}

void SkinView::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    syncTimer();
}

void SkinView::hideEvent(QHideEvent *event)
{
    m_timer->stop();
    QWidget::hideEvent(event);
}

void SkinView::enterEvent(QEnterEvent *event)
{
    setHovered(true);
    QWidget::enterEvent(event);
}

void SkinView::leaveEvent(QEvent *event)
{
    if (!m_dragging)
        setHovered(false);
    QWidget::leaveEvent(event);
}

void SkinView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragging = true;
        m_pressed = true;
        m_moved = false;
        m_pressPosition = event->pos();
        m_lastMouse = event->pos();
        m_lastMouseMs = event->timestamp();
        m_yawVelocity = 0.0f;
        m_pitchVelocity = 0.0f;
        m_spinning = false;
        m_spinSeconds = 0.0;
        m_idleSeconds = 0.0;
        m_returning = false;
        setCursor(Qt::ClosedHandCursor);
        syncTimer();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void SkinView::mouseMoveEvent(QMouseEvent *event)
{
    if (m_dragging) {
        const int dx = event->pos().x() - m_lastMouse.x();
        const int dy = event->pos().y() - m_lastMouse.y();
        const int ms = qMax(8, static_cast<int>(event->timestamp() - m_lastMouseMs));
        m_lastMouse = event->pos();
        m_lastMouseMs = event->timestamp();

        m_yaw += dx * kDegreesPerLp;
        m_pitch = qBound(-kPitchLimit, m_pitch + dy * kPitchDegreesPerLp, kPitchLimit);
        // Screen-space velocity for the release spin, capped so a fast flick
        // cannot turn into a five-second carousel.
        m_yawVelocity = qBound(-kMaxSpinDegreesPerSecond, dx * kDegreesPerLp * 1000.0f / ms,
                               kMaxSpinDegreesPerSecond);
        m_pitchVelocity = qBound(-kMaxSpinDegreesPerSecond,
                                 dy * kPitchDegreesPerLp * 1000.0f / ms,
                                 kMaxSpinDegreesPerSecond);

        if (!m_moved && (event->pos() - m_pressPosition).manhattanLength() > 3)
            m_moved = true;
        m_idleSeconds = 0.0;
        m_returning = false;
        update();
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void SkinView::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && m_pressed) {
        m_pressed = false;
        m_dragging = false;
        setCursor(Qt::OpenHandCursor);
        m_idleSeconds = 0.0;
        m_returning = false;

        const bool click = !m_moved
                           && (event->pos() - m_pressPosition).manhattanLength()
                                  <= qRound(kClickThresholdLp);
        // A click is not a flick: no inertia, and the editor opens instead.
        if (click) {
            m_yawVelocity = 0.0f;
            m_pitchVelocity = 0.0f;
            m_spinning = false;
        } else if (!m_reducedMotion
                   && (qAbs(m_yawVelocity) >= kSpinStopVelocity
                       || qAbs(m_pitchVelocity) >= kSpinStopVelocity)) {
            m_spinning = true;
            m_spinSeconds = 0.0;
        } else {
            m_yawVelocity = 0.0f;
            m_pitchVelocity = 0.0f;
        }

        syncTimer();
        update();

        event->accept();
        if (click)
            emit clicked();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

float SkinView::swingForPhase(float phase, float amount)
{
    return qSin(phase) * amount;
}

SkinView::Vec3 SkinView::rotateX(const Vec3 &point, const Vec3 &pivot, float angle)
{
    const float y = point.y - pivot.y;
    const float z = point.z - pivot.z;
    const float c = qCos(angle);
    const float s = qSin(angle);
    return Vec3{point.x, pivot.y + y * c - z * s, pivot.z + y * s + z * c};
}

SkinView::Vec3 SkinView::rotateY(const Vec3 &point, float angle)
{
    const float c = qCos(angle);
    const float s = qSin(angle);
    return Vec3{point.x * c + point.z * s, point.y, -point.x * s + point.z * c};
}

QPointF SkinView::project(const Vec3 &point) const
{
    const float focal = width() > height() ? height() * 1.15f : width() * 1.15f;
    const float depth = point.z + kCameraDistance;
    if (depth < 1.0f)
        return QPointF(width() * 0.5, height() * 0.5);
    return QPointF(width() * 0.5 + point.x * focal / depth,
                   height() * 0.55 - (point.y - kLookAtY) * focal / depth);
}

QColor SkinView::shade(const QColor &base, float factor)
{
    return QColor(qBound(0, qRound(base.red() * factor), 255),
                  qBound(0, qRound(base.green() * factor), 255),
                  qBound(0, qRound(base.blue() * factor), 255), base.alpha());
}

QVector<SkinView::Part> SkinView::parts() const
{
    const float legSwing = swingForPhase(m_phase, 0.55f);
    const float armSwing = swingForPhase(m_phase, 0.45f);
    QVector<Part> list;
    // Vanilla uv origins. The body faces the camera (+z); therefore the box at
    // +x is the model's left side, and the one at -x is its right side.
    list.append(Part{Vec3{-2, 12, 0}, Vec3{-2, 6, 0}, Vec3{4, 12, 4}, legSwing, m_legColor,
                     false, 0, 16, 0, 16, false, 0, 32, true}); // right leg
    list.append(Part{Vec3{2, 12, 0}, Vec3{2, 6, 0}, Vec3{4, 12, 4}, -legSwing, m_legColor,
                     false, 16, 48, 0, 16, true, 16, 48, true}); // left leg
    list.append(Part{Vec3{0, 12, 0}, Vec3{0, 18, 0}, Vec3{8, 12, 4}, 0.0f, m_bodyColor,
                     false, 16, 16, 16, 16, false, 16, 32, true}); // body
    list.append(Part{Vec3{-6, 24, 0}, Vec3{-6, 18, 0}, Vec3{4, 12, 4}, -armSwing, m_armColor,
                     false, 40, 16, 40, 16, false, 40, 32, true}); // right arm
    list.append(Part{Vec3{6, 24, 0}, Vec3{6, 18, 0}, Vec3{4, 12, 4}, armSwing, m_armColor,
                     false, 32, 48, 40, 16, true, 32, 48, true}); // left arm
    list.append(Part{Vec3{0, 24, 0}, Vec3{0, 28, 0}, Vec3{8, 8, 8}, 0.0f, m_headColor,
                     true, 0, 0, 0, 0, false, 32, 0, true}); // head
    return list;
}

bool SkinView::faceTexture(int u, int v, int faceIndex, int w, int h, int d, int width,
                           int height, bool mirror, QPointF (&out)[4])
{
    // Vanilla unwrap: front, right, left, back, top and bottom, in the order of
    // the projected face table in paintEvent().
    struct Rect
    {
        int u, v, w, h;
    };
    const Rect rects[6] = {
        {u + d, v + d, w, h},      // front
        {u, v + d, d, h},          // right
        {u + d + w, v + d, d, h},  // left
        {u + 2 * d + w, v + d, w, h}, // back
        {u + d, v, w, d},          // top
        {u + d + w, v, w, d},      // bottom
    };
    if (faceIndex < 0 || faceIndex >= 6)
        return false;
    const Rect rect = rects[faceIndex];

    // A partial or odd image cannot supply this face; the palette fills in.
    if (rect.u < 0 || rect.v < 0 || rect.u + rect.w > width || rect.v + rect.h > height)
        return false;

    // The corner order matches the box corners in the raw face table: the
    // bottom edge first, then the top edge. Mirrored limbs flip u in-place.
    out[0] = QPointF(rect.u, rect.v + rect.h);
    out[1] = QPointF(rect.u + rect.w, rect.v + rect.h);
    out[2] = QPointF(rect.u + rect.w, rect.v);
    out[3] = QPointF(rect.u, rect.v);
    if (mirror) {
        const qreal axis = rect.u + rect.w / 2.0;
        for (QPointF &point : out)
            point.setX(2.0 * axis - point.x());
    }
    return true;
}

void SkinView::appendPartFaces(QVector<Face> &faces, const Part &part, float inflate,
                               bool overlay, float yawRadians, float headYaw,
                               float pitchRadians) const
{
    const Vec3 size{qMax(0.5f, part.size.x + inflate), qMax(0.5f, part.size.y + inflate),
                    qMax(0.5f, part.size.z + inflate)};
    const float x0 = part.center.x - size.x / 2.0f;
    const float x1 = part.center.x + size.x / 2.0f;
    const float y0 = part.center.y - size.y / 2.0f;
    const float y1 = part.center.y + size.y / 2.0f;
    const float z0 = part.center.z - size.z / 2.0f;
    const float z1 = part.center.z + size.z / 2.0f;

    struct RawFace
    {
        Vec3 p[4];
        float nx, ny, nz;
    };
    const RawFace raw[6] = {
        {{{x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}}, 0, 0, 1},
        {{{x1, y0, z1}, {x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1}}, 1, 0, 0},
        {{{x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0}}, -1, 0, 0},
        {{{x1, y0, z0}, {x0, y0, z0}, {x0, y1, z0}, {x1, y1, z0}}, 0, 0, -1},
        {{{x0, y1, z1}, {x1, y1, z1}, {x1, y1, z0}, {x0, y1, z0}}, 0, 1, 0},
        {{{x0, y0, z0}, {x1, y0, z0}, {x1, y0, z1}, {x0, y0, z1}}, 0, -1, 0},
    };

    // The unwrap rectangles always follow the base box size, never the inflated
    // geometry, or the outer layer would sample the neighbouring skin regions.
    const int w = qRound(part.size.x);
    const int h = qRound(part.size.y);
    const int d = qRound(part.size.z);
    const int u = overlay ? part.overlayU : (m_legacySkin ? part.legacyU : part.textureU);
    const int v = overlay ? part.overlayV : (m_legacySkin ? part.legacyV : part.textureV);
    const bool mirror = !overlay && m_legacySkin && part.legacyMirror;
    // A legacy 64x32 skin has no outer layer at all.
    const bool wantsTexture = !overlay || !m_legacySkin;

    for (int faceIndex = 0; faceIndex < 6; ++faceIndex) {
        const RawFace &rawFace = raw[faceIndex];
        Face out;
        float depth = 0.0f;
        for (int i = 0; i < 4; ++i) {
            Vec3 point = rotateX(rawFace.p[i], part.pivot, part.swing);
            if (part.isHead) {
                // The head looks slightly towards the middle of the screen.
                point = rotateY(point, headYaw);
            }
            point = rotateY(point, yawRadians);
            if (pitchRadians != 0.0f)
                point = rotateX(point, Vec3{0.0f, 18.0f, 0.0f}, pitchRadians);
            depth += point.z;
            out.points[i] = project(point);
        }
        out.depth = depth / 4.0f + (overlay ? 0.01f : 0.0f); // outer layer wins ties
        out.overlay = overlay;

        // Light from the upper left, front. Normals rotate with the model.
        const Vec3 normal = rotateY(Vec3{rawFace.nx, rawFace.ny, rawFace.nz}, yawRadians);
        const float lambert =
            qMax(0.0f, normal.x * -0.30f + normal.y * 0.62f + normal.z * 0.72f);
        out.factor = 0.68f + 0.42f * lambert;
        out.color = shade(part.color, out.factor);

        if (!wantsTexture)
            continue;
        out.textured = m_hasSkin
                       && faceTexture(u, v, faceIndex, w, h, d, m_skin.width(), m_skin.height(),
                                      mirror, out.uv);
        // The outer layer is texture or nothing: a solid block would read as a
        // brick hat instead of the pixel art the player drew.
        if (overlay && !out.textured)
            continue;
        faces.append(out);
    }
}

void SkinView::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    // Skin art is pixel art: nearest-neighbour sampling, never smoothing.
    painter.setRenderHint(QPainter::SmoothPixmapTransform, false);

    QVector<Face> faces;
    faces.reserve(72);

    const float yawRadians = qDegreesToRadians(m_yaw);
    const float headYaw = qDegreesToRadians(8.0f);
    const float pitchRadians = qDegreesToRadians(m_pitch);

    for (const Part &part : parts()) {
        appendPartFaces(faces, part, 0.0f, false, yawRadians, headYaw, pitchRadians);
        // Vanilla 1.8 outer layer: hat, jacket, sleeves and pant legs, half a
        // model unit proud of the base box, depth sorted with everything else.
        if (part.hasOverlay && !m_legacySkin)
            appendPartFaces(faces, part, kOverlayInflate, true, yawRadians, headYaw,
                            pitchRadians);
    }

    // Painter's algorithm. Stable, so equal depths keep the build order and the
    // overlay bias always wins its tie against the base face it covers.
    std::stable_sort(faces.begin(), faces.end(), [](const Face &a, const Face &b) {
        return a.depth < b.depth;
    });

    for (const Face &face : faces) {
        QPolygonF polygon;
        polygon << face.points[0] << face.points[1] << face.points[2] << face.points[3];
        paintFace(painter, face, polygon);
    }

    if (m_nameTagVisible && !m_nameTag.isEmpty())
        paintNameTag(painter, yawRadians, headYaw, pitchRadians);

    // Hover: one hairline rounded outline, no fill, no box.
    if (m_hovered) {
        QPen pen(m_outlineColor);
        pen.setWidthF(1.0);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 10.0, 10.0);
    }
}

void SkinView::paintNameTag(QPainter &painter, float yawRadians, float headYaw,
                            float pitchRadians)
{
    // Anchor on the centre of the head's top face, transformed by the same yaw
    // and pitch as the geometry, so the tag stays glued to the character and
    // does not float in a fixed screen spot.
    Vec3 anchor{0.0f, 32.5f, 0.0f};
    anchor = rotateY(anchor, headYaw);
    anchor = rotateY(anchor, yawRadians);
    const QPointF projected = project(rotateX(anchor, Vec3{0.0f, 18.0f, 0.0f}, pitchRadians));

    QFont font = painter.font();
    const int pixelSize = qBound(10, qRound(height() / 26.0 * m_uiScale), 22);
    font.setPixelSize(pixelSize);
    font.setWeight(QFont::DemiBold);
    painter.setFont(font);
    const QFontMetrics metrics(font);

    const int maxWidth = qMax(40, width() - 24);
    const QString text = metrics.elidedText(m_nameTag, Qt::ElideRight, maxWidth);
    const int textWidth = metrics.horizontalAdvance(text);
    const int padX = qMax(6, pixelSize / 2);
    const int padY = qMax(3, pixelSize / 4);
    // Keep the plate clear of the visible top face: a tag touching the head
    // reads as clipped, especially while the character turns.
    const qreal gap = qMax(6.0, pixelSize * 0.7);
    const qreal plateHeight = metrics.height() + padY * 2.0;
    const QRectF plate(-textWidth / 2.0 - padX, -gap - plateHeight,
                       textWidth + padX * 2.0, plateHeight);

    // A nametag in game is a black translucent plate with white text. The tilt
    // follows a damped share of the head angle so it stays readable.
    const float tilt = qBound(-14.0f, qRadiansToDegrees(headYaw + yawRadians) * 0.5f, 14.0f);

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.translate(projected);
    painter.rotate(tilt);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0, 0, 0, 102));
    painter.drawRoundedRect(plate, 4.0, 4.0);

    const QRectF textRect = plate.adjusted(padX, padY, -padX, -padY);
    painter.setPen(QColor(0, 0, 0, 160));
    painter.drawText(textRect.translated(1.0, 1.0), Qt::AlignCenter, text);
    painter.setPen(QColor(255, 255, 255));
    painter.drawText(textRect, Qt::AlignCenter, text);
    painter.restore();
}

void SkinView::paintFace(QPainter &painter, const Face &face, const QPolygonF &polygon)
{
    if (!face.textured) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(face.color);
        painter.drawPolygon(polygon);
        return;
    }

    QTransform transform;
    QPolygonF source;
    source.reserve(4);
    for (const QPointF &point : face.uv)
        source.append(point);
    const bool mapped = QTransform::quadToQuad(source, polygon, transform);
    if (!mapped) {
        if (face.overlay)
            return; // never paint a solid block for a transparent layer
        painter.setPen(Qt::NoPen);
        painter.setBrush(face.color);
        painter.drawPolygon(polygon);
        return;
    }

    QPainterPath clip;
    clip.addPolygon(polygon);
    clip.closeSubpath();

    // The whole skin is mapped and the face polygon clips it; the transform is
    // set for this face only, the clip stays in device space.
    painter.save();
    painter.setClipPath(clip);
    painter.setTransform(transform, false);
    painter.drawImage(QPointF(0.0, 0.0), m_skin);
    painter.restore();

    // The outer layer is plain alpha: its transparent pixels must let the base
    // skin through, so it never gets the multiply shade below.
    if (face.overlay)
        return;

    // The per-face shade is a translucent multiply overlay, so the same light
    // reads on textured faces as on the palette fallback.
    const int level = qBound(0, qRound(face.factor * 255.0f), 255);
    painter.save();
    painter.setClipPath(clip);
    painter.setCompositionMode(QPainter::CompositionMode_Multiply);
    painter.fillPath(clip, QColor(level, level, level));
    painter.restore();
}

void SkinView::dragEnterEvent(QDragEnterEvent *event)
{
    QString path;
    if (dropSkinPath(event->mimeData(), &path)) {
        setCursor(Qt::DragCopyCursor);
        event->acceptProposedAction();
        return;
    }
    event->ignore();
}

void SkinView::dragMoveEvent(QDragMoveEvent *event)
{
    QString path;
    if (dropSkinPath(event->mimeData(), &path))
        event->acceptProposedAction();
    else
        event->ignore();
}

void SkinView::dropEvent(QDropEvent *event)
{
    QString path;
    if (!dropSkinPath(event->mimeData(), &path)) {
        event->ignore();
        return;
    }
    setCursor(Qt::OpenHandCursor);
    event->acceptProposedAction();
    // The window opens the editor and loads the preview; uploading still needs
    // an explicit Feltöltés click.
    emit skinDropped(path);
}
