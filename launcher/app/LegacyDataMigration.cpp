// SPDX-License-Identifier: GPL-3.0-only
#include "app/LegacyDataMigration.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

namespace LegacyDataMigration {
namespace {

QString legacySiblingPath(const QString &newDir)
{
    // newDir: <base>/BareLauncher/BareLauncher
    // oldDir: <base>/MinecraftServerLauncher/MinecraftLauncher
    QDir dir(newDir);
    if (!dir.cdUp())
        return QString();
    dir.cdUp(); // <base>
    return dir.filePath(QStringLiteral("MinecraftServerLauncher/MinecraftLauncher"));
}

bool copyRecursively(const QString &sourceDir, const QString &targetDir)
{
    QDir source(sourceDir);
    if (!source.exists())
        return false;
    if (!QDir().mkpath(targetDir))
        return false;
    const QFileInfoList entries =
        source.entryInfoList(QDir::NoDotAndDotDot | QDir::AllEntries);
    for (const QFileInfo &entry : entries) {
        const QString target = QDir(targetDir).filePath(entry.fileName());
        if (entry.isDir()) {
            if (!copyRecursively(entry.absoluteFilePath(), target))
                return false;
        } else if (entry.isSymLink()) {
            // Preserve the link itself instead of copying what it points at.
            if (!QFile::link(entry.symLinkTarget(), target))
                return false;
        } else {
            if (QFileInfo::exists(target) && !QFile::remove(target))
                return false;
            if (!QFile::copy(entry.absoluteFilePath(), target))
                return false;
        }
    }
    return true;
}

} // namespace

Result migrateDirectory(const QString &oldDir, const QString &newDir)
{
    Result result;
    result.oldPath = QDir::cleanPath(oldDir);
    result.newPath = QDir::cleanPath(newDir);

    const QFileInfo oldInfo(result.oldPath);
    if (!oldInfo.exists() || !oldInfo.isDir())
        return result;

    result.attempted = true;

    // Never overwrite real data in the new location.
    const QFileInfo newInfo(result.newPath);
    if (newInfo.exists()) {
        if (!newInfo.isDir()) {
            result.error = QStringLiteral("target path exists and is not a directory");
            return result;
        }
        if (!QDir(result.newPath).isEmpty()) {
            // Both locations hold data (e.g. an earlier copy fallback or a
            // partial migration). Leave both untouched; nothing is at risk.
            result.error = QStringLiteral("target directory already has data");
            return result;
        }
        if (!QDir().rmdir(result.newPath)) {
            result.error = QStringLiteral("empty target directory could not be removed");
            return result;
        }
    }

    if (!QDir().mkpath(newInfo.absolutePath())) {
        result.error = QStringLiteral("target parent directory could not be created");
        return result;
    }

    // Preferred path: one atomic rename on the same volume. Nothing is copied
    // or deleted, and the old directory is gone only when the rename worked.
    if (QDir().rename(result.oldPath, result.newPath)) {
        result.migrated = true;
        result.renamed = true;
        // Remove the now-empty old parent ("MinecraftServerLauncher") only if
        // it really is empty; other files there are never touched.
        const QString oldParent = oldInfo.absolutePath();
        QDir().rmdir(oldParent);
        return result;
    }

    // Fallback (the old launcher may hold a file lock): copy and keep the old
    // directory as a safety net. The player gets their settings either way.
    if (copyRecursively(result.oldPath, result.newPath)) {
        result.migrated = true;
        result.error = QStringLiteral("rename failed; copied, old directory kept");
    } else {
        result.error = QStringLiteral("copy failed; old directory kept");
    }
    return result;
}

QVector<Result> migrateLegacyAppData()
{
    QVector<Result> results;
    const QStringList newDirs = {
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation),
        QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation),
    };
    QVector<QString> seen;
    for (const QString &newDir : newDirs) {
        if (newDir.isEmpty() || seen.contains(newDir))
            continue;
        seen.append(newDir);
        const QString oldDir = legacySiblingPath(newDir);
        if (oldDir.isEmpty())
            continue;
        results.append(migrateDirectory(oldDir, newDir));
    }
    return results;
}

} // namespace LegacyDataMigration
