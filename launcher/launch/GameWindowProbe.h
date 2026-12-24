// SPDX-License-Identifier: GPL-3.0-only
// Detects whether the Minecraft window of a launched game process is visible.
#pragma once

#include <QtGlobal>

namespace GameWindowProbe {

// True when a visible top-level window belonging to the process exists and
// looks like the Minecraft/GLFW window. On platforms where the check is not
// implemented it returns true, so callers do not wait forever.
bool isGameWindowVisible(qint64 pid);

} // namespace GameWindowProbe
