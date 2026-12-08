// SPDX-License-Identifier: GPL-3.0-only
#include "SkinView.h"

#include <QEnterEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPolygonF>
#include <QTimer>
#include <QTransform>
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
// 3 s without interaction before the yaw eases back over 1.2 s.
constexpr float kDegreesPerLp = 0.35f;
constexpr float kClickThresholdLp = 3.0f;
constexpr double kIdleSeconds = 3.0;
constexpr double kReturnSeconds = 1.2;

const QColor kDefaultHead(QStringLiteral("#C8977D"));
const QColor kDefaultBody(QStringLiteral("#2F8F86"));
const QColor kDefaultArms(QStringLiteral("#3C9C92"));
const QColor kDefaultLegs(QStringLiteral("#3C3F73"));

double smoothStep(double t)
{
    t = qBound(0.0, t, 1.0);
    return t * t * (3.0 - 2.0 * t);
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
    setToolTip(tr("Húzd el a karaktert a forgatáshoz, kattints a skin szerkesztéséhez."));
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
    return QSize(140, 200);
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

void SkinView::setWalking(bool walking)
{
    m_walking = walking;
    syncTimer();
    update();
}

bool SkinView::isWalking() const
{
    return m_walking;
}

void SkinView::advanceAnimation(double seconds)
{
    const double cycle = seconds / kWalkCycleSeconds;
    m_phase += static_cast<float>(cycle * 2.0 * M_PI);
    if (m_phase > static_cast<float>(2.0 * M_PI))
        m_phase -= static_cast<float>(2.0 * M_PI);

    // The idle countdown and the return are advanced here too, so the tests
    // never wait on wall time and a resumed window cannot jump.
    if (m_dragging || seconds < 0.0)
        return;

    double remaining = seconds;
    if (!m_returning) {
        const double toThreshold = kIdleSeconds - m_idleSeconds;
        if (remaining < toThreshold) {
            m_idleSeconds += remaining;
            return;
        }
        m_idleSeconds = kIdleSeconds;
        remaining -= qMax(0.0, toThreshold);
        if (qAbs(m_yaw) < 0.0001f)
            return; // already at rest, nothing to ease
        m_returning = true;
        m_returnFrom = m_yaw;
        m_returnSeconds = 0.0;
    }

    m_returnSeconds = qMin(kReturnSeconds, m_returnSeconds + remaining);
    const double t = m_returnSeconds / kReturnSeconds;
    m_yaw = m_returnFrom * static_cast<float>(1.0 - smoothStep(t));
    if (m_returnSeconds >= kReturnSeconds) {
        m_yaw = 0.0f;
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
    // A parked window must not spin: the timer only runs for a walk, a drag or
    // a pending idle return.
    return m_walking || m_dragging || m_returning || qAbs(m_yaw) > 0.0001f;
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
        m_lastMouse = event->pos();
        m_yaw += dx * kDegreesPerLp;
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
        syncTimer();
        update();

        const bool click = !m_moved
                           && (event->pos() - m_pressPosition).manhattanLength()
                                  <= qRound(kClickThresholdLp);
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
                     false, 0, 16, 0, 16, false}); // right leg
    list.append(Part{Vec3{2, 12, 0}, Vec3{2, 6, 0}, Vec3{4, 12, 4}, -legSwing, m_legColor,
                     false, 16, 48, 0, 16, true}); // left leg
    list.append(Part{Vec3{0, 12, 0}, Vec3{0, 18, 0}, Vec3{8, 12, 4}, 0.0f, m_bodyColor,
                     false, 16, 16, 16, 16, false}); // body
    list.append(Part{Vec3{-6, 24, 0}, Vec3{-6, 18, 0}, Vec3{4, 12, 4}, -armSwing, m_armColor,
                     false, 40, 16, 40, 16, false}); // right arm
    list.append(Part{Vec3{6, 24, 0}, Vec3{6, 18, 0}, Vec3{4, 12, 4}, armSwing, m_armColor,
                     false, 32, 48, 40, 16, true}); // left arm
    list.append(Part{Vec3{0, 24, 0}, Vec3{0, 28, 0}, Vec3{8, 8, 8}, 0.0f, m_headColor,
                     true, 0, 0, 0, 0, false}); // head
    return list;
}

bool SkinView::faceTexture(const Part &part, int faceIndex, int width, int height,
                           QPointF (&out)[4]) const
{
    if (!m_hasSkin)
        return false;

    // A 64x32 skin has no left-limb texture: the left arm and leg reuse the
    // right ones, mirrored, which is exactly the legacy layout.
    const int u = m_legacySkin ? part.legacyU : part.textureU;
    const int v = m_legacySkin ? part.legacyV : part.textureV;
    const bool mirror = m_legacySkin && part.legacyMirror;

    const int w = qRound(part.size.x);
    const int h = qRound(part.size.y);
    const int d = qRound(part.size.z);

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

void SkinView::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    // Skin art is pixel art: nearest-neighbour sampling, never smoothing.
    painter.setRenderHint(QPainter::SmoothPixmapTransform, false);

    QVector<Face> faces;
    faces.reserve(36);

    const float yawRadians = qDegreesToRadians(m_yaw);
    const float headYaw = qDegreesToRadians(8.0f);

    for (const Part &part : parts()) {
        const float x0 = part.center.x - part.size.x / 2.0f;
        const float x1 = part.center.x + part.size.x / 2.0f;
        const float y0 = part.center.y - part.size.y / 2.0f;
        const float y1 = part.center.y + part.size.y / 2.0f;
        const float z0 = part.center.z - part.size.z / 2.0f;
        const float z1 = part.center.z + part.size.z / 2.0f;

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
                depth += point.z;
                out.points[i] = project(point);
            }
            out.depth = depth / 4.0f;

            // Light from the upper left, front. Normals rotate with the model.
            const Vec3 normal = rotateY(Vec3{rawFace.nx, rawFace.ny, rawFace.nz}, yawRadians);
            const float lambert = qMax(0.0f, normal.x * -0.30f + normal.y * 0.62f
                                                 + normal.z * 0.72f);
            out.factor = 0.68f + 0.42f * lambert;
            out.color = shade(part.color, out.factor);
            out.textured = faceTexture(part, faceIndex, m_skin.width(), m_skin.height(),
                                       out.uv);
            faces.append(out);
        }
    }

    std::sort(faces.begin(), faces.end(), [](const Face &a, const Face &b) {
        return a.depth < b.depth;
    });

    for (const Face &face : faces) {
        QPolygonF polygon;
        polygon << face.points[0] << face.points[1] << face.points[2] << face.points[3];
        paintFace(painter, face, polygon);
    }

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

    // The per-face shade is a translucent multiply overlay, so the same light
    // reads on textured faces as on the palette fallback. The separate
    // semi-transparent overlay layer of the skin format is out of scope.
    const int level = qBound(0, qRound(face.factor * 255.0f), 255);
    painter.save();
    painter.setClipPath(clip);
    painter.setCompositionMode(QPainter::CompositionMode_Multiply);
    painter.fillPath(clip, QColor(level, level, level));
    painter.restore();
}
