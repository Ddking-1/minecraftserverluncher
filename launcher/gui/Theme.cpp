// SPDX-License-Identifier: GPL-3.0-only
#include "Theme.h"

#include <QIcon>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QRegularExpression>
#include <QStringList>
#include <QtMath>

namespace Theme {
namespace {

constexpr double kSrgbThreshold = 0.03928;

double linearChannel(double value)
{
    return value <= kSrgbThreshold ? value / 12.92 : qPow((value + 0.055) / 1.055, 2.4);
}

QColor opaque(const QColor &color)
{
    QColor rgb = color.toRgb();
    rgb.setAlpha(255);
    return rgb;
}

// Responsive damping: the sheet is authored at scale 1.0, then only the
// geometry-carrying properties grow with the window. Hairlines (1px borders)
// and the scrollbar thickness are deliberately excluded: they must stay crisp
// and thin at every size. Note the parse is line based, which matches how the
// sheet literal is formatted.
QString scaledSheet(const QString &sheet, qreal uiScale)
{
    if (uiScale <= 0.0 || qFuzzyCompare(uiScale, 1.0))
        return sheet;

    static const QRegularExpression pxPattern(QStringLiteral("(\\d+(?:\\.\\d+)?)px"));

    const QStringList lines = sheet.split(QLatin1Char('\n'));
    QStringList out;
    out.reserve(lines.size());
    bool inScrollBar = false;

    for (const QString &line : lines) {
        const QString trimmed = line.trimmed();
        if (trimmed.contains(QLatin1String("QScrollBar")) && trimmed.endsWith(QLatin1Char('{')))
            inScrollBar = true;

        const bool scalable = !inScrollBar
                              && (trimmed.startsWith(QLatin1String("font-size:"))
                                  || trimmed.startsWith(QLatin1String("padding:"))
                                  || trimmed.startsWith(QLatin1String("min-height:"))
                                  || trimmed.startsWith(QLatin1String("border-radius:")));
        if (scalable) {
            QString replaced;
            int last = 0;
            auto matches = pxPattern.globalMatch(line);
            while (matches.hasNext()) {
                const QRegularExpressionMatch match = matches.next();
                replaced += line.mid(last, match.capturedStart() - last);
                const qreal value = match.captured(1).toDouble();
                const int scaled = qMax(1, qRound(value * uiScale));
                replaced += QString::number(scaled) + QStringLiteral("px");
                last = match.capturedEnd();
            }
            replaced += line.mid(last);
            out.append(replaced);
        } else {
            out.append(line);
        }

        if (trimmed.endsWith(QLatin1Char('}')))
            inScrollBar = false;
    }

    return out.join(QLatin1Char('\n'));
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
        p.scrim = QColor(244, 246, 248, 64); // 25%: the daytime art is the hub background
        // Light theme: the hub veil is almost gone on purpose, so the pale
        // pixel-art landscape reads as the background. The overlays keep their
        // own, stronger veil so a settings or news card still has a floor.
        p.overlayVeil = QColor(244, 246, 248, 148); // 58%
        p.glassPanel = QColor(255, 255, 255, 222);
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
    // Dark theme: the veil darkens the backdrop, the glass panel is the surface
    // at 93% so it reads as frosted glass and still holds the text contrast.
    p.overlayVeil = QColor(10, 12, 16, 150); // 59%
    p.glassPanel = QColor(25, 29, 36, 228);
    return p;
}

Palette paletteWithAccent(Mode mode, const QColor &accentFill, const QColor &onAccent,
                          bool *accepted)
{
    const Palette base = palette(mode);
    if (accepted != nullptr)
        *accepted = false;
    if (!accentFill.isValid() || !onAccent.isValid())
        return base;

    const QColor fill = opaque(accentFill);
    const QColor on = opaque(onAccent);
    if (contrastRatio(fill, on) < 4.5)
        return base;

    Palette p = base;
    p.accentFill = fill;
    p.onAccent = on;
    p.accentFillHover = fill.lighter(112);
    p.accentFillPressed = fill.darker(112);
    // Hover/pressed are real button backgrounds too; a borderline accepted pair
    // must not become unreadable in one of those states.
    if (contrastRatio(on, p.accentFillHover) < 4.5)
        p.accentFillHover = fill;
    if (contrastRatio(on, p.accentFillPressed) < 4.5)
        p.accentFillPressed = fill;
    // The accent token is text/borders on bgBase, not on the fill, and the base
    // palette already picked it for that background: a server fill does not
    // move it. Keeping it stable is what keeps the focus ring and links
    // readable whatever the server sends.
    if (accepted != nullptr)
        *accepted = true;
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

QString styleSheet(Mode mode, qreal uiScale)
{
    return styleSheet(palette(mode), uiScale);
}

QString styleSheet(const Palette &p, qreal uiScale)
{
    // Type scale and spacing from chapter 6.5 / 6.6. QSS has no variables, so
    // the values are interpolated once here instead of being repeated per rule.
    // The base QPushButton rule comes first on purpose: every id/attribute rule
    // below is more specific and overrides it, but a button nobody styled still
    // gets the same shape, padding and radius instead of the native Win32 look.
    const QString style = QStringLiteral(R"(
QPushButton {
    background-color: %7;
    color: %1;
    border: 1px solid %3;
    border-radius: 6px;
    padding: 8px 14px;
    min-height: 30px;
    font-size: 12px;
}
QPushButton:hover {
    border-color: %8;
}
QPushButton:pressed {
    background-color: %17;
}
QPushButton:disabled {
    background-color: %7;
    color: %10;
}
QPushButton:focus {
    outline: none;
    border: 1px solid %16;
}
/* Square icon buttons: the base rule's padding and min-height would stretch a
   fixed 36x36 button and leave no room for the glyph. */
QPushButton#settingsButton, QPushButton#themeToggleButton, QPushButton#authThemeToggle {
    padding: 0;
    min-height: 0;
    font-size: 18px;
}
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
QCheckBox {
    color: %1;
    font-size: 13px;
    spacing: 8px;
    padding: 2px 4px;
    border: 1px solid transparent;
    border-radius: 6px;
    outline: none;
}
QCheckBox:focus {
    border-color: %9;
}
QCheckBox:disabled {
    color: %10;
}
QCheckBox::indicator {
    width: 16px;
    height: 16px;
    border: 1px solid %8;
    border-radius: 4px;
    background-color: %7;
}
QCheckBox::indicator:hover {
    border-color: %9;
}
QCheckBox::indicator:checked {
    background-color: %9;
    border-color: %9;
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
/* The registration form is complete: a brighter fill and a real border tell
   the player the button will actually do something. */
QPushButton#registerButton[ready="true"] {
    background-color: %13;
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
    padding: 0;
    min-height: 0;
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
QLabel#strengthLabel[pop="true"] {
    font-size: 14px;
    color: %16;
}
QLabel#authNudge {
    font-size: 11px;
    color: %5;
}
QScrollArea#newsScroll {
    background: transparent;
    border: none;
}
QWidget#newsList {
    background: transparent;
}
QLabel#newsEntryTitle {
    font-size: 16px;
    font-weight: 600;
    color: %1;
}
QLabel#newsEntryDate {
    font-size: 11px;
    color: %5;
}
QLabel#newsEntryBody {
    font-size: 13px;
    color: %4;
}
QLabel#newsEmpty {
    font-size: 13px;
    color: %4;
}
QFrame#newsSeparator {
    background-color: %3;
    border: none;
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
QWidget#launcherCentral {
    background-color: %18;
}
QStackedWidget#launcherScreens {
    background: transparent;
}
QStatusBar {
    background-color: %2;
    color: %5;
    border-top: 1px solid %3;
    font-size: 11px;
}
QStatusBar::item {
    border: none;
}
QWidget#titleBar {
    background-color: %18;
}
QLabel#titleBarLabel {
    color: %4;
    font-size: 11px;
}
QPushButton#windowMinimizeButton, QPushButton#windowMaximizeButton {
    background: transparent;
    border: none;
    border-radius: 0;
    padding: 0;
    min-height: 0;
    color: %4;
}
QPushButton#windowMinimizeButton:hover, QPushButton#windowMaximizeButton:hover {
    background-color: %7;
    color: %1;
}
QPushButton#windowCloseButton {
    background: transparent;
    border: none;
    border-radius: 0;
    padding: 0;
    min-height: 0;
    color: %4;
}
QPushButton#windowCloseButton:hover {
    background-color: %20;
    color: %12;
}
QWidget#hub {
    background: transparent;
}
QLabel#hubBanner {
    font-size: 24px;
    font-weight: 600;
    color: %1;
}
QLabel#serverDetailLabel {
    font-size: 12px;
    color: %5;
}
QLabel#nameTag {
    background-color: %7;
    border-radius: 8px;
    padding: 4px 10px;
    font-size: 12px;
    color: %1;
}
QLabel#skinStage {
    color: %5;
    font-size: 11px;
}
QPushButton#serverSelector {
    background-color: %7;
    border: 1px solid %3;
    border-radius: 6px;
    color: %1;
    font-size: 13px;
    padding: 6px 12px;
}
QPushButton#serverSelector:hover {
    border-color: %8;
}
QPushButton#playButton {
    background-color: %9;
    color: %12;
    border: none;
    border-radius: 8px;
    font-size: 18px;
    font-weight: 700;
    letter-spacing: 0.5px;
}
QPushButton#playButton:hover {
    background-color: %13;
}
QPushButton#playButton:pressed {
    background-color: %14;
}
QPushButton#playButton:disabled {
    background-color: %15;
    color: %10;
}
QPushButton#playButton[launchState="running"] {
    background-color: %15;
    border: 2px solid %16;
    color: %1;
}
QProgressBar#playProgress {
    background-color: %7;
    border: none;
    border-radius: 1px;
}
QProgressBar#playProgress::chunk {
    background-color: %9;
    border-radius: 1px;
}
QLabel#launchHintLabel {
    font-size: 11px;
    color: %5;
}
QLabel#launchStatusLabel {
    font-size: 13px;
    color: %4;
}
QLabel#launchStatusLabel[state="error"] {
    color: %6;
}
QLabel#javaStatusLabel {
    font-size: 11px;
    color: %5;
}
QFrame#railCard {
    background-color: %2;
    border: 1px solid %3;
    border-radius: 10px;
}
QLabel#railCardTitle {
    font-size: 12px;
    font-weight: 600;
    color: %1;
}
QLabel#railCardBody {
    font-size: 12px;
    color: %4;
}
QLabel#railStatusLabel {
    font-size: 12px;
    font-weight: 600;
    color: %4;
}
QLabel#railStatusLabel[state="online"] {
    color: %9;
}
QLabel#railStatusLabel[state="offline"] {
    color: %5;
}
QPushButton#newsButton {
    background: transparent;
    border: none;
    color: %16;
    font-size: 12px;
}
QPushButton#settingsButton, QPushButton#themeToggleButton, QPushButton#authThemeToggle {
    background-color: %7;
    border: 1px solid %3;
    border-radius: 8px;
    color: %4;
    font-size: 16px;
}
QPushButton#settingsButton:hover, QPushButton#themeToggleButton:hover,
QPushButton#authThemeToggle:hover {
    color: %1;
    border-color: %8;
}
QPushButton#settingsButton:pressed, QPushButton#themeToggleButton:pressed,
QPushButton#authThemeToggle:pressed {
    background-color: %17;
    border-color: %16;
    color: %1;
}
QPushButton#skinEditButton {
    background: transparent;
    border: none;
    color: %4;
    font-size: 11px;
}
QPushButton#skinEditButton:hover {
    color: %1;
}
QWidget#settingsOverlay, QWidget#newsOverlay {
    background-color: %19;
}
QFrame#settingsCard, QFrame#newsCard {
    background-color: %21;
    border: 1px solid %3;
    border-radius: 14px;
}
QLabel#settingsTitle {
    font-size: 20px;
    font-weight: 600;
    color: %1;
}
QPushButton#settingsCloseButton, QPushButton#newsCloseButton {
    background: transparent;
    border: none;
    border-radius: 6px;
    color: %4;
    font-size: 16px;
    /* Reset the base padding, otherwise a fixed 28x28 button has no room. */
    padding: 0;
    min-height: 0;
}
QPushButton#settingsCloseButton:hover, QPushButton#newsCloseButton:hover {
    background-color: %7;
    color: %1;
}
QFrame#settingsCardBlock {
    background: transparent;
    border: none;
    border-bottom: 1px solid %3;
    border-radius: 0;
}
QLabel#settingsCardTitle {
    font-size: 12px;
    font-weight: 600;
    color: %5;
}
QLabel#ramInfoLabel, QLabel#serverSettingsLabel, QLabel#capabilitiesLabel,
QLabel#accountSummaryLabel, QLabel#launcherVersionLabel, QLabel#uiScaleCaption {
    font-size: 12px;
    color: %4;
}
QLabel#uiScaleValueLabel {
    font-size: 12px;
    color: %1;
}
QPushButton[secondary="true"] {
    background-color: %7;
    border: 1px solid %3;
    border-radius: 6px;
    color: %1;
    font-size: 12px;
    padding: 6px 12px;
    min-height: 28px;
}
QPushButton[secondary="true"]:hover {
    border-color: %8;
}
QPushButton[secondary="true"]:pressed {
    /* A real, visible press: darker plate, accent hairline and the label sinks
       by a pixel, so a click never looks like it did nothing. */
    background-color: %17;
    border-color: %16;
    padding-top: 9px;
    padding-bottom: 5px;
}
QPushButton[secondary="true"]:checked {
    border-color: %16;
    color: %16;
}
QPushButton[secondary="true"]:disabled {
    color: %10;
}
QSlider::groove:horizontal {
    height: 4px;
    background-color: %7;
    border-radius: 2px;
}
QSlider::sub-page:horizontal {
    background-color: %9;
    border-radius: 2px;
}
QSlider::handle:horizontal {
    width: 14px;
    margin: -6px 0;
    border-radius: 7px;
    background-color: %1;
}
QWidget#confirmDialog {
    background-color: %19;
}
QFrame#confirmCard {
    background-color: %21;
    border: 1px solid %3;
    border-radius: 14px;
}
QLabel#confirmTitle {
    font-size: 18px;
    font-weight: 600;
    color: %1;
}
QLabel#confirmBody {
    font-size: 13px;
    color: %4;
}
QLabel#confirmHint {
    font-size: 12px;
    color: %5;
}
QPushButton[destructive="true"] {
    background-color: %20;
    color: %12;
    border: 1px solid %20;
    border-radius: 6px;
    padding: 6px 14px;
    min-height: 28px;
    font-size: 12px;
    font-weight: 600;
}
QPushButton[destructive="true"]:hover {
    border-color: %6;
}
QPushButton[destructive="true"]:pressed {
    background-color: %6;
    color: %18;
    border-color: %6;
}
QPushButton[destructive="true"]:disabled {
    background-color: %7;
    color: %10;
    border-color: %3;
}
QMenu {
    background-color: %2;
    border: 1px solid %3;
    color: %1;
    padding: 4px;
}
QMenu::item {
    padding: 6px 18px;
    border-radius: 4px;
}
QMenu::item:selected {
    background-color: %7;
}
QPushButton#hubExtraButton {
    background-color: %7;
    border: 1px solid %3;
    border-radius: 8px;
    color: %4;
    font-size: 12px;
    padding: 0 10px;
    min-height: 34px;
}
QPushButton#hubExtraButton:hover {
    color: %1;
    border-color: %8;
}
QWidget#linkNewDot {
    background-color: %16;
    border-radius: 3px;
}
QWidget#updateGate {
    background-color: %18;
}
QLabel#updateGateTitle {
    font-size: 24px;
    font-weight: 600;
    color: %1;
}
QLabel#updateGateBody {
    font-size: 13px;
    color: %4;
}
QLabel#serverConfigLabel, QLabel#serverLinksLabel {
    font-size: 12px;
    color: %4;
}
QLabel#backgroundErrorLabel {
    font-size: 12px;
    color: %6;
}
QLabel#updateCheckLabel {
    font-size: 12px;
    color: %4;
}
QLabel#updateCheckLabel[state="ok"] {
    color: %16;
}
QLabel#updateCheckLabel[state="error"] {
    color: %6;
}
QDialog#crashDialog {
    background-color: %2;
}
QDialog#crashDialog QLabel {
    color: %1;
}
QLabel#crashReportDisclosure {
    color: %4;
}
QLabel#crashStatus {
    font-size: 12px;
    color: %4;
}
QLabel#crashStatus[error="true"] {
    color: %6;
}
QLabel#crashLogHint {
    font-size: 11px;
    color: %5;
}
QTextEdit#crashLogView {
    background-color: %7;
    border: 1px solid %3;
    border-radius: 6px;
    color: %4;
    font-family: "Cascadia Mono", "Consolas", monospace;
    font-size: 11px;
}
QWidget#skinEditOverlay {
    background-color: %19;
}
QFrame#skinEditCard {
    background-color: %21;
    border: 1px solid %3;
    border-radius: 14px;
}
QLabel#skinEditTitle {
    font-size: 20px;
    font-weight: 600;
    color: %1;
}
QLabel#skinEditName {
    font-size: 12px;
    color: %5;
}
QPushButton#skinEditCloseButton {
    background: transparent;
    border: none;
    border-radius: 6px;
    color: %4;
    font-size: 16px;
    /* Same problem as the settings X: the base padding would stretch the
       fixed 28x28 button and squeeze the glyph to nothing. */
    padding: 0;
    min-height: 0;
}
QPushButton#skinEditCloseButton:hover {
    background-color: %7;
    color: %1;
}
QPushButton#skinEditCloseButton:disabled {
    color: %10;
}
QLabel#skinEditError {
    font-size: 12px;
    color: %6;
}
QLabel#skinEditStatus {
    font-size: 12px;
    color: %4;
}
QLabel#skinEditHint {
    font-size: 11px;
    color: %5;
}
QPushButton#skinSlotButton {
    background-color: %7;
    border: 1px solid %3;
    border-radius: 8px;
    padding: 2px;
}
QPushButton#skinSlotButton:hover {
    border-color: %8;
}
QPushButton#skinSlotButton[selected="true"] {
    border: 2px solid %16;
    background-color: %17;
}
QScrollArea#skinEditScroll {
    background: transparent;
    border: none;
}
QScrollArea#skinEditScroll > QWidget > QWidget {
    background: transparent;
}
QScrollArea, QAbstractScrollArea {
    background: transparent;
    border: none;
}
QScrollArea > QWidget > QWidget {
    background: transparent;
}
/* One thin, rounded, arrow-less scrollbar for the whole application, in both
   orientations and both themes. Without these rules Windows falls back to the
   classic dotted/arrowed scrollbar, which is what made the settings card and
   the skin editor look like a Win32 dialog. */
QScrollBar:vertical {
    background: transparent;
    width: 8px;
    margin: 0;
    border: none;
}
QScrollBar::handle:vertical {
    background-color: %8;
    min-height: 28px;
    border-radius: 4px;
    margin: 2px;
}
QScrollBar::handle:vertical:hover {
    background-color: %4;
}
QScrollBar::handle:vertical:pressed {
    background-color: %16;
}
QScrollBar::handle:vertical:disabled {
    background-color: %17;
}
QScrollBar:horizontal {
    background: transparent;
    height: 8px;
    margin: 0;
    border: none;
}
QScrollBar::handle:horizontal {
    background-color: %8;
    min-width: 28px;
    border-radius: 4px;
    margin: 2px;
}
QScrollBar::handle:horizontal:hover {
    background-color: %4;
}
QScrollBar::handle:horizontal:pressed {
    background-color: %16;
}
QScrollBar::handle:horizontal:disabled {
    background-color: %17;
}
QScrollBar::add-line, QScrollBar::sub-line {
    width: 0;
    height: 0;
    border: none;
    background: none;
}
QScrollBar::add-page, QScrollBar::sub-page {
    background: none;
}
QScrollBar::up-arrow, QScrollBar::down-arrow,
QScrollBar::left-arrow, QScrollBar::right-arrow {
    image: none;
    width: 0;
    height: 0;
}
QScrollBar::corner {
    background: none;
    border: none;
}
)")
                             .arg(css(p.textPrimary), css(p.surface1), css(p.borderHairline),
                                  css(p.textSecondary), css(p.textMuted), css(p.danger),
                                  css(p.surface2), css(p.borderControl), css(p.accentFill),
                                  css(p.textDisabled), css(p.surface2), css(p.onAccent),
                                  css(p.accentFillHover), css(p.accentFillPressed),
                                  css(p.surface3), css(p.accent), css(p.surface3),
                                  css(p.bgBase), css(p.overlayVeil), css(p.dangerFill),
                                  css(p.glassPanel));
    return scaledSheet(style, uiScale);
}

namespace {

// Self-painted monochrome glyphs. Emoji came from a colour font and kept their
// own colours in both themes, so the caption buttons use small vector icons
// drawn in the active text colour instead.
QPixmap iconCanvas(int size, const QColor &color)
{
    const int scaled = size * 2;
    QPixmap pixmap(scaled, scaled);
    pixmap.setDevicePixelRatio(2.0);
    pixmap.fill(Qt::transparent);
    Q_UNUSED(color);
    return pixmap;
}

} // namespace

QIcon themeToggleIcon(bool showSun, const QColor &color, int size)
{
    QPixmap pixmap = iconCanvas(size, color);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const qreal s = size;
    QPen pen(color);
    pen.setWidthF(1.5);
    pen.setCapStyle(Qt::RoundCap);
    painter.setPen(pen);

    if (showSun) {
        painter.setBrush(color);
        painter.drawEllipse(QPointF(s * 0.5, s * 0.5), s * 0.19, s * 0.19);
        painter.setBrush(Qt::NoBrush);
        for (int i = 0; i < 8; ++i) {
            const qreal a = i * M_PI / 4.0;
            const QPointF from(s * 0.5 + qCos(a) * s * 0.31, s * 0.5 + qSin(a) * s * 0.31);
            const QPointF to(s * 0.5 + qCos(a) * s * 0.44, s * 0.5 + qSin(a) * s * 0.44);
            painter.drawLine(from, to);
        }
    } else {
        QPainterPath moon;
        moon.addEllipse(QPointF(s * 0.52, s * 0.5), s * 0.3, s * 0.3);
        QPainterPath bite;
        bite.addEllipse(QPointF(s * 0.66, s * 0.41), s * 0.26, s * 0.26);
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawPath(moon.subtracted(bite));
    }
    painter.end();
    return QIcon(pixmap);
}

QIcon settingsIcon(const QColor &color, int size)
{
    // A solid cog, not a sun: thick teeth around a filled disc with the hub
    // punched out. The quick theme switch is a disc with thin rays, so the two
    // chrome buttons stay distinguishable next to each other.
    QPixmap pixmap = iconCanvas(size, color);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const qreal s = size;
    const QPointF centre(s * 0.5, s * 0.5);
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawEllipse(centre, s * 0.28, s * 0.28);
    for (int i = 0; i < 8; ++i) {
        const qreal a = i * M_PI / 4.0;
        painter.save();
        painter.translate(centre);
        painter.rotate(qRadiansToDegrees(a));
        painter.drawRect(QRectF(-s * 0.055, -s * 0.42, s * 0.11, s * 0.15));
        painter.restore();
    }
    painter.setCompositionMode(QPainter::CompositionMode_Clear);
    painter.drawEllipse(centre, s * 0.10, s * 0.10);
    painter.end();
    return QIcon(pixmap);
}

QIcon eyeIcon(bool open, const QColor &color, int size)
{
    QPixmap pixmap = iconCanvas(size, color);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const qreal s = size;
    QPen pen(color);
    pen.setWidthF(1.7);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);

    if (open) {
        QPainterPath eye;
        eye.moveTo(s * 0.08, s * 0.5);
        eye.cubicTo(s * 0.28, s * 0.2, s * 0.72, s * 0.2, s * 0.92, s * 0.5);
        eye.cubicTo(s * 0.72, s * 0.8, s * 0.28, s * 0.8, s * 0.08, s * 0.5);
        painter.drawPath(eye);
        painter.setBrush(color);
        painter.drawEllipse(QPointF(s * 0.5, s * 0.5), s * 0.15, s * 0.15);
    } else {
        QPainterPath lid;
        lid.moveTo(s * 0.08, s * 0.44);
        lid.cubicTo(s * 0.28, s * 0.7, s * 0.72, s * 0.7, s * 0.92, s * 0.44);
        painter.drawPath(lid);
        pen.setWidthF(1.4);
        painter.setPen(pen);
        for (int i = -1; i <= 1; ++i) {
            const qreal x = s * 0.5 + i * s * 0.2;
            painter.drawLine(QPointF(x, s * 0.66), QPointF(x + i * s * 0.05, s * 0.8));
        }
    }
    painter.end();
    return QIcon(pixmap);
}

} // namespace Theme
