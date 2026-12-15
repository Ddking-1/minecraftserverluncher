// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QColor>
#include <QRect>
#include <QWidget>

class QLabel;
class QPushButton;

// The window's own 32 lp title bar (docs/LAUNCHER_GUI_DESIGN.md 5.2). The
// window itself is frameless; this bar draws the brand area and the three
// window buttons, and asks the window manager to move/maximise on drag and
// double click.
//
// The buttons are self-painted QPushButtons with five visual states (normal,
// hover, pressed, drag-out-while-pressed, disabled). They are deliberately not
// native caption buttons: LauncherWindow returns HTCLIENT for their area in
// WM_NCHITTEST, so Windows never draws its own pressed frame over them and the
// first click is not swallowed by the system menu.
class TitleBar : public QWidget
{
    Q_OBJECT

public:
    static constexpr int kHeight = 32;
    static constexpr int kButtonWidth = 44;

    explicit TitleBar(QWidget *parent = nullptr);

    void setTitle(const QString &title);
    void setMaximized(bool maximized);
    [[nodiscard]] bool isMaximized() const { return m_maximized; }

    // Theme wiring. The glyph colour is the resting colour; the hover colour is
    // the translucent plate under the pointer; the close button uses the danger
    // fill and its on-colour so the destructive action stays unmistakable.
    void setButtonColors(const QColor &glyph, const QColor &hoverBackground,
                         const QColor &closeFill, const QColor &closeGlyph);

    // Geometry of the three window buttons in this widget's coordinates. The
    // native hit test needs it to return HTCLIENT (not HTMIN/HTMAX/HTCLOSE)
    // over the controls.
    [[nodiscard]] QRect windowButtonsRect() const;

signals:
    void minimizeRequested();
    void maximizeRequested();
    void closeRequested();

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;

private:
    QLabel *m_titleLabel = nullptr;
    QPushButton *m_minimize = nullptr;
    QPushButton *m_maximize = nullptr;
    QPushButton *m_close = nullptr;
    bool m_maximized = false;
};
