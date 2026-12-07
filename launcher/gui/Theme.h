// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QColor>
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
};

[[nodiscard]] Palette palette(Mode mode);

[[nodiscard]] QString modeName(Mode mode);
[[nodiscard]] Mode modeFromName(const QString &name, Mode fallback = Mode::Dark);

// WCAG relative-luminance contrast ratio, 1.0 .. 21.0. Used by the tests to pin
// every text/background pair and by the server-theme layer to reject an accent
// that would make the button label unreadable.
[[nodiscard]] double contrastRatio(const QColor &a, const QColor &b);

// Opaque colour for a token, ready for QSS.
[[nodiscard]] QString css(const QColor &color);

// Stylesheet for the components that use the tokens directly (the auth card
// today). It is generated from the palette, so light and dark cannot drift
// apart. Geometry values are the type scale and spacing scale of chapter 6.
[[nodiscard]] QString styleSheet(Mode mode);

} // namespace Theme
