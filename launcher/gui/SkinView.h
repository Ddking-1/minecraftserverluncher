// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QColor>
#include <QImage>
#include <QPoint>
#include <QPointF>
#include <QString>
#include <QVector>
#include <QWidget>

class QTimer;

// The hub's character (spec 7.2.4): a blocky, vanilla-proportioned player with
// the slow walking cycle, painted with QPainter instead of an OpenGL scene.
// Six boxes plus their outer skin layer are projected through a simple
// perspective camera, depth sorted and lit by a fixed light, and every face is
// textured from the player's 64x64 (or legacy 64x32) skin with the vanilla
// per-face UV layout. Without a skin the built-in palette colours are used
// instead, so the character is never a hole.
// No frame, no box, no background: the character floats in front of the hub.
class SkinView : public QWidget
{
    Q_OBJECT

public:
    explicit SkinView(QWidget *parent = nullptr);

    // 64x64 (or the legacy 64x32) skin. Anything else is ignored and the
    // built-in palette stays in place.
    void setSkinImage(const QImage &image);
    [[nodiscard]] bool hasSkinImage() const;

    // Slim (Alex) skins have 3 px arms: the last column of both arm unwraps
    // (x 54-55 rows 20-31, x 46-47 rows 52-63) is left transparent. Detecting
    // it from the texture keeps the preview in sync with the model the backend
    // reports in the textures metadata.
    [[nodiscard]] static bool detectSlimSkin(const QImage &image);
    [[nodiscard]] bool isSlimModel() const;

    void setYawDegrees(float degrees);
    [[nodiscard]] float yawDegrees() const;

    // The rest pose the idle return eases back to: the character stands turned
    // a little to the viewer's right instead of flat-on.
    [[nodiscard]] static float restYawDegrees();

    // Vertical look, clamped so the character can never be seen from below the
    // floor or from directly above.
    void setPitchDegrees(float degrees);
    [[nodiscard]] float pitchDegrees() const;

    void setWalking(bool walking);
    [[nodiscard]] bool isWalking() const;

    // Design 6.7: with reduced motion the character parks (no walk cycle, no
    // release inertia, no timed return); dragging still works because it is
    // direct manipulation, but it never animates on its own.
    void setReducedMotion(bool reduced);
    [[nodiscard]] bool reducedMotion() const;

    // In-game style nametag painted above the head. Empty text clears it; the
    // tag follows the head yaw and never becomes a child widget, so the skin
    // stage stays a single painted surface.
    void setNameTag(const QString &text);
    [[nodiscard]] QString nameTag() const;    void setNameTagVisible(bool visible);

    // Damped responsive scale shared with LauncherWindow: only the font of the
    // nametag and the hover radius depend on it, the projection already follows
    // the widget size.
    void setUiScale(qreal scale);
    [[nodiscard]] qreal uiScale() const;

    // One walking cycle is 1.6 s. Public so the tests can drive the animation
    // (walking phase, inertia, the 3 s idle countdown and the 1.2 s return)
    // without waiting on wall time.
    void advanceAnimation(double seconds);
    [[nodiscard]] float walkPhase() const;

    // Hover hairline. The window supplies the colour from the theme tokens; it
    // is only drawn while the pointer is over the widget.
    void setOutlineColor(const QColor &color);
    [[nodiscard]] bool isHovered() const;
    void setHoveredForTesting(bool hovered);

    [[nodiscard]] QSize sizeHint() const override;

signals:
    // A press and release with less than a drag's worth of movement: the hub
    // opens the skin editor on this, and a real drag must not trigger it.
    void clicked();

    // A .png skin dropped on the character. The window owns decoding, opening
    // the editor and the upload; this widget only validates the drop target.
    void skinDropped(const QString &filePath);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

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
        QColor color;  // palette fallback when the skin has no face there
        bool isHead = false;
        int textureU = 0;      // vanilla uv origin in a 64x64 skin
        int textureV = 0;
        int legacyU = 0;       // uv origin in a 64x32 skin
        int legacyV = 0;
        bool legacyMirror = false; // left limbs: mirror the right ones
        int overlayU = 0;          // outer layer uv origin in a 64x64 skin
        int overlayV = 0;
        bool hasOverlay = false;   // 64x32 skins have no outer layer
    };
    struct Face
    {
        QPointF points[4];
        float depth = 0.0f;
        float factor = 1.0f;  // lighting multiplier for the shade overlay
        QColor color;         // palette fallback
        QPointF uv[4];        // source quad in skin pixels
        bool textured = false;
        // The outer layer is drawn with plain alpha, never with the multiply
        // shade: a translucent pixel must not tint the skin underneath it.
        bool overlay = false;
    };

    [[nodiscard]] QVector<Part> parts() const;
    void appendPartFaces(QVector<Face> &faces, const Part &part, bool overlay,
                         float yawRadians, float headYaw, float pitchRadians) const;
    void syncTimer();
    [[nodiscard]] bool needsTimer() const;
    void setHovered(bool hovered);
    void paintNameTag(QPainter &painter, float yawRadians, float headYaw, float pitchRadians);
    [[nodiscard]] static float swingForPhase(float phase, float amount);
    static Vec3 rotateX(const Vec3 &point, const Vec3 &pivot, float angle);
    static Vec3 rotateY(const Vec3 &point, float angle);
    [[nodiscard]] QPointF project(const Vec3 &point) const;
    [[nodiscard]] static QColor shade(const QColor &base, float factor);
    void paintFace(QPainter &painter, const Face &face, const QPolygonF &polygon);
    [[nodiscard]] static bool faceTexture(int u, int v, int faceIndex, int w, int h, int d,
                                          int width, int height, bool mirror,
                                          QPointF (&out)[4]);

    QImage m_skin;
    bool m_hasSkin = false;
    bool m_legacySkin = false;
    bool m_slimSkin = false;
    QTimer *m_timer = nullptr;
    float m_yaw = 0.0f;
    float m_pitch = 0.0f;
    float m_phase = 0.0f;
    bool m_walking = true;
    bool m_reducedMotion = false;
    qreal m_uiScale = 1.0;

    QString m_nameTag;
    bool m_nameTagVisible = true;

    // Drag state: the hand follows the pointer at 0.35 deg/lp; a release keeps
    // the angle, and a click is a press/release under 3 lp of movement.
    bool m_dragging = false;
    bool m_pressed = false;
    bool m_moved = false;
    QPoint m_pressPosition;
    QPoint m_lastMouse;
    int m_lastMouseMs = 0;

    // Inertia: the release velocity spins down with a damped decay driven by the
    // same timer, capped at 1.5 s so the character always comes to rest.
    float m_yawVelocity = 0.0f;     // degrees per second
    float m_pitchVelocity = 0.0f;   // degrees per second
    bool m_spinning = false;
    double m_spinSeconds = 0.0;

    // Idle return: 3 s after the last interaction yaw and pitch ease to 0 in
    // 1.2 s.
    double m_idleSeconds = 0.0;
    bool m_returning = false;
    double m_returnSeconds = 0.0;
    float m_returnFromYaw = 0.0f;
    float m_returnFromPitch = 0.0f;

    bool m_hovered = false;
    QColor m_outlineColor{255, 255, 255, 56};

    QColor m_headColor;
    QColor m_bodyColor;
    QColor m_armColor;
    QColor m_legColor;
};
