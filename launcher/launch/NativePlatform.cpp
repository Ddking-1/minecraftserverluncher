// SPDX-License-Identifier: GPL-3.0-only
#include "NativePlatform.h"

#include <QtGlobal>

NativePlatform classifyNativesPath(const QString &relPath)
{
    // arm64 first: "-natives-windows" is a prefix of "-natives-windows-arm64",
    // so testing the x64 suffix first would misclassify every arm64 artefact.
    if (relPath.contains(QLatin1String("-natives-windows-arm64"), Qt::CaseInsensitive))
        return NativePlatform::WindowsArm64;
    if (relPath.contains(QLatin1String("-natives-windows"), Qt::CaseInsensitive))
        return NativePlatform::Windows;
    if (relPath.contains(QLatin1String("-natives-linux"), Qt::CaseInsensitive))
        return NativePlatform::Linux;
    if (relPath.contains(QLatin1String("-natives-macos"), Qt::CaseInsensitive))
        return NativePlatform::MacOS;
    return NativePlatform::Other;
}

NativePlatform hostNativePlatform()
{
#if defined(Q_OS_WIN) && defined(Q_PROCESSOR_ARM_64)
    return NativePlatform::WindowsArm64;
#elif defined(Q_OS_WIN)
    return NativePlatform::Windows;
#elif defined(Q_OS_MACOS)
    return NativePlatform::MacOS;
#elif defined(Q_OS_LINUX)
    return NativePlatform::Linux;
#else
    return NativePlatform::Other;
#endif
}

QString hostNativeFileSuffix()
{
    switch (hostNativePlatform()) {
    case NativePlatform::Windows:
    case NativePlatform::WindowsArm64:
        return QStringLiteral(".dll");
    case NativePlatform::Linux:
        return QStringLiteral(".so");
    case NativePlatform::MacOS:
        return QStringLiteral(".dylib");
    case NativePlatform::Other:
        break;
    }
    return QString();
}
