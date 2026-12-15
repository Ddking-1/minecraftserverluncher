// SPDX-License-Identifier: GPL-3.0-only
// Project-owned launcher core. Per-server instance directory creation.
#pragma once

#include <QString>

namespace ServerInstance {

// Instance ids double as directory names, so they are validated before any
// path is built. The pattern matches the backend's launcher server id.
[[nodiscard]] bool isValidId(const QString &id);

// Lower-cases and replaces every unsafe character, so a display-derived id can
// be turned into a valid one without ever creating an unexpected path.
[[nodiscard]] QString sanitizeId(const QString &raw);

struct Spec
{
    QString serverId;
    QString displayName;
    QString minecraftVersion;
    QString fabricLoaderVersion;
};

struct CreateResult
{
    bool ok = false;
    bool created = false;
    QString root;
    QString error;
};

// Creates the instance skeleton for one server: instance.json, launcher.json and
// the .minecraft subdirectories. Idempotent: an existing instance keeps its name
// and settings. Does not write version.json; provisioning owns that file.
CreateResult ensure(const QString &instancesDir, const Spec &spec);

} // namespace ServerInstance
