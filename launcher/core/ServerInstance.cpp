// SPDX-License-Identifier: GPL-3.0-only
#include "ServerInstance.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonObject>
#include <QRegularExpression>

#include "InstancePersistence.h"

namespace ServerInstance {

bool isValidId(const QString &id)
{
    static const QRegularExpression re(QStringLiteral("^[a-z0-9][a-z0-9_-]{0,63}$"));
    return re.match(id).hasMatch();
}

QString sanitizeId(const QString &raw)
{
    QString out;
    out.reserve(raw.size());
    for (const QChar c : raw.toLower()) {
        if ((c >= QLatin1Char('a') && c <= QLatin1Char('z'))
            || (c >= QLatin1Char('0') && c <= QLatin1Char('9')) || c == QLatin1Char('-')
            || c == QLatin1Char('_')) {
            out.append(c);
        } else if (!out.isEmpty() && out.back() != QLatin1Char('-')) {
            out.append(QLatin1Char('-'));
        }
    }
    while (out.endsWith(QLatin1Char('-')))
        out.chop(1);
    if (out.size() > 64)
        out = out.left(64);
    return out;
}

CreateResult ensure(const QString &instancesDir, const Spec &spec)
{
    CreateResult result;
    if (instancesDir.trimmed().isEmpty()) {
        result.error = QStringLiteral("no instances directory configured");
        return result;
    }
    if (!isValidId(spec.serverId)) {
        result.error = QStringLiteral("invalid server id: %1").arg(spec.serverId);
        return result;
    }

    const QString root = QDir(instancesDir).absoluteFilePath(spec.serverId);
    result.root = root;

    const QStringList dirs = {
        root,
        root + QStringLiteral("/.minecraft"),
        root + QStringLiteral("/.minecraft/mods"),
        root + QStringLiteral("/.minecraft/config"),
        root + QStringLiteral("/.minecraft/libraries"),
        root + QStringLiteral("/.minecraft/assets"),
    };
    for (const QString &dir : dirs) {
        if (!QDir().mkpath(dir)) {
            result.error = QStringLiteral("cannot create %1").arg(dir);
            return result;
        }
    }

    // instance.json: created once. A renamed instance keeps its name; only a
    // missing id is filled in so an older instance stays launchable.
    const QString metaPath = root + QStringLiteral("/instance.json");
    QJsonObject metaObject;
    if (InstancePersistence::readJsonFile(metaPath, metaObject) && !metaObject.isEmpty()) {
        InstanceMetadata meta = InstancePersistence::metadataFromJson(metaObject);
        bool changed = false;
        if (meta.id != spec.serverId) {
            meta.id = spec.serverId;
            changed = true;
        }
        if (meta.name.isEmpty() && !spec.displayName.isEmpty()) {
            meta.name = spec.displayName;
            changed = true;
        }
        if (meta.type.isEmpty()) {
            meta.type = QStringLiteral("MinecraftInstance");
            changed = true;
        }
        if (changed
            && !InstancePersistence::writeJsonFile(
                metaPath, InstancePersistence::metadataToJson(meta))) {
            result.error = QStringLiteral("cannot write %1").arg(metaPath);
            return result;
        }
    } else {
        InstanceMetadata meta;
        meta.id = spec.serverId;
        meta.name = spec.displayName.isEmpty() ? spec.serverId : spec.displayName;
        meta.type = QStringLiteral("MinecraftInstance");
        meta.traits = QStringList{QStringLiteral("minecraft")};
        if (!spec.fabricLoaderVersion.isEmpty())
            meta.traits << QStringLiteral("fabric") << QStringLiteral("modloader");
        if (!InstancePersistence::writeJsonFile(
                metaPath, InstancePersistence::metadataToJson(meta))) {
            result.error = QStringLiteral("cannot write %1").arg(metaPath);
            return result;
        }
        result.created = true;
    }

    // launcher.json: memory defaults, written only on first creation. The
    // existing per-instance settings are never overwritten here.
    const QString settingsPath = root + QStringLiteral("/launcher.json");
    if (!QFileInfo::exists(settingsPath)) {
        LauncherSettings settings;
        if (!InstancePersistence::writeJsonFile(
                settingsPath, InstancePersistence::settingsToJson(settings))) {
            result.error = QStringLiteral("cannot write %1").arg(settingsPath);
            return result;
        }
    }

    result.ok = true;
    return result;
}

} // namespace ServerInstance
