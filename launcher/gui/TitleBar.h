// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QWidget>

class QLabel;
class QPushButton;

// The window's own 32 lp title bar (docs/LAUNCHER_GUI_DESIGN.md 5.2). The
// window itself is frameless; this bar draws the brand area and the three
// window buttons, and asks the window manager to move/maximise on drag and
// double click.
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
