// SPDX-License-Identifier: GPL-3.0-only
#include "TitleBar.h"

#include <QEnterEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPushButton>
#include <QWindow>

namespace {

enum class Glyph { Minimize, Maximize, Restore, Close };

// A caption button that paints itself in every state. It is a real QPushButton
// (so click(), the accessible role and the keyboard activation path keep
// working), but QSS never paints it: everything is drawn here, which is what
// removes the retro pressed frame the native caption button showed.
class WindowButton : public QPushButton
{
public:
    explicit WindowButton(Glyph glyph, QWidget *parent = nullptr)
        : QPushButton(parent)
        , m_glyph(glyph)
    {
        setAttribute(Qt::WA_Hover, true);
        setAttribute(Qt::WA_StyledBackground, false);
        setFlat(true);
        setAutoDefault(false);
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::ArrowCursor);
        setFixedSize(TitleBar::kButtonWidth, TitleBar::kHeight);
    }

    void setGlyph(Glyph glyph)
    {
        if (glyph == m_glyph)
            return;
        m_glyph = glyph;
        update();
    }

    [[nodiscard]] Glyph glyph() const { return m_glyph; }

    void setColors(const QColor &glyph, const QColor &hover, const QColor &closeFill,
                   const QColor &closeGlyph)
    {
        m_glyphColor = glyph;
        m_hoverColor = hover;
        m_closeFill = closeFill;
        m_closeGlyph = closeGlyph;
        update();
    }

protected:
    void enterEvent(QEnterEvent *event) override
    {
        QPushButton::enterEvent(event);
        m_hovered = true;
        update();
    }

    void leaveEvent(QEvent *event) override
    {
        QPushButton::leaveEvent(event);
        m_hovered = false;
        // Leaving while held cancels the click visually, exactly like a caption
        // button on Windows: the plate disappears, the glyph stays dimmed.
        m_dragOut = isDown();
        update();
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        m_dragOut = false;
        QPushButton::mousePressEvent(event);
        update();
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        QPushButton::mouseReleaseEvent(event);
        m_dragOut = false;
        update();
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        const bool outside = !rect().contains(event->position().toPoint());
        if (isDown() && outside != m_dragOut) {
            m_dragOut = outside;
            update();
        }
        QPushButton::mouseMoveEvent(event);
    }

    void paintEvent(QPaintEvent *event) override
    {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const bool isClose = m_glyph == Glyph::Close;
        const bool pressed = isDown() && !m_dragOut;
        const bool hovered = m_hovered || underMouse();

        QColor plate = Qt::transparent;
        QColor stroke = m_glyphColor;
        if (!isEnabled()) {
            stroke.setAlphaF(stroke.alphaF() * 0.4);
        } else if (isClose) {
            if (pressed) {
                plate = m_closeFill.darker(115);
                stroke = m_closeGlyph;
            } else if (hovered) {
                plate = m_closeFill;
                stroke = m_closeGlyph;
            } else if (m_dragOut) {
                stroke = m_closeFill;
            }
        } else if (pressed) {
            plate = m_hoverColor.darker(118);
            stroke = m_glyphColor.lighter(140);
        } else if (hovered) {
            plate = m_hoverColor;
            stroke = m_glyphColor.lighter(130);
        } else if (m_dragOut) {
            stroke = m_hoverColor.lighter(120);
        }

        if (plate.alpha() > 0) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(plate);
            painter.drawRoundedRect(QRectF(rect()).adjusted(2.0, 4.0, -2.0, -4.0), 6.0, 6.0);
        }

        painter.setBrush(Qt::NoBrush);
        QPen pen(stroke);
        pen.setWidthF(1.4);
        pen.setCapStyle(Qt::SquareCap);
        pen.setJoinStyle(Qt::MiterJoin);
        painter.setPen(pen);

        const QPointF center = QRectF(rect()).center();
        const qreal half = 5.0;

        switch (m_glyph) {
        case Glyph::Minimize:
            painter.drawLine(QPointF(center.x() - half, center.y()),
                             QPointF(center.x() + half, center.y()));
            break;
        case Glyph::Maximize: {
            const QRectF box(center.x() - half, center.y() - half, half * 2.0, half * 2.0);
            painter.drawRect(box.adjusted(0.5, 0.5, -0.5, -0.5));
            break;
        }
        case Glyph::Restore: {
            const QRectF front(center.x() - half + 1.5, center.y() - half,
                               half * 2.0 - 1.5, half * 2.0 - 1.5);
            const QRectF back(center.x() - half, center.y() - half + 1.5,
                              half * 2.0 - 1.5, half * 2.0 - 1.5);
            painter.drawRect(front.adjusted(0.5, 0.5, -0.5, -0.5));
            painter.drawLine(back.topLeft() + QPointF(1.5, 0.0),
                             back.topRight() + QPointF(0.0, 0.0));
            painter.drawLine(back.topLeft(), back.bottomLeft());
            break;
        }
        case Glyph::Close: {
            const qreal d = 5.0;
            painter.drawLine(QPointF(center.x() - d, center.y() - d),
                             QPointF(center.x() + d, center.y() + d));
            painter.drawLine(QPointF(center.x() + d, center.y() - d),
                             QPointF(center.x() - d, center.y() + d));
            break;
        }
        }
    }

private:
    Glyph m_glyph;
    QColor m_glyphColor{160, 170, 184};
    QColor m_hoverColor{255, 255, 255, 26};
    QColor m_closeFill{168, 58, 50};
    QColor m_closeGlyph{255, 255, 255};
    bool m_hovered = false;
    bool m_dragOut = false;
};

WindowButton *asWindowButton(QPushButton *button)
{
    return static_cast<WindowButton *>(button);
}

WindowButton *makeButton(QWidget *parent, Glyph glyph, const QString &name,
                         const QString &tooltip)
{
    auto *button = new WindowButton(glyph, parent);
    button->setObjectName(name);
    button->setToolTip(tooltip);
    button->setAccessibleName(tooltip);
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

    // The small-size symbol from the brand kit (16-47 px range): it already
    // carries the Pine tile, so it keeps its contrast on both themes.
    auto *brandMark = new QLabel(this);
    brandMark->setObjectName(QStringLiteral("titleBarBrand"));
    brandMark->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    brandMark->setAccessibleName(tr("SzetfagyunkSMP"));
    QPixmap symbol(QStringLiteral(":/branding/symbol-small.png"));
    if (!symbol.isNull()) {
        QPixmap scaled = symbol.scaled(40, 40, Qt::KeepAspectRatio,
                                       Qt::SmoothTransformation);
        scaled.setDevicePixelRatio(2.0);
        brandMark->setPixmap(scaled);
    }
    brandMark->setFixedSize(20, 20);
    layout->addWidget(brandMark);
    layout->addSpacing(8);

    m_titleLabel = new QLabel(tr("SzetfagyunkSMP"), this);
    m_titleLabel->setObjectName(QStringLiteral("titleBarLabel"));
    layout->addWidget(m_titleLabel);
    layout->addStretch(1);

    m_minimize = makeButton(this, Glyph::Minimize, QStringLiteral("windowMinimizeButton"),
                            tr("Minimalizálás"));
    m_maximize = makeButton(this, Glyph::Maximize, QStringLiteral("windowMaximizeButton"),
                            tr("Maximalizálás"));
    m_close = makeButton(this, Glyph::Close, QStringLiteral("windowCloseButton"), tr("Bezárás"));
    layout->addWidget(m_minimize);
    layout->addWidget(m_maximize);
    layout->addWidget(m_close);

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
    asWindowButton(m_maximize)->setGlyph(maximized ? Glyph::Restore : Glyph::Maximize);
    m_maximize->setToolTip(maximized ? tr("Visszaállítás") : tr("Maximalizálás"));
    m_maximize->setAccessibleName(m_maximize->toolTip());
    m_maximize->update();
}

void TitleBar::setButtonColors(const QColor &glyph, const QColor &hoverBackground,
                               const QColor &closeFill, const QColor &closeGlyph)
{
    for (QPushButton *button : {m_minimize, m_maximize, m_close}) {
        if (button != nullptr)
            asWindowButton(button)->setColors(glyph, hoverBackground, closeFill, closeGlyph);
    }
}

QRect TitleBar::windowButtonsRect() const
{
    if (m_minimize != nullptr && m_close != nullptr) {
        const QRect first = m_minimize->geometry();
        const QRect last = m_close->geometry();
        // Before the first layout pass the children still sit at (0,0,100,30);
        // fall back to the known right-aligned strip in that case.
        if (first.x() > 0 && last.x() > first.x()
            && last.right() >= width() - kButtonWidth) {
            const int left = first.left();
            const int right = last.right();
            return QRect(left, 0, right - left + 1, kHeight);
        }
    }
    return QRect(width() - 3 * kButtonWidth, 0, 3 * kButtonWidth, kHeight);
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
