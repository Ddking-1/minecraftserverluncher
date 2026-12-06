// SPDX-License-Identifier: GPL-3.0-only
// Regression test: saving an instance's version.json must not destroy the
// launch metadata (libraries, asset_index, main_class, client_jar) that
// ResolveLibraries / ResolveAssets / LauncherPartLaunch read back.
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"

#include <cstdio>

static int failures = 0;
static void check(bool cond, const char *msg)
{
    if (!cond) {
        std::fprintf(stderr, "FAIL: %s\n", msg);
        ++failures;
    }
}

static bool writeVersion(const QString &path, const QJsonObject &obj)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.write(QJsonDocument(obj).toJson(QJsonDocument::Compact));
    f.close();
    return true;
}

static QJsonObject readVersion(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QJsonObject();
    return QJsonDocument::fromJson(f.readAll()).object();
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);

    QTemporaryDir dir;
    check(dir.isValid(), "temporary dir");
    if (failures)
        return 1;

    const QString instanceRoot = dir.filePath(QStringLiteral("instance"));
    QDir().mkpath(instanceRoot);
    const QString versionPath = instanceRoot + QStringLiteral("/version.json");

    // The launch metadata another component owns, which a save must preserve.
    QJsonArray libraries;
    QJsonObject lib;
    lib.insert(QStringLiteral("path"), QStringLiteral("org/example/libA.jar"));
    lib.insert(QStringLiteral("sha1"), QString(40, QLatin1Char('b')));
    lib.insert(QStringLiteral("url"), QStringLiteral("https://example.invalid/libA.jar"));
    lib.insert(QStringLiteral("classpath"), false);
    libraries.append(lib);

    QJsonObject assetIndex;
    assetIndex.insert(QStringLiteral("id"), QStringLiteral("24"));
    assetIndex.insert(QStringLiteral("sha1"), QString(40, QLatin1Char('c')));
    assetIndex.insert(QStringLiteral("url"), QStringLiteral("https://example.invalid/assets.json"));

    QJsonObject clientJar;
    clientJar.insert(QStringLiteral("path"), QStringLiteral("versions/1.21.11/1.21.11.jar"));
    clientJar.insert(QStringLiteral("sha1"), QString(40, QLatin1Char('d')));
    clientJar.insert(QStringLiteral("url"), QStringLiteral("https://example.invalid/client.jar"));

    QJsonArray components;
    QJsonObject component;
    component.insert(QStringLiteral("uid"), QStringLiteral("net.minecraft"));
    component.insert(QStringLiteral("version"), QStringLiteral("1.21.11"));
    component.insert(QStringLiteral("name"), QStringLiteral("Minecraft"));
    components.append(component);

    QJsonObject original;
    original.insert(QStringLiteral("main_class"), QStringLiteral("net.minecraft.client.main.Main"));
    original.insert(QStringLiteral("client_jar"), clientJar);
    original.insert(QStringLiteral("libraries"), libraries);
    original.insert(QStringLiteral("asset_index"), assetIndex);
    original.insert(QStringLiteral("components"), components);

    if (!writeVersion(versionPath, original)) {
        std::fprintf(stderr, "FAIL: could not write version.json\n");
        return 1;
    }

    MinecraftInstance instance;
    instance.setInstanceRoot(instanceRoot);
    PackProfile *profile = instance.getPackProfile();
    check(profile->load(), "load version.json");
    check(profile->mainClass() == QStringLiteral("net.minecraft.client.main.Main"),
          "main_class read from metadata");
    check(profile->assetIndexId() == QStringLiteral("24"), "asset_index.id read from metadata");

    // Change the component list, then save: only "components" may change.
    QVector<Component> updated = profile->components();
    Component fabric;
    fabric.uid = QStringLiteral("net.fabricmc.fabric-loader");
    fabric.version = QStringLiteral("0.19.2");
    fabric.name = QStringLiteral("Fabric Loader");
    updated.push_back(fabric);
    profile->setComponents(updated);
    check(profile->save(), "save version.json");

    const QJsonObject after = readVersion(versionPath);
    check(after.contains(QStringLiteral("libraries")), "libraries survive save");
    check(after.value(QStringLiteral("libraries")).toArray() == libraries,
          "libraries content unchanged");
    check(after.contains(QStringLiteral("asset_index")), "asset_index survives save");
    check(after.value(QStringLiteral("asset_index")).toObject() == assetIndex,
          "asset_index content unchanged");
    check(after.value(QStringLiteral("main_class")).toString()
              == QStringLiteral("net.minecraft.client.main.Main"),
          "main_class survives save");
    check(after.value(QStringLiteral("client_jar")).toObject() == clientJar,
          "client_jar survives save");

    const QJsonArray savedComponents = after.value(QStringLiteral("components")).toArray();
    check(savedComponents.size() == 2, "components replaced with the new list");
    check(savedComponents.last().toObject().value(QStringLiteral("uid")).toString()
              == QStringLiteral("net.fabricmc.fabric-loader"),
          "new component persisted");

    // A save on a fresh instance without an existing file still works.
    const QString freshRoot = dir.filePath(QStringLiteral("fresh"));
    QDir().mkpath(freshRoot);
    MinecraftInstance fresh;
    fresh.setInstanceRoot(freshRoot);
    fresh.getPackProfile()->setComponents(updated);
    check(fresh.getPackProfile()->save(), "save without an existing version.json");
    const QJsonObject freshJson = readVersion(freshRoot + QStringLiteral("/version.json"));
    check(freshJson.value(QStringLiteral("components")).toArray().size() == 2,
          "fresh save wrote the components");

    if (failures == 0)
        std::printf("pack_profile: all checks passed\n");
    return failures == 0 ? 0 : 1;
}
