// SPDX-License-Identifier: GPL-3.0-only
#include "app/LegacyDataMigration.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>

namespace LegacyDataMigration {
namespace {

QString legacySiblingPath(const QString &newDir)
{
    // newDir: <base>/BareLauncher/BareLauncher
    // oldDir: <base>/MinecraftServerLauncher/MinecraftLauncher
    // Computed from the string only: QDir::cdUp() fails when the directory or
    // its parent does not exist yet (the normal first-run case), which used to
    // make the migration silently do nothing.
    const QFileInfo info(newDir);
    const QFileInfo appDir(info.absolutePath());
    if (appDir.absolutePath().isEmpty())
        return QString();
    return QDir(appDir.absolutePath())
        .filePath(QStringLiteral("MinecraftServerLauncher/MinecraftLauncher"));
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

// Replaces every occurrence of needle ignoring case. Used for stale absolute
// paths inside JSON files, where the drive letter casing may differ from what
// the migration received.
void replaceCaseInsensitive(QString &text, const QString &needle, const QString &replacement)
{
    if (needle.isEmpty())
        return;
    int from = 0;
    while (true) {
        const int index = text.indexOf(needle, from, Qt::CaseInsensitive);
        if (index < 0)
            break;
        text.replace(index, needle.size(), replacement);
        from = index + replacement.size();
    }
}

// Rewrites oldRoot references to newRoot in a JSON file. Covers forward-slash
// paths ("C:/..."), native backslash paths ("C:\...") and the JSON-escaped
// form of the backslash paths ("C:\\..."). Returns true when the file changed
// and was written atomically.
bool rewriteLegacyPathsInFile(const QString &filePath, const QString &oldRoot,
                              const QString &newRoot)
{
    QFile input(filePath);
    if (!input.open(QIODevice::ReadOnly))
        return false;
    const QString original = QString::fromUtf8(input.readAll());
    input.close();

    const QString oldClean = QDir::cleanPath(oldRoot);
    const QString newClean = QDir::cleanPath(newRoot);
    if (oldClean.isEmpty() || newClean.isEmpty() || oldClean == newClean)
        return false;

    QString oldBack = oldClean;
    oldBack.replace(QLatin1Char('/'), QLatin1Char('\\'));
    QString newBack = newClean;
    newBack.replace(QLatin1Char('/'), QLatin1Char('\\'));
    QString oldEscaped = oldBack;
    oldEscaped.replace(QStringLiteral("\\"), QStringLiteral("\\\\"));
    QString newEscaped = newBack;
    newEscaped.replace(QStringLiteral("\\"), QStringLiteral("\\\\"));

    QString updated = original;
    // Escaped and single-backslash forms are disjoint for a full path, so the
    // order does not matter; replacing the escaped form first avoids touching
    // anything that merely shares a suffix.
    replaceCaseInsensitive(updated, oldEscaped, newEscaped);
    replaceCaseInsensitive(updated, oldBack, newBack);
    replaceCaseInsensitive(updated, oldClean, newClean);
    if (updated == original)
        return false;

    QSaveFile output(filePath);
    if (!output.open(QIODevice::WriteOnly))
        return false;
    const QByteArray bytes = updated.toUtf8();
    if (output.write(bytes) != bytes.size()) {
        output.cancelWriting();
        return false;
    }
    return output.commit();
}

// The settings files that can hold absolute paths into the launcher data
// directory: the global launcher.json and each instance's launcher.json.
QStringList launcherJsonFiles(const QString &rootDir)
{
    QStringList files;
    const QString global = QDir(rootDir).filePath(QStringLiteral("launcher.json"));
    if (QFileInfo::exists(global))
        files.append(global);

    const QDir instances(QDir(rootDir).filePath(QStringLiteral("instances")));
    if (instances.exists()) {
        const QFileInfoList entries =
            instances.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QFileInfo &entry : entries) {
            const QString instanceFile =
                QDir(entry.absoluteFilePath()).filePath(QStringLiteral("launcher.json"));
            if (QFileInfo::exists(instanceFile))
                files.append(instanceFile);
        }
    }
    return files;
}

void rewriteLegacyPaths(Result &result)
{
    for (const QString &file : launcherJsonFiles(result.newPath)) {
        if (rewriteLegacyPathsInFile(file, result.oldPath, result.newPath))
            result.rewrittenFiles.append(file);
    }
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
        rewriteLegacyPaths(result);
        return result;
    }

    // Fallback (the old launcher may hold a file lock): copy and keep the old
    // directory as a safety net. The player gets their settings either way.
    if (copyRecursively(result.oldPath, result.newPath)) {
        result.migrated = true;
        result.error = QStringLiteral("rename failed; copied, old directory kept");
        rewriteLegacyPaths(result);
    } else {
        // The target was created by this attempt (an existing empty target was
        // removed above), so remove the partial copy to let the next start
        // retry instead of seeing a half-migrated "target already has data".
        QDir(result.newPath).removeRecursively();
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
