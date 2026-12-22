// SPDX-License-Identifier: GPL-3.0-only
// The legacy data migration moves the player's settings/tokens/instances from
// the old MinecraftServerLauncher identity to BareLauncher. It must never
// delete or overwrite data: atomic rename first, copy fallback when locked.
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <cstdio>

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

} // namespace

int main()
{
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

    if (g_failures == 0)
        std::fprintf(stderr, "legacy_data_migration: all checks passed\n");
    return g_failures == 0 ? 0 : 1;
}
