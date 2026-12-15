// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QColor>
#include <QIcon>
#include <QString>

// Design tokens from docs/LAUNCHER_GUI_DESIGN.md chapter 6. The whole GUI is
// built from these names; a screen must never invent a colour. A server may
// override the accent pair only (see ServerConfig), because every other token
// carries a measured contrast ratio.
namespace Theme {

enum class Mode { Dark, Light };

struct Palette
{
    QColor bgBase;
    QColor surface1;
    QColor surface2;
    QColor surface3;
    QColor borderHairline;
    QColor borderControl;
    QColor textPrimary;
    QColor textSecondary;
    QColor textMuted;
    QColor textDisabled;
    QColor accent;
    QColor accentFill;
    QColor accentFillHover;
    QColor accentFillPressed;
    QColor onAccent;
    QColor danger;
    QColor dangerFill;
    QColor warning;
    QColor scrim;
    // Overlay veil over the blurred backdrop (settings/skin editor) and the
    // translucent "glass" panel drawn on top of it. Both follow the active
    // theme, so a light theme never gets a baked-in dark sheet.
    QColor overlayVeil;
    QColor glassPanel;
};

[[nodiscard]] Palette palette(Mode mode);

// Server-theme layer (docs/LAUNCHER_GUI_DESIGN.md 10.3): the accent pair may
// overwrite accentFill/onAccent only, and only when the label stays readable.
// The pair is accepted when both colours parse and contrastRatio(fill, on) is
// at least 4.5:1. Hover/pressed shades are derived from the accepted fill; the
// accent text colour follows the base theme, or becomes the dark accent token
// when the fill is light. A rejected pair returns the untouched base palette.
[[nodiscard]] Palette paletteWithAccent(Mode mode, const QColor &accentFill,
                                       const QColor &onAccent, bool *accepted = nullptr);

[[nodiscard]] QString modeName(Mode mode);
[[nodiscard]] Mode modeFromName(const QString &name, Mode fallback = Mode::Dark);

// WCAG relative-luminance contrast ratio, 1.0 .. 21.0. Used by the tests to pin
// every text/background pair and by the server-theme layer to reject an accent
// that would make the button label unreadable.
[[nodiscard]] double contrastRatio(const QColor &a, const QColor &b);

// Opaque colour for a token, ready for QSS.
[[nodiscard]] QString css(const QColor &color);

// Monochrome chrome icons. Emoji carry their own colours and ignore the
// theme, so the settings gear and the quick light/dark switch are painted in
// the current text colour instead. Both are crisp at 2x device pixels.
[[nodiscard]] QIcon themeToggleIcon(bool showSun, const QColor &color, int size = 20);
[[nodiscard]] QIcon settingsIcon(const QColor &color, int size = 20);
[[nodiscard]] QIcon eyeIcon(bool open, const QColor &color, int size = 18);

// Stylesheet for the components that use the tokens directly (the auth card
// today). It is generated from the palette, so light and dark cannot drift
// apart. Geometry values are the type scale and spacing scale of chapter 6.
[[nodiscard]] QString styleSheet(Mode mode, qreal uiScale = 1.0);

// Same sheet from an explicit palette, so a validated server accent can be
// applied without touching the token tables.
[[nodiscard]] QString styleSheet(const Palette &palette, qreal uiScale = 1.0);

} // namespace Theme
