// SPDX-License-Identifier: GPL-3.0-only
// Project-owned launcher core. Launch step that resolves game libraries.
#pragma once

#include <QStringList>

#include "launch/LaunchStep.h"

class MinecraftInstance;

// Resolves the instance's library files from the instance `version.json` metadata
// (DECISION-005: the self-hosted backend is the metadata source). Every
// download is SHA-1 verified before an atomic write and any metadata, path or
// hash mismatch fails the launch instead of proceeding.
class ResolveLibraries : public LaunchStep
{
    Q_OBJECT
public:
    ResolveLibraries(LaunchTask *parent, MinecraftInstance *instance);

    void executeTask() override;

    // Absolute jar paths in classpath order: the client jar first (when the
    // metadata declares one), then the libraries whose metadata does not set
    // "classpath": false. Only paths that passed the path guards and exist on
    // disk are listed, so the launch step never sees raw metadata strings.
    [[nodiscard]] QStringList resolvedJars() const;

    // Absolute paths of the library jars declared with "natives": true, whose
    // artefact path classifies to this host and which were written to disk by
    // this run. ExtractNatives unpacks exactly these; it never re-downloads or
    // re-verifies anything.
    [[nodiscard]] QStringList nativeJars() const;

private:
    MinecraftInstance *m_instance;
    QStringList m_resolvedJars;
    QStringList m_nativeJars;
};
