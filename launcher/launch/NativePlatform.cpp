// SPDX-License-Identifier: GPL-3.0-only
#include "NativePlatform.h"

#include <QDir>
#include <QtGlobal>

namespace {

// The classifier looks at the file name only. Reading the whole path would let
// a directory segment decide the platform: "junk-natives-windows/lwjgl.jar"
// would be treated as a Windows native jar and unpacked into natives/ even
// though the artefact itself is platform independent. Both separators are
// stripped so a metadata path written with backslashes behaves the same.
QString fileNameOf(const QString &relPath)
{
    const int slash = relPath.lastIndexOf(QLatin1Char('/'));
    const int backslash = relPath.lastIndexOf(QLatin1Char('\\'));
    const int cut = qMax(slash, backslash);
    return cut < 0 ? relPath : relPath.mid(cut + 1);
}

} // namespace

NativePlatform classifyNativesPath(const QString &relPath)
{
    const QString name = fileNameOf(relPath);

    // arm64 first: "-natives-windows" is a prefix of "-natives-windows-arm64",
    // so testing the x64 suffix first would misclassify every arm64 artefact.
    if (name.contains(QLatin1String("-natives-windows-arm64"), Qt::CaseInsensitive))
        return NativePlatform::WindowsArm64;
    if (name.contains(QLatin1String("-natives-windows"), Qt::CaseInsensitive))
        return NativePlatform::Windows;
    if (name.contains(QLatin1String("-natives-linux"), Qt::CaseInsensitive))
        return NativePlatform::Linux;
    if (name.contains(QLatin1String("-natives-macos"), Qt::CaseInsensitive))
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
#if defined(Q_OS_WIN)
    return QStringLiteral(".dll");
#elif defined(Q_OS_MACOS)
    return QStringLiteral(".dylib");
#elif defined(Q_OS_LINUX)
    return QStringLiteral(".so");
#else
    return QString();
#endif
}
