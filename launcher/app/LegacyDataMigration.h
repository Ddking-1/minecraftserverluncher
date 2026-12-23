// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

// One-time migration of the launcher's per-user data from the old
// "MinecraftServerLauncher/MinecraftLauncher" identity to "BareLauncher".
//
// The migration deliberately prefers an atomic directory rename over a
// copy+delete: it is instant even for multi-gigabyte instance folders and it
// never deletes the player's data. If the rename cannot be done (for example
// because the old launcher is still running and holds a lock), the data is
// copied instead and the old directory is left untouched.
namespace LegacyDataMigration {

struct Result
{
    bool attempted = false; // an old directory was found
    bool migrated = false;  // data is now reachable at newPath
    bool renamed = false;   // atomic rename succeeded (the old path is gone)
    QString oldPath;
    QString newPath;
    QString error;
    // launcher.json files under newPath whose legacy absolute paths (for
    // example the instance's java_path) were rewritten to the new location.
    QStringList rewrittenFiles;
};

// Moves oldDir to newDir when possible. Never overwrites or deletes an
// existing non-empty newDir. An empty newDir is replaced by the moved data.
// After a successful migration, absolute paths that point into oldDir are
// rewritten in newDir/launcher.json and newDir/instances/*/launcher.json.
Result migrateDirectory(const QString &oldDir, const QString &newDir);

// Runs migrateDirectory for the roaming (AppData) and local (AppConfig)
// locations used by QStandardPaths for the new application identity.
QVector<Result> migrateLegacyAppData();

} // namespace LegacyDataMigration
