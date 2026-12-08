// SPDX-License-Identifier: GPL-3.0-only
#include "SkinView.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPolygonF>
#include <QTimer>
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

const QColor kDefaultHead(QStringLiteral("#C8977D"));
const QColor kDefaultBody(QStringLiteral("#2F8F86"));
const QColor kDefaultArms(QStringLiteral("#3C9C92"));
const QColor kDefaultLegs(QStringLiteral("#3C3F73"));

// Skin sampling points: the centre of the front face of each body part in the
// 64x64 layout. Reading a pixel keeps this independent of texture decoding.
QColor sampleAt(const QImage &image, int x, int y, const QColor &fallback)
{
    if (image.isNull() || x < 0 || y < 0 || x >= image.width() || y >= image.height())
        return fallback;
    const QColor color = image.pixelColor(x, y);
    return color.alpha() == 0 ? fallback : color;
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
    setToolTip(tr("Húzd el a karaktert a forgatáshoz."));
    setFocusPolicy(Qt::NoFocus);

    m_timer->setInterval(16);
    connect(m_timer, &QTimer::timeout, this, [this]() {
        advanceAnimation(m_timer->interval() / 1000.0);
        update();
    });
}

QSize SkinView::sizeHint() const
{
    return QSize(140, 200);
}

void SkinView::setSkinImage(const QImage &image)
{
    if (image.isNull() || image.width() < 64 || image.height() < 32)
        return;
    m_skin = image;
    m_hasSkin = true;
    sampleSkin();
    update();
}

bool SkinView::hasSkinImage() const
{
    return m_hasSkin;
}

void SkinView::sampleSkin()
{
    m_headColor = sampleAt(m_skin, 12, 12, m_headColor);
    m_bodyColor = sampleAt(m_skin, 24, 26, m_bodyColor);
    m_armColor = sampleAt(m_skin, 46, 26, m_armColor);
    m_legColor = sampleAt(m_skin, 6, 26, m_legColor);
}

void SkinView::setYawDegrees(float degrees)
{
    m_yaw = degrees;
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
}

float SkinView::walkPhase() const
{
    return m_phase;
}

void SkinView::syncTimer()
{
    if (m_walking && isVisible())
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

void SkinView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragging = true;
        m_lastMouse = event->pos();
        setCursor(Qt::ClosedHandCursor);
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
        setYawDegrees(m_yaw + dx * 0.6f);
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void SkinView::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragging = false;
        setCursor(Qt::OpenHandCursor);
        event->accept();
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
    list.append(Part{Vec3{-2, 12, 0}, Vec3{-2, 6, 0}, Vec3{4, 12, 4}, legSwing, m_legColor, false});
    list.append(Part{Vec3{2, 12, 0}, Vec3{2, 6, 0}, Vec3{4, 12, 4}, -legSwing, m_legColor, false});
    list.append(Part{Vec3{0, 12, 0}, Vec3{0, 18, 0}, Vec3{8, 12, 4}, 0.0f, m_bodyColor, false});
    list.append(Part{Vec3{-6, 24, 0}, Vec3{-6, 18, 0}, Vec3{4, 12, 4}, -armSwing, m_armColor, false});
    list.append(Part{Vec3{6, 24, 0}, Vec3{6, 18, 0}, Vec3{4, 12, 4}, armSwing, m_armColor, false});
    list.append(Part{Vec3{0, 24, 0}, Vec3{0, 28, 0}, Vec3{8, 8, 8}, 0.0f, m_headColor, true});
    return list;
}

void SkinView::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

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

        for (const RawFace &face : raw) {
            Face out;
            float depth = 0.0f;
            for (int i = 0; i < 4; ++i) {
                Vec3 point = rotateX(face.p[i], part.pivot, part.swing);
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
            const Vec3 normal = rotateY(Vec3{face.nx, face.ny, face.nz}, yawRadians);
            const float lambert = qMax(0.0f, normal.x * -0.30f + normal.y * 0.62f
                                                 + normal.z * 0.72f);
            out.color = shade(part.color, 0.68f + 0.42f * lambert);
            faces.append(out);
        }
    }

    std::sort(faces.begin(), faces.end(), [](const Face &a, const Face &b) {
        return a.depth < b.depth;
    });

    for (const Face &face : faces) {
        QPolygonF polygon;
        polygon << face.points[0] << face.points[1] << face.points[2] << face.points[3];
        painter.setPen(Qt::NoPen);
        painter.setBrush(face.color);
        painter.drawPolygon(polygon);
    }
}
