// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QList>
#include <QRect>
#include <QSize>

// Window sizing rules from docs/LAUNCHER_GUI_DESIGN.md 5.3-5.5. They are pure
// functions of rectangles so they can be tested without a screen: the caller
// passes the available work areas it got from Qt.
namespace WindowGeometry {

constexpr int kDefaultWidth = 1024;
constexpr int kDefaultHeight = 576;
constexpr int kMinWidth = 480;
constexpr int kMinHeight = 300;
// The strip that must stay visible so the title bar can still be grabbed.
constexpr int kMinVisibleWidth = 160;
constexpr int kMinVisibleHeight = 48;

[[nodiscard]] QSize minimumSize();

// First open: 16:9, 1024x576, shrunk to 90% of the work area when needed, never
// below the minimum and never larger than the work area.
[[nodiscard]] QSize firstOpenSize(const QRect &workArea);

// First open, centred on the work area.
[[nodiscard]] QRect firstOpenRect(const QRect &workArea);

// Restore: clamp a saved rectangle into the work area that contains most of it,
// keeping at least kMinVisibleWidth x kMinVisibleHeight on screen and never
// dropping below the minimum size. When the saved monitor is gone the nearest
// work area is used, so the window cannot open entirely off-screen.
[[nodiscard]] QRect clampRestored(const QRect &saved, const QList<QRect> &workAreas);

} // namespace WindowGeometry
