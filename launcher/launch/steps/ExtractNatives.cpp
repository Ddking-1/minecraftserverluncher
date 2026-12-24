// SPDX-License-Identifier: GPL-3.0-only
#include "ExtractNatives.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
// The private module: Qt 6.6 exposes no public zip reader, and the project must
// not grow a zip dependency for this. The include stays in this .cpp so no
// public header depends on private Qt.
#include <QtCore/private/qzipreader_p.h>

#include "launch/NativePlatform.h"
#include "launch/PathGuards.h"
#include "launch/steps/ResolveLibraries.h"
#include "minecraft/MinecraftInstance.h"

namespace {

// A crafted jar must not be able to fill the disk. Real LWJGL natives are a few
// hundred kilobytes to a few megabytes, so this is far above anything legitimate.
constexpr qint64 kMaxEntrySize = 64 * 1024 * 1024;

bool hasHostExtension(const QString &name)
{
    const QString suffix = hostNativeFileSuffix();
    return !suffix.isEmpty() && name.endsWith(suffix, Qt::CaseInsensitive);
}

} // namespace

ExtractNatives::ExtractNatives(LaunchTask *parent, MinecraftInstance *instance,
                               ResolveLibraries *libraries)
    : LaunchStep(parent), m_instance(instance), m_libraries(libraries)
{
}

void ExtractNatives::executeTask()
{
    m_extracted.clear();
    if (!m_instance) {
        emit failed(QStringLiteral("no instance for native extraction"));
        return;
    }
    emit progress(QStringLiteral("Natív fájlok kicsomagolása…"), -1);
    const QString nativesDir = m_instance->nativesDir();
    if (!QDir().mkpath(nativesDir)) {
        emit failed(QStringLiteral("could not create natives directory: %1").arg(nativesDir));
        return;
    }

    // Only ever delete inside the natives directory the instance itself
    // reports, and only after proving that path really lies under its root.
    QString cleanError;
    if (!cleanNativesDir(nativesDir, &cleanError)) {
        emit failed(cleanError);
        return;
    }

    QStringList jars;
    if (m_libraries)
        jars = m_libraries->nativeJars();
    if (jars.isEmpty()) {
        emit logLine(QStringLiteral("No native jars to extract."));
        emit readyForLaunch();
        return;
    }

    QStringList written;
    for (const QString &jarPath : jars) {
        QString extractError;
        if (!extractJar(jarPath, written, &extractError)) {
            m_extracted.clear();
            emit failed(extractError);
            return;
        }
    }

    m_extracted = written;
    emit logLine(QStringLiteral("Extracted %1 native files from %2 jars into %3")
                     .arg(written.size())
                     .arg(jars.size())
                     .arg(QDir::cleanPath(nativesDir)));
    emit readyForLaunch();
}

QStringList ExtractNatives::extractedFiles() const
{
    return m_extracted;
}

bool ExtractNatives::cleanNativesDir(const QString &nativesDir, QString *error)
{
    const QString expected = QDir::cleanPath(m_instance->nativesDir());
    if (QDir::cleanPath(nativesDir) != expected) {
        *error = QStringLiteral("refusing to clean a directory that is not the instance natives "
                                "directory: %1")
                     .arg(nativesDir);
        return false;
    }
    if (!PathGuards::pathInside(m_instance->instanceRoot(), expected)) {
        *error = QStringLiteral("natives directory escapes the instance root: %1").arg(expected);
        return false;
    }

    const QString suffix = hostNativeFileSuffix();
    if (suffix.isEmpty()) {
        *error = QStringLiteral("no native library extension for this platform");
        return false;
    }

    // Remove only files this step owns: the host's native extension, anywhere
    // under the natives directory, so nested natives from an older jar are gone
    // too. A user's own notes.txt survives. Directories are left in place.
    QDirIterator it(expected, QDir::Files | QDir::Hidden | QDir::System,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        if (!path.endsWith(suffix, Qt::CaseInsensitive))
            continue;
        if (!QFile::remove(path)) {
            *error = QStringLiteral("could not remove stale native file: %1").arg(path);
            return false;
        }
    }
    return true;
}

bool ExtractNatives::extractJar(const QString &jarPath, QStringList &written, QString *error)
{
    QZipReader reader(jarPath);
    if (!reader.isReadable()) {
        *error = QStringLiteral("native jar is not readable: %1").arg(jarPath);
        return false;
    }

    const QString nativesDir = QDir::cleanPath(m_instance->nativesDir());
    const auto entries = reader.fileInfoList();
    for (const QZipReader::FileInfo &info : entries) {
        if (!info.isFile)
            continue;

        // The entry name is untrusted input. An absolute path, a drive letter or
        // a ".." segment fails the launch rather than being skipped: a jar that
        // tries to write outside the natives directory is hostile, not unusual.
        if (!PathGuards::isSafeRelativePath(info.filePath)) {
            *error = QStringLiteral("unsafe entry in %1: %2").arg(jarPath, info.filePath);
            return false;
        }
        if (info.size > kMaxEntrySize) {
            *error = QStringLiteral("native entry too large in %1: %2 (%3 bytes)")
                         .arg(jarPath, info.filePath)
                         .arg(info.size);
            return false;
        }
        // Backslashes are not used by any real native jar and are a second way
        // to spell a traversal; the guard above already rejects ".." with either
        // separator, and this keeps the destination path unambiguous after it.
        if (info.filePath.contains(QLatin1Char('\\'))) {
            *error = QStringLiteral("unexpected separator in %1: %2").arg(jarPath, info.filePath);
            return false;
        }

        const QString destPath = QDir(nativesDir).filePath(info.filePath);
        if (!PathGuards::pathInside(nativesDir, destPath)) {
            *error = QStringLiteral("native entry escapes the natives directory: %1")
                         .arg(info.filePath);
            return false;
        }

        // A stray .txt in a jar is untidy, not malicious: skip it and keep the
        // rest of the launch working.
        if (!hasHostExtension(info.filePath)) {
            emit logLine(QStringLiteral("Skipping non-native entry %1 in %2")
                             .arg(info.filePath, QFileInfo(jarPath).fileName()));
            continue;
        }

        const QByteArray data = reader.fileData(info.filePath);
        if (data.size() != info.size) {
            *error = QStringLiteral("truncated entry in %1: %2 (%3 of %4 bytes)")
                         .arg(jarPath, info.filePath)
                         .arg(data.size())
                         .arg(info.size);
            return false;
        }

        if (!QDir().mkpath(QFileInfo(destPath).absolutePath())) {
            *error = QStringLiteral("could not create native subdirectory for %1").arg(destPath);
            return false;
        }
        // Atomic and overwriting: a half-written DLL would make the next launch
        // fail with an opaque UnsatisfiedLinkError.
        QSaveFile out(destPath);
        if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size() || !out.commit()) {
            *error = QStringLiteral("failed to write native file: %1").arg(destPath);
            return false;
        }
        written << destPath;
    }
    return true;
}
