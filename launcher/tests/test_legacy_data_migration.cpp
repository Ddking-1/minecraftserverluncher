// SPDX-License-Identifier: GPL-3.0-only
// The legacy data migration moves the player's settings/tokens/instances from
// the old MinecraftServerLauncher identity to BareLauncher. It must never
// delete or overwrite data: atomic rename first, copy fallback when locked.
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <cstdio>

#ifdef Q_OS_WIN
#  include <windows.h>
#endif

#include "app/LegacyDataMigration.h"

namespace {

int g_failures = 0;

void check(bool condition, const char *what)
{
    std::fprintf(stderr, "%s: %s\n", condition ? "ok  " : "FAIL", what);
    if (!condition)
        ++g_failures;
}

bool writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    return file.write(data) == data.size();
}

bool fileEquals(const QString &path, const QByteArray &expected)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    return file.readAll() == expected;
}

QString readText(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return QString();
    return QString::fromUtf8(file.readAll());
}

QString escapedBackslashes(QString path)
{
    path.replace(QLatin1Char('/'), QLatin1Char('\\'));
    path.replace(QStringLiteral("\\"), QStringLiteral("\\\\"));
    return path;
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("BareLauncher"));
    QCoreApplication::setApplicationName(QStringLiteral("BareLauncher"));

    // 1. Fresh install: no old directory is a clean no-op.
    {
        QTemporaryDir temp;
        check(temp.isValid(), "temp dir");
        const QString oldDir = temp.filePath("MinecraftServerLauncher/MinecraftLauncher");
        const QString newDir = temp.filePath("BareLauncher/BareLauncher");
        const auto result = LegacyDataMigration::migrateDirectory(oldDir, newDir);
        check(!result.attempted, "no legacy directory -> not attempted");
        check(!result.migrated, "no legacy directory -> not migrated");
        check(!QFileInfo::exists(newDir), "no legacy directory -> nothing created");
    }

    // 2. Atomic rename: data moved, old directory gone, old parent cleaned.
    {
        QTemporaryDir temp;
        const QString oldRoot = temp.filePath("MinecraftServerLauncher");
        const QString oldDir = oldRoot + "/MinecraftLauncher";
        const QString newRoot = temp.filePath("BareLauncher");
        const QString newDir = newRoot + "/BareLauncher";
        check(writeFile(oldDir + "/launcher.json", "{\"theme\":\"dark\"}"), "write settings");
        check(writeFile(oldDir + "/tokens/player.json", "token"), "write token");
        check(writeFile(oldDir + "/skins/a.png", "png"), "write skin");

        const auto result = LegacyDataMigration::migrateDirectory(oldDir, newDir);
        check(result.attempted, "legacy directory found");
        check(result.migrated, "migrated");
        check(result.renamed, "atomic rename used");
        check(!QFileInfo::exists(oldDir), "old directory is gone");
        check(!QFileInfo::exists(oldRoot), "empty old parent is gone");
        check(fileEquals(newDir + "/launcher.json", "{\"theme\":\"dark\"}"), "settings kept");
        check(fileEquals(newDir + "/tokens/player.json", "token"), "token kept");
        check(fileEquals(newDir + "/skins/a.png", "png"), "skin kept");
    }

    // 3. Existing target data is never overwritten or deleted.
    {
        QTemporaryDir temp;
        const QString oldDir = temp.filePath("MinecraftServerLauncher/MinecraftLauncher");
        const QString newDir = temp.filePath("BareLauncher/BareLauncher");
        check(writeFile(oldDir + "/launcher.json", "old"), "write old settings");
        check(writeFile(newDir + "/launcher.json", "new"), "write new settings");

        const auto result = LegacyDataMigration::migrateDirectory(oldDir, newDir);
        check(result.attempted, "both dirs: attempted");
        check(!result.migrated, "both dirs: not migrated");
        check(!result.error.isEmpty(), "both dirs: reason recorded");
        check(fileEquals(oldDir + "/launcher.json", "old"), "old data untouched");
        check(fileEquals(newDir + "/launcher.json", "new"), "new data untouched");
    }

    // 4. Empty target directory is replaced by the moved data.
    {
        QTemporaryDir temp;
        const QString oldDir = temp.filePath("MinecraftServerLauncher/MinecraftLauncher");
        const QString newDir = temp.filePath("BareLauncher/BareLauncher");
        check(writeFile(oldDir + "/launcher.json", "settings"), "write old settings");
        check(QDir().mkpath(newDir), "empty target exists");

        const auto result = LegacyDataMigration::migrateDirectory(oldDir, newDir);
        check(result.migrated && result.renamed, "empty target: renamed");
        check(fileEquals(newDir + "/launcher.json", "settings"), "empty target: data kept");
        check(!QFileInfo::exists(oldDir), "empty target: old gone");
    }

    // 5. Extra files in the old parent are never touched.
    {
        QTemporaryDir temp;
        const QString oldRoot = temp.filePath("MinecraftServerLauncher");
        const QString oldDir = oldRoot + "/MinecraftLauncher";
        const QString newDir = temp.filePath("BareLauncher/BareLauncher");
        check(writeFile(oldDir + "/launcher.json", "settings"), "write settings");
        check(writeFile(oldRoot + "/other.txt", "keep"), "write sibling");

        const auto result = LegacyDataMigration::migrateDirectory(oldDir, newDir);
        check(result.migrated, "sibling case: migrated");
        check(fileEquals(oldRoot + "/other.txt", "keep"), "sibling file kept");
    }

    // 6. A non-directory at the target path blocks the migration safely.
    {
        QTemporaryDir temp;
        const QString oldDir = temp.filePath("MinecraftServerLauncher/MinecraftLauncher");
        const QString newDir = temp.filePath("BareLauncher/BareLauncher");
        check(writeFile(oldDir + "/launcher.json", "settings"), "write settings");
        check(writeFile(newDir, "not a dir"), "write target file");

        const auto result = LegacyDataMigration::migrateDirectory(oldDir, newDir);
        check(!result.migrated, "target file: not migrated");
        check(!result.error.isEmpty(), "target file: reason recorded");
        check(fileEquals(oldDir + "/launcher.json", "settings"), "target file: old kept");
    }

    // 7. Absolute legacy paths inside launcher.json files are rewritten on
    //    rename (forward slash, backslash, JSON-escaped, case-insensitive).
    {
        QTemporaryDir temp;
        const QString oldRoot = temp.filePath("MinecraftServerLauncher");
        const QString oldDir = oldRoot + "/MinecraftLauncher";
        const QString newDir = temp.filePath("BareLauncher/BareLauncher");
        const QString oldFwd = QDir::cleanPath(oldDir);
        const QString newFwd = QDir::cleanPath(newDir);
        const QString oldFwdLowerCaseDrive =
            oldFwd.left(1).toLower() + oldFwd.mid(1);

        const QString globalJson = QStringLiteral(
            "{\n    \"java_path\": \"%1/jre/bin/java.exe\",\n"
            "    \"theme\": \"dark\"\n}\n").arg(oldFwdLowerCaseDrive);
        check(writeFile(oldDir + "/launcher.json", globalJson.toUtf8()),
              "rewrite: write global settings");

        const QString instanceJson = QStringLiteral(
            "{\n    \"java_path\": \"%1/instances/koppany/runtime/bin/java.exe\",\n"
            "    \"max_memory_mb\": 8192\n}\n").arg(escapedBackslashes(oldDir));
        check(writeFile(oldDir + "/instances/koppany/launcher.json", instanceJson.toUtf8()),
              "rewrite: write instance settings");

        const QString unrelatedJson = QStringLiteral(
            "{\n    \"java_path\": \"C:/Tools/jre/bin/java.exe\"\n}\n");
        check(writeFile(oldDir + "/instances/other/launcher.json", unrelatedJson.toUtf8()),
              "rewrite: write unrelated instance settings");

        const auto result = LegacyDataMigration::migrateDirectory(oldDir, newDir);
        check(result.migrated && result.renamed, "rewrite: migrated");
        check(result.rewrittenFiles.size() == 2, "rewrite: two files rewritten");

        const QString globalAfter = readText(newDir + "/launcher.json");
        check(globalAfter.contains(newFwd + "/jre/bin/java.exe"),
              "rewrite: global forward-slash path updated");
        check(!globalAfter.contains(oldFwdLowerCaseDrive, Qt::CaseInsensitive),
              "rewrite: global old path gone");
        check(globalAfter.contains(QStringLiteral("\"theme\": \"dark\"")),
              "rewrite: other settings kept");

        const QString instanceAfter =
            readText(newDir + "/instances/koppany/launcher.json");
        check(instanceAfter.contains(escapedBackslashes(newDir)
                                     + "/instances/koppany/runtime/bin/java.exe"),
              "rewrite: instance JSON-escaped path updated");
        check(!instanceAfter.contains(escapedBackslashes(oldDir), Qt::CaseInsensitive),
              "rewrite: instance old path gone");
        check(instanceAfter.contains(QStringLiteral("\"max_memory_mb\": 8192")),
              "rewrite: instance other settings kept");

        const QString unrelatedAfter =
            readText(newDir + "/instances/other/launcher.json");
        check(unrelatedAfter.contains(QStringLiteral("C:/Tools/jre/bin/java.exe")),
              "rewrite: unrelated absolute path kept");
    }

#ifdef Q_OS_WIN
    // 8. Copy fallback (rename blocked by an open directory handle) still
    //    rewrites the legacy paths in the copy and keeps the old directory.
    {
        QTemporaryDir temp;
        const QString oldDir = temp.filePath("MinecraftServerLauncher/MinecraftLauncher");
        const QString newDir = temp.filePath("BareLauncher/BareLauncher");
        const QString oldFwd = QDir::cleanPath(oldDir);
        const QString newFwd = QDir::cleanPath(newDir);
        const QString instanceJson = QStringLiteral(
            "{\n    \"java_path\": \"%1/instances/koppany/runtime/bin/java.exe\"\n}\n")
            .arg(oldFwd);
        check(writeFile(oldDir + "/instances/koppany/launcher.json", instanceJson.toUtf8()),
              "copy fallback: write instance settings");

        const QString oldNative = QDir::toNativeSeparators(oldDir);
        const HANDLE dirHandle = CreateFileW(
            reinterpret_cast<LPCWSTR>(oldNative.utf16()), GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
            FILE_FLAG_BACKUP_SEMANTICS, nullptr);
        check(dirHandle != INVALID_HANDLE_VALUE, "copy fallback: lock directory");

        const auto result = LegacyDataMigration::migrateDirectory(oldDir, newDir);
        if (dirHandle != INVALID_HANDLE_VALUE)
            CloseHandle(dirHandle);

        check(result.migrated && !result.renamed, "copy fallback: copy used");
        check(result.rewrittenFiles.size() == 1, "copy fallback: one file rewritten");
        check(QFileInfo::exists(oldDir + "/instances/koppany/launcher.json"),
              "copy fallback: old directory kept");
        const QString copiedAfter = readText(newDir + "/instances/koppany/launcher.json");
        check(copiedAfter.contains(newFwd + "/instances/koppany/runtime/bin/java.exe"),
              "copy fallback: copied path rewritten");
        check(!copiedAfter.contains(oldFwd, Qt::CaseInsensitive),
              "copy fallback: copied old path gone");
    }

    // 9. A failed copy removes the partial target so the next start can retry.
    {
        QTemporaryDir temp;
        const QString oldDir = temp.filePath("MinecraftServerLauncher/MinecraftLauncher");
        const QString newDir = temp.filePath("BareLauncher/BareLauncher");
        check(writeFile(oldDir + "/a-keep.txt", "keep"), "copy failure: write earlier file");
        check(writeFile(oldDir + "/z-locked.dat", "locked"), "copy failure: write locked file");

        const QString lockedNative = QDir::toNativeSeparators(oldDir + "/z-locked.dat");
        const HANDLE fileHandle = CreateFileW(
            reinterpret_cast<LPCWSTR>(lockedNative.utf16()), GENERIC_READ, 0, nullptr,
            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        check(fileHandle != INVALID_HANDLE_VALUE, "copy failure: lock source file");

        const auto result = LegacyDataMigration::migrateDirectory(oldDir, newDir);
        if (fileHandle != INVALID_HANDLE_VALUE)
            CloseHandle(fileHandle);

        check(!result.migrated, "copy failure: not migrated");
        check(!result.error.isEmpty(), "copy failure: reason recorded");
        check(!QFileInfo::exists(newDir), "copy failure: partial target removed");
        check(fileEquals(oldDir + "/a-keep.txt", "keep"), "copy failure: old data kept");
    }
#endif

    // 10. The real entry point works on a first run, when the new directories
    //     do not exist yet (the bug: QDir::cdUp() fails on a missing path, so
    //     the legacy sibling was not found and migration silently never ran).
    {
        QStandardPaths::setTestModeEnabled(true);
        const QString newRoam =
            QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        const QString newLocal =
            QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
        // Remove leftovers of an interrupted earlier test run (test mode only),
        // including the BareLauncher parent so the first-run case (no parent,
        // no target directory) is reproduced faithfully.
        QDir(newRoam).removeRecursively();
        QDir(newLocal).removeRecursively();
        QDir(QFileInfo(newRoam).absolutePath()).removeRecursively();
        QDir(QFileInfo(newLocal).absolutePath()).removeRecursively();
        // String based on purpose: the new directory does not exist yet, so
        // QDir::cdUp() cannot be used to derive the legacy sibling here.
        const auto sibling = [](const QString &newDir) {
            const QFileInfo info(newDir);
            const QFileInfo appDir(info.absolutePath());
            return QDir(appDir.absolutePath())
                .filePath(QStringLiteral("MinecraftServerLauncher/MinecraftLauncher"));
        };
        const QString oldRoam = sibling(newRoam);
        const QString oldLocal = sibling(newLocal);
        check(!QFileInfo::exists(newRoam), "appdata entry: new roaming absent");
        check(!QFileInfo::exists(newLocal), "appdata entry: new local absent");
        check(writeFile(oldRoam + "/instances/koppany/instance.json", "{\"id\":\"koppany\"}"),
              "appdata entry: write instance");
        check(writeFile(oldRoam + "/skins/index.json", "{}"), "appdata entry: write skins");
        check(writeFile(oldLocal + "/launcher.json", "{\"server_id\":\"koppany\"}"),
              "appdata entry: write local settings");

        const auto results = LegacyDataMigration::migrateLegacyAppData();
        bool roamOk = false;
        bool localOk = false;
        for (const auto &r : results) {
            if (QDir::cleanPath(r.newPath) == QDir::cleanPath(newRoam))
                roamOk = r.migrated;
            if (QDir::cleanPath(r.newPath) == QDir::cleanPath(newLocal))
                localOk = r.migrated;
        }
        check(roamOk, "appdata entry: roaming migrated");
        check(localOk, "appdata entry: local migrated");
        check(fileEquals(newRoam + "/instances/koppany/instance.json", "{\"id\":\"koppany\"}"),
              "appdata entry: instance kept");
        check(fileEquals(newRoam + "/skins/index.json", "{}"), "appdata entry: skins kept");
        check(fileEquals(newLocal + "/launcher.json", "{\"server_id\":\"koppany\"}"),
              "appdata entry: local settings kept");
        check(!QFileInfo::exists(oldRoam), "appdata entry: old roaming gone");
        check(!QFileInfo::exists(oldLocal), "appdata entry: old local gone");

        // Clean the shared test-mode directories for the next run.
        QDir(newRoam).removeRecursively();
        QDir(newLocal).removeRecursively();
        QDir(QFileInfo(newRoam).absolutePath()).removeRecursively();
        QDir(QFileInfo(newLocal).absolutePath()).removeRecursively();
        QStandardPaths::setTestModeEnabled(false);
    }

    if (g_failures == 0)
        std::fprintf(stderr, "legacy_data_migration: all checks passed\n");
    return g_failures == 0 ? 0 : 1;
}
