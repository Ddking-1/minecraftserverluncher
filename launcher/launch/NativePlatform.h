// SPDX-License-Identifier: GPL-3.0-only
// Project-owned launcher core. Which host an LWJGL-style native artefact
// belongs to, derived from its metadata path.
#pragma once

#include <QString>

// The host families a metadata path can name. Windows/Linux/MacOS are the
// ordinary 64-bit x86 artefacts; WindowsArm64 is the arm64 Windows build, which
// must not be confused with the x64 one because both paths contain
// "-natives-windows".
enum class NativePlatform {
    Windows,
    WindowsArm64,
    Linux,
    MacOS,
    Other,
};

// Classify a library path by its standard classifier suffix:
// -natives-windows, -natives-windows-arm64, -natives-linux, -natives-macos.
// The longer arm64 suffix is tested first. Matching is case-insensitive and
// looks at the file name only: a directory segment that happens to contain a
// classifier token must not decide the platform of the file inside it.
NativePlatform classifyNativesPath(const QString &relPath);

// The platform this build is running on. The classifier itself is host
// independent so a test can assert all five results on any machine.
NativePlatform hostNativePlatform();

// The native library extension this platform loads (".dll", ".so", ".dylib"),
// or an empty string when the host is not supported.
QString hostNativeFileSuffix();
