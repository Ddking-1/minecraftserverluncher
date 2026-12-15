// SPDX-License-Identifier: GPL-3.0-only
#include "SystemMotion.h"

#include <QtGlobal>

#if defined(Q_OS_WIN)
#  include <windows.h>
#endif

namespace SystemMotion {

bool prefersReducedMotion()
{
#if defined(Q_OS_WIN)
    BOOL animations = TRUE;
    // SPI_GETCLIENTAREAANIMATION is the switch behind Settings > Accessibility
    // > Visual effects > Animation effects, which is what a player changes when
    // motion makes them uncomfortable. A failed query must not turn motion off
    // for everyone, so the default stays "animated".
    if (!SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animations, 0))
        return false;
    return animations == FALSE;
#else
    return false;
#endif
}

} // namespace SystemMotion
