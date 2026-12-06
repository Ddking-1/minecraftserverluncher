// SPDX-License-Identifier: GPL-3.0-only
// Project-owned launcher core. Launch step that prepares native libraries.
#pragma once

#include <QString>
#include <QStringList>

#include "launch/LaunchStep.h"

class MinecraftInstance;
class ResolveLibraries;

// Unpacks the native jars ResolveLibraries resolved into the instance's natives
// directory, which is what -Djava.library.path points at. Only entries with the
// host platform's native extension are written; anything else is logged and
// skipped so a stray text file in a jar cannot fail a launch.
//
// The jars are not re-downloaded or re-verified here: ResolveLibraries already
// did that and only publishes jars it wrote itself. Every archive entry name is
// still treated as untrusted, and the natives directory is only cleaned after
// it has been confirmed to be the expected one under the instance root, so this
// step can never touch files it does not own.
class ExtractNatives : public LaunchStep
{
    Q_OBJECT
public:
    ExtractNatives(LaunchTask *parent, MinecraftInstance *instance,
                   ResolveLibraries *libraries = nullptr);

    void executeTask() override;

    // Files written by the last successful run, as absolute paths. Empty when
    // the step has not run or failed.
    [[nodiscard]] QStringList extractedFiles() const;

private:
    bool extractJar(const QString &jarPath, QStringList &written, QString *error);
    bool cleanNativesDir(const QString &nativesDir, QString *error);

    MinecraftInstance *m_instance;
    ResolveLibraries *m_libraries;
    QStringList m_extracted;
};
