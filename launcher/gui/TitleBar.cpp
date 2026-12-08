// SPDX-License-Identifier: GPL-3.0-only
#include "TitleBar.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QWindow>

namespace {

QPushButton *makeButton(QWidget *parent, const QString &text, const QString &name,
                        const QString &tooltip)
{
    auto *button = new QPushButton(text, parent);
    button->setObjectName(name);
    button->setFixedSize(TitleBar::kButtonWidth, TitleBar::kHeight);
    button->setFlat(true);
    button->setCursor(Qt::ArrowCursor);
    button->setToolTip(tooltip);
    button->setAccessibleName(tooltip);
    button->setFocusPolicy(Qt::NoFocus);
    return button;
}

} // namespace

TitleBar::TitleBar(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("titleBar"));
    setFixedHeight(kHeight);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(12, 0, 0, 0);
    layout->setSpacing(0);

    m_titleLabel = new QLabel(tr("Minecraft"), this);
    m_titleLabel->setObjectName(QStringLiteral("titleBarLabel"));
    layout->addWidget(m_titleLabel);
    layout->addStretch(1);

    m_minimize = makeButton(this, QStringLiteral("─"), QStringLiteral("windowMinimizeButton"),
                            tr("Minimalizálás"));
    m_maximize = makeButton(this, QStringLiteral("▢"), QStringLiteral("windowMaximizeButton"),
                            tr("Maximalizálás"));
    m_close = makeButton(this, QStringLiteral("✕"), QStringLiteral("windowCloseButton"),
                         tr("Bezárás"));
    m_close->setProperty("class", QStringLiteral("close"));
    layout->addWidget(m_minimize);
    layout->addWidget(m_maximize);
    layout->addWidget(m_close);

    // Drag and double click are handled by the window manager through the
    // native hit test, so these buttons are the only child hit targets.
    connect(m_minimize, &QPushButton::clicked, this, &TitleBar::minimizeRequested);
    connect(m_maximize, &QPushButton::clicked, this, &TitleBar::maximizeRequested);
    connect(m_close, &QPushButton::clicked, this, &TitleBar::closeRequested);
}

void TitleBar::setTitle(const QString &title)
{
    m_titleLabel->setText(title);
}

void TitleBar::setMaximized(bool maximized)
{
    m_maximized = maximized;
    m_maximize->setText(maximized ? QStringLiteral("❐") : QStringLiteral("▢"));
    m_maximize->setToolTip(maximized ? tr("Visszaállítás") : tr("Maximalizálás"));
}

void TitleBar::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        // Hand the move to the window manager so snap layouts and DPI changes
        // keep working; Qt handles the platform details per OS.
        if (QWindow *window = this->window()->windowHandle())
            window->startSystemMove();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void TitleBar::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        emit maximizeRequested();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}
