// SPDX-License-Identifier: GPL-3.0-only
#include "GameWindowProbe.h"

#ifdef Q_OS_WIN
#include <windows.h>

namespace {

struct WindowSearch {
    DWORD pid;
    bool found;
};

BOOL CALLBACK findGameWindow(HWND hwnd, LPARAM lparam)
{
    auto *search = reinterpret_cast<WindowSearch *>(lparam);
    DWORD windowPid = 0;
    GetWindowThreadProcessId(hwnd, &windowPid);
    if (windowPid != search->pid)
        return TRUE;
    if (!IsWindowVisible(hwnd))
        return TRUE;

    wchar_t className[64] = {0};
    GetClassNameW(hwnd, className, 64);
    wchar_t title[256] = {0};
    GetWindowTextW(hwnd, title, 256);

    // GLFW registers its window class as "GLFW30"; older LWJGL builds used
    // "LWJGL". The title is "Minecraft* 1.20.1 - ..." once the game creates it.
    const bool glfwClass = lstrcmpiW(className, L"GLFW30") == 0
                           || lstrcmpiW(className, L"LWJGL") == 0;
    const bool minecraftTitle = wcsstr(title, L"Minecraft") != nullptr
                                || wcsstr(title, L"minecraft") != nullptr;
    if (glfwClass || minecraftTitle) {
        search->found = true;
        return FALSE;
    }
    return TRUE;
}

} // namespace

namespace GameWindowProbe {

bool isGameWindowVisible(qint64 pid)
{
    if (pid <= 0)
        return true;
    WindowSearch search{static_cast<DWORD>(pid), false};
    EnumWindows(findGameWindow, reinterpret_cast<LPARAM>(&search));
    return search.found;
}

} // namespace GameWindowProbe

#else

namespace GameWindowProbe {

bool isGameWindowVisible(qint64 pid)
{
    Q_UNUSED(pid);
    return true;
}

} // namespace GameWindowProbe

#endif
