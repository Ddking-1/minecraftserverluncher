// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// The operating system's "reduce motion" preference (design 6.7). On Windows
// that is the "Show animations in Windows" switch (SPI_GETCLIENTAREAANIMATION);
// other platforms fall back to false because Qt exposes no portable signal.
namespace SystemMotion {

[[nodiscard]]
bool prefersReducedMotion();

} // namespace SystemMotion
