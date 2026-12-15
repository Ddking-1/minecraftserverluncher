// SPDX-License-Identifier: GPL-3.0-only
// Project-owned launcher core. Composes the launch manifest (version.json)
// from the official Mojang version document and the Fabric loader profile.
#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace VersionManifestBuilder {

// Host identity used to evaluate Mojang library rules and to pick the native
// classifier. The defaults describe the running machine.
struct Host
{
    QString osName; // windows | osx | linux
    QString arch;   // x86 | x64 | arm64
};

struct Result
{
    bool ok = false;
    QString error;
    QJsonObject manifest;
};

[[nodiscard]] QString hostOsName();
[[nodiscard]] QString hostArch();

// Builds the simplified manifest that ResolveLibraries, ResolveAssets and
// LauncherPartLaunch consume. The Mojang document supplies the game artifacts,
// asset index and client jar; the Fabric profile supplies the main class, the
// loader libraries and its JVM arguments. Only artifacts that apply to the host
// are kept. A library whose hash is missing (Fabric publishes some entries
// without one) keeps an empty "sha1" so the caller can resolve it before the
// manifest is activated; nothing unverified is ever launched.
//
// On failure the result has ok == false and a human-readable error; the caller
// must keep the previous manifest.
Result build(const QByteArray &mojangVersionJson,
             const QByteArray &fabricProfileJson,
             const Host &host = {});

// Reads version_manifest_v2.json and returns the download URL and SHA-1 of one
// version document. Used to discover the current metadata URL without pinning
// an ever-changing package hash in the launcher.
bool resolveVersionUrl(const QByteArray &versionManifestJson,
                       const QString &versionId,
                       QString *url,
                       QString *sha1,
                       QString *error);

// Converts a Maven coordinate ("group:artifact:version[:classifier][@ext]") to
// the repository-relative path. Returns an empty string when the coordinate is
// malformed.
[[nodiscard]] QString mavenPath(const QString &coordinate);

// Sanitises loader JVM arguments. Only benign property and diagnostic flags are
// kept: an agent, a boot classpath override or a command runner would let a
// manifest execute arbitrary code, so they are dropped. The caller still owns
// the final allow-list policy at launch time.
[[nodiscard]] QStringList sanitizeJvmArgs(const QStringList &args);

} // namespace VersionManifestBuilder
