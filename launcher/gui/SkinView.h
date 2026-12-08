// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QColor>
#include <QImage>
#include <QPoint>
#include <QWidget>

class QTimer;

// The hub's character (spec 7.2.4): a blocky, vanilla-proportioned player with
// the slow walking cycle, painted with QPainter instead of an OpenGL scene.
// Six boxes are projected through a simple perspective camera, depth sorted and
// flat shaded; the colours come from the player's 64x64 skin, so an uploaded
// skin is recognisable without a texture pipeline. No frame, no box, no
// background: the character floats in front of the hub.
class SkinView : public QWidget
{
    Q_OBJECT

public:
    explicit SkinView(QWidget *parent = nullptr);

    // 64x64 (or the legacy 64x32) skin. Anything else is ignored and the
    // built-in palette stays in place.
    void setSkinImage(const QImage &image);
    [[nodiscard]] bool hasSkinImage() const;

    void setYawDegrees(float degrees);
    [[nodiscard]] float yawDegrees() const;

    void setWalking(bool walking);
    [[nodiscard]] bool isWalking() const;

    // One walking cycle is 1.6 s. Public so the tests can drive the animation
    // without waiting on the timer.
    void advanceAnimation(double seconds);
    [[nodiscard]] float walkPhase() const;

    [[nodiscard]] QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    struct Vec3
    {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
    };
    struct Part
    {
        Vec3 pivot;    // rotation pivot in model space (feet at y = 0)
        Vec3 center;   // box centre
        Vec3 size;     // box size
        float swing;   // radians of X rotation applied with the walk phase
        QColor color;
        bool isHead = false;
    };
    struct Face
    {
        QPointF points[4];
        float depth = 0.0f;
        QColor color;
    };

    [[nodiscard]] QVector<Part> parts() const;
    void syncTimer();
    void sampleSkin();
    [[nodiscard]] static float swingForPhase(float phase, float amount);
    static Vec3 rotateX(const Vec3 &point, const Vec3 &pivot, float angle);
    static Vec3 rotateY(const Vec3 &point, float angle);
    [[nodiscard]] QPointF project(const Vec3 &point) const;
    [[nodiscard]] static QColor shade(const QColor &base, float factor);

    QImage m_skin;
    bool m_hasSkin = false;
    QTimer *m_timer = nullptr;
    float m_yaw = 0.0f;
    float m_phase = 0.0f;
    bool m_walking = true;
    bool m_dragging = false;
    QPoint m_lastMouse;
    QColor m_headColor;
    QColor m_bodyColor;
    QColor m_armColor;
    QColor m_legColor;
};
