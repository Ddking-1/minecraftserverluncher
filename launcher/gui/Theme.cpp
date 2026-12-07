// SPDX-License-Identifier: GPL-3.0-only
#include "Theme.h"

#include <QStringList>
#include <QtMath>

namespace Theme {
namespace {

constexpr double kSrgbThreshold = 0.03928;

double linearChannel(double value)
{
    return value <= kSrgbThreshold ? value / 12.92 : qPow((value + 0.055) / 1.055, 2.4);
}

} // namespace

Palette palette(Mode mode)
{
    Palette p;
    if (mode == Mode::Light) {
        p.bgBase = QColor(QStringLiteral("#F4F6F8"));
        p.surface1 = QColor(QStringLiteral("#FFFFFF"));
        p.surface2 = QColor(QStringLiteral("#EDF0F4"));
        p.surface3 = QColor(QStringLiteral("#E4E9EF"));
        p.borderHairline = QColor(QStringLiteral("#DDE2E8"));
        p.borderControl = QColor(QStringLiteral("#6E7A88"));
        p.textPrimary = QColor(QStringLiteral("#16191F"));
        p.textSecondary = QColor(QStringLiteral("#4A5460"));
        p.textMuted = QColor(QStringLiteral("#5F6B78"));
        p.textDisabled = QColor(QStringLiteral("#9AA4B0"));
        p.accent = QColor(QStringLiteral("#1F5F43"));
        p.accentFill = QColor(QStringLiteral("#276B4C"));
        p.accentFillHover = QColor(QStringLiteral("#225B40"));
        p.accentFillPressed = QColor(QStringLiteral("#1B4B34"));
        p.onAccent = QColor(QStringLiteral("#FFFFFF"));
        p.danger = QColor(QStringLiteral("#9C332C"));
        p.dangerFill = QColor(QStringLiteral("#A83A32"));
        p.warning = QColor(QStringLiteral("#6B4E08"));
        p.scrim = QColor(244, 246, 248, 209); // 82%
        return p;
    }

    p.bgBase = QColor(QStringLiteral("#12151A"));
    p.surface1 = QColor(QStringLiteral("#191D24"));
    p.surface2 = QColor(QStringLiteral("#232830"));
    p.surface3 = QColor(QStringLiteral("#2A3038"));
    p.borderHairline = QColor(QStringLiteral("#2F3540"));
    p.borderControl = QColor(QStringLiteral("#6E7888"));
    p.textPrimary = QColor(QStringLiteral("#E8ECF2"));
    p.textSecondary = QColor(QStringLiteral("#A7B0BD"));
    p.textMuted = QColor(QStringLiteral("#8A94A2"));
    p.textDisabled = QColor(QStringLiteral("#5B6472"));
    p.accent = QColor(QStringLiteral("#63BD92"));
    p.accentFill = QColor(QStringLiteral("#276B4C"));
    p.accentFillHover = QColor(QStringLiteral("#2E7B58"));
    p.accentFillPressed = QColor(QStringLiteral("#245C43"));
    p.onAccent = QColor(QStringLiteral("#FFFFFF"));
    p.danger = QColor(QStringLiteral("#D9736A"));
    p.dangerFill = QColor(QStringLiteral("#A83A32"));
    p.warning = QColor(QStringLiteral("#D8B24A"));
    p.scrim = QColor(18, 21, 26, 184); // 72%
    return p;
}

QString modeName(Mode mode)
{
    return mode == Mode::Light ? QStringLiteral("light") : QStringLiteral("dark");
}

Mode modeFromName(const QString &name, Mode fallback)
{
    const QString normalized = name.trimmed().toLower();
    if (normalized == QLatin1String("light"))
        return Mode::Light;
    if (normalized == QLatin1String("dark"))
        return Mode::Dark;
    return fallback;
}

double contrastRatio(const QColor &a, const QColor &b)
{
    const auto luminance = [](const QColor &color) {
        const QColor rgb = color.toRgb();
        return 0.2126 * linearChannel(rgb.redF()) + 0.7152 * linearChannel(rgb.greenF())
               + 0.0722 * linearChannel(rgb.blueF());
    };
    const double la = luminance(a);
    const double lb = luminance(b);
    const double lighter = qMax(la, lb);
    const double darker = qMin(la, lb);
    return (lighter + 0.05) / (darker + 0.05);
}

QString css(const QColor &color)
{
    const QColor rgb = color.toRgb();
    if (rgb.alpha() == 255)
        return rgb.name(QColor::HexRgb);
    return QStringLiteral("rgba(%1, %2, %3, %4)")
        .arg(rgb.red())
        .arg(rgb.green())
        .arg(rgb.blue())
        .arg(QString::number(rgb.alphaF(), 'f', 3));
}

QString styleSheet(Mode mode)
{
    const Palette p = palette(mode);

    // Type scale and spacing from chapter 6.5 / 6.6. QSS has no variables, so
    // the values are interpolated once here instead of being repeated per rule.
    const QString style = QStringLiteral(R"(
QWidget#authView {
    color: %1;
    font-family: "Segoe UI Variable", "Segoe UI", "Inter", sans-serif;
}
QFrame#authCard {
    background-color: %2;
    border: 1px solid %3;
    border-radius: 14px;
}
QLabel#authTitle {
    font-size: 28px;
    font-weight: 600;
    color: %1;
}
QLabel#authSubtitle {
    font-size: 13px;
    color: %4;
}
QLabel#authFieldLabel {
    font-size: 12px;
    color: %4;
}
QLabel#authHint {
    font-size: 11px;
    color: %5;
}
QLabel#authErrorBar {
    font-size: 12px;
    color: %6;
    background-color: %7;
    border-left: 1px solid %6;
    border-radius: 6px;
    padding: 8px 10px;
}
QLabel#authFieldError {
    font-size: 11px;
    color: %6;
}
QLabel#authVersion {
    font-size: 11px;
    color: %5;
}
QLineEdit {
    background-color: %7;
    color: %1;
    border: 1px solid %8;
    border-radius: 6px;
    padding: 10px 12px;
    font-size: 13px;
    selection-background-color: %9;
}
QLineEdit:hover {
    border-color: %9;
}
QLineEdit:focus {
    border: 2px solid %9;
    padding: 9px 11px;
}
QLineEdit[invalid="true"] {
    border: 1px solid %6;
}
QLineEdit:disabled {
    color: %10;
    background-color: %11;
}
QPushButton[primary="true"] {
    background-color: %9;
    color: %12;
    border: none;
    border-radius: 6px;
    font-size: 14px;
    font-weight: 600;
    min-height: 44px;
}
QPushButton[primary="true"]:hover {
    background-color: %13;
}
QPushButton[primary="true"]:pressed {
    background-color: %14;
}
QPushButton[primary="true"]:disabled {
    background-color: %15;
    color: %10;
}
QPushButton[primary="true"]:focus {
    outline: none;
    border: 2px solid %16;
}
QPushButton[link="true"] {
    background: transparent;
    border: none;
    color: %4;
    font-size: 12px;
    text-align: left;
    padding: 2px 0;
}
QPushButton[link="true"]:hover {
    color: %16;
    text-decoration: underline;
}
QPushButton[class="eye"] {
    background: transparent;
    border: none;
    color: %5;
    padding: 0 6px;
}
QPushButton[class="eye"]:hover {
    color: %1;
}
QPushButton[class="eye"]:checked {
    color: %16;
}
QLabel#strengthLabel {
    font-size: 11px;
    color: %5;
}
QFrame#strengthSegment {
    background-color: %17;
    border-radius: 2px;
}
QFrame#strengthSegment[filled="true"] {
    background-color: %16;
}
QLabel#strengthCriterion {
    font-size: 11px;
    color: %10;
}
QLabel#strengthCriterion[met="true"] {
    color: %4;
}
)")
                             .arg(css(p.textPrimary), css(p.surface1), css(p.borderHairline),
                                  css(p.textSecondary), css(p.textMuted), css(p.danger),
                                  css(p.surface2), css(p.borderControl), css(p.accentFill),
                                  css(p.textDisabled), css(p.surface2), css(p.onAccent),
                                  css(p.accentFillHover), css(p.accentFillPressed),
                                  css(p.surface3), css(p.accent), css(p.surface3));
    return style;
}

} // namespace Theme
