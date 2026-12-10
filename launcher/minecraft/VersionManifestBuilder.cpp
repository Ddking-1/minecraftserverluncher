// SPDX-License-Identifier: GPL-3.0-only
#include "VersionManifestBuilder.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QSysInfo>

namespace {

using VersionManifestBuilder::Host;

QString normalizeOs(QString os)
{
    os = os.trimmed().toLower();
    if (os == QLatin1String("osx") || os == QLatin1String("macos")
        || os == QLatin1String("mac"))
        return QStringLiteral("osx");
    if (os == QLatin1String("windows") || os == QLatin1String("win"))
        return QStringLiteral("windows");
    if (os == QLatin1String("linux"))
        return QStringLiteral("linux");
    return os;
}

QString normalizeArch(QString arch)
{
    arch = arch.trimmed().toLower();
    if (arch == QLatin1String("x86_64") || arch == QLatin1String("amd64")
        || arch == QLatin1String("x64"))
        return QStringLiteral("x64");
    if (arch == QLatin1String("aarch64") || arch == QLatin1String("arm64"))
        return QStringLiteral("arm64");
    if (arch == QLatin1String("x86") || arch == QLatin1String("i386")
        || arch == QLatin1String("i686"))
        return QStringLiteral("x86");
    return arch;
}

bool parseObject(const QByteArray &json, QJsonObject *out, QString *error, const QString &label)
{
    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        *error = QStringLiteral("%1 is not valid JSON: %2")
                     .arg(label, parseError.errorString());
        return false;
    }
    *out = doc.object();
    return true;
}

// A rule without a matching OS/arch/feature entry applies. Features are never
// enabled by this launcher, so a rule that requires one does not match.
bool ruleMatches(const QJsonObject &rule, const Host &host)
{
    const QJsonObject os = rule.value(QStringLiteral("os")).toObject();
    if (!os.isEmpty()) {
        const QString name = os.value(QStringLiteral("name")).toString();
        if (!name.isEmpty() && normalizeOs(name) != host.osName)
            return false;
        const QString arch = os.value(QStringLiteral("arch")).toString();
        if (!arch.isEmpty() && normalizeArch(arch) != host.arch)
            return false;
    }
    const QJsonObject features = rule.value(QStringLiteral("features")).toObject();
    for (auto it = features.begin(); it != features.end(); ++it) {
        if (it.value().toBool()) // we enable no optional launcher feature
            return false;
    }
    return true;
}

bool rulesAllow(const QJsonArray &rules, const Host &host)
{
    if (rules.isEmpty())
        return true;
    bool allow = false;
    for (const QJsonValue &value : rules) {
        if (value.isObject() && ruleMatches(value.toObject(), host)) {
            const QString action = value.toObject().value(QStringLiteral("action")).toString();
            allow = action == QLatin1String("allow");
        }
    }
    return allow;
}

QString hostClassifier(const Host &host)
{
    if (host.osName == QLatin1String("windows")) {
        if (host.arch == QLatin1String("arm64"))
            return QStringLiteral("natives-windows-arm64");
        if (host.arch == QLatin1String("x86"))
            return QStringLiteral("natives-windows-x86");
        return QStringLiteral("natives-windows");
    }
    if (host.osName == QLatin1String("osx")) {
        if (host.arch == QLatin1String("arm64"))
            return QStringLiteral("natives-macos-arm64");
        return QStringLiteral("natives-macos");
    }
    if (host.osName == QLatin1String("linux")) {
        if (host.arch == QLatin1String("arm64"))
            return QStringLiteral("natives-linux-arm64");
        return QStringLiteral("natives-linux");
    }
    return QString();
}

QString coordinateClassifier(const QString &coordinate)
{
    QString name = coordinate;
    const int at = name.indexOf(QLatin1Char('@'));
    if (at >= 0)
        name = name.left(at);
    const QStringList parts = name.split(QLatin1Char(':'));
    return parts.size() >= 4 ? parts.at(3) : QString();
}

QJsonObject downloadEntry(const QString &path, const QString &url, const QString &sha1,
                          bool classpath, bool natives, qint64 size)
{
    QJsonObject entry;
    entry.insert(QStringLiteral("path"), path);
    entry.insert(QStringLiteral("url"), url);
    entry.insert(QStringLiteral("sha1"), sha1);
    entry.insert(QStringLiteral("classpath"), classpath);
    if (natives)
        entry.insert(QStringLiteral("natives"), true);
    if (size > 0)
        entry.insert(QStringLiteral("size"), size);
    return entry;
}

void addLibrary(QJsonArray *libraries, QHash<QString, int> *indexByPath, const QJsonObject &entry)
{
    const QString path = entry.value(QStringLiteral("path")).toString();
    const int existing = indexByPath->value(path, -1);
    if (existing >= 0) {
        // Keep the first entry, but fill a hash the earlier one did not have.
        QJsonObject current = libraries->at(existing).toObject();
        if (current.value(QStringLiteral("sha1")).toString().isEmpty()
            && !entry.value(QStringLiteral("sha1")).toString().isEmpty()) {
            current.insert(QStringLiteral("sha1"), entry.value(QStringLiteral("sha1")));
            (*libraries)[existing] = current;
        }
        return;
    }
    indexByPath->insert(path, libraries->size());
    libraries->append(entry);
}

} // namespace

namespace VersionManifestBuilder {

QString hostOsName()
{
#if defined(Q_OS_WIN)
    return QStringLiteral("windows");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("osx");
#elif defined(Q_OS_LINUX)
    return QStringLiteral("linux");
#else
    return QString();
#endif
}

QString hostArch()
{
    return normalizeArch(QSysInfo::currentCpuArchitecture());
}

QString mavenPath(const QString &coordinate)
{
    if (coordinate.isEmpty())
        return QString();

    QString name = coordinate.trimmed();
    QString extension = QStringLiteral("jar");
    const int at = name.indexOf(QLatin1Char('@'));
    if (at >= 0) {
        extension = name.mid(at + 1);
        name = name.left(at);
        if (extension.isEmpty())
            extension = QStringLiteral("jar");
    }

    const QStringList parts = name.split(QLatin1Char(':'));
    if (parts.size() < 3)
        return QString();
    QString group = parts.at(0);
    group.replace(QLatin1Char('.'), QLatin1Char('/'));
    const QString artifact = parts.at(1);
    const QString version = parts.at(2);
    const QString classifier = parts.size() >= 4 ? parts.at(3) : QString();
    if (group.isEmpty() || artifact.isEmpty() || version.isEmpty())
        return QString();

    QString file = artifact + QLatin1Char('-') + version;
    if (!classifier.isEmpty())
        file += QLatin1Char('-') + classifier;
    file += QLatin1Char('.') + extension;
    return QStringLiteral("%1/%2/%3/%4").arg(group, artifact, version, file);
}

QStringList sanitizeJvmArgs(const QStringList &args)
{
    QStringList safe;
    for (const QString &raw : args) {
        const QString arg = raw.trimmed();
        if (arg.isEmpty() || arg.size() > 512)
            continue;
        // A loader profile is data, not code. Anything that can load native
        // code, replace the boot classpath or run a command is refused even if
        // a future upstream profile starts shipping it.
        static const QStringList forbiddenPrefixes = {
            QStringLiteral("-javaagent"),
            QStringLiteral("-agentlib"),
            QStringLiteral("-agentpath"),
            QStringLiteral("-Xbootclasspath"),
            QStringLiteral("-Xrun"),
            QStringLiteral("-XX:OnError"),
            QStringLiteral("-XX:OnOutOfMemoryError"),
        };
        bool forbidden = false;
        for (const QString &prefix : forbiddenPrefixes) {
            if (arg.startsWith(prefix, Qt::CaseInsensitive)) {
                forbidden = true;
                break;
            }
        }
        if (forbidden)
            continue;
        if (arg.startsWith(QLatin1String("-D")) || arg.startsWith(QLatin1String("-XX:"))
            || arg.startsWith(QLatin1String("-X"))) {
            safe.append(arg);
        }
    }
    return safe;
}

bool resolveVersionUrl(const QByteArray &versionManifestJson,
                       const QString &versionId,
                       QString *url,
                       QString *sha1,
                       QString *error)
{
    if (url != nullptr)
        url->clear();
    if (sha1 != nullptr)
        sha1->clear();

    QJsonObject root;
    if (!parseObject(versionManifestJson, &root, error, QStringLiteral("Mojang version manifest")))
        return false;

    const QJsonArray versions = root.value(QStringLiteral("versions")).toArray();
    for (const QJsonValue &value : versions) {
        const QJsonObject version = value.toObject();
        if (version.value(QStringLiteral("id")).toString() != versionId)
            continue;
        const QString versionUrl = version.value(QStringLiteral("url")).toString();
        const QString versionSha1 = version.value(QStringLiteral("sha1")).toString();
        static const QRegularExpression sha1Re(QStringLiteral("^[A-Fa-f0-9]{40}$"));
        if (versionUrl.isEmpty() || !sha1Re.match(versionSha1).hasMatch()) {
            if (error != nullptr)
                *error = QStringLiteral("version %1 has no usable metadata URL").arg(versionId);
            return false;
        }
        if (url != nullptr)
            *url = versionUrl;
        if (sha1 != nullptr)
            *sha1 = versionSha1;
        return true;
    }
    if (error != nullptr)
        *error = QStringLiteral("Minecraft %1 is not listed by Mojang").arg(versionId);
    return false;
}

Result build(const QByteArray &mojangVersionJson,
             const QByteArray &fabricProfileJson,
             const Host &hostIn)
{
    Result result;
    Host host = hostIn;
    if (host.osName.isEmpty())
        host.osName = hostOsName();
    if (host.arch.isEmpty())
        host.arch = hostArch();
    host.osName = normalizeOs(host.osName);
    host.arch = normalizeArch(host.arch);

    QJsonObject mojang;
    if (!parseObject(mojangVersionJson, &mojang, &result.error,
                     QStringLiteral("Mojang version document")))
        return result;

    QJsonObject fabric;
    if (!parseObject(fabricProfileJson, &fabric, &result.error,
                     QStringLiteral("Fabric loader profile")))
        return result;

    const QString minecraftVersion = mojang.value(QStringLiteral("id")).toString();
    if (minecraftVersion.isEmpty()) {
        result.error = QStringLiteral("Mojang version document has no id");
        return result;
    }

    const QJsonObject assetIndex = mojang.value(QStringLiteral("assetIndex")).toObject();
    const QString assetId = assetIndex.value(QStringLiteral("id")).toString();
    const QString assetSha1 = assetIndex.value(QStringLiteral("sha1")).toString();
    const QString assetUrl = assetIndex.value(QStringLiteral("url")).toString();
    if (assetId.isEmpty() || assetSha1.isEmpty() || assetUrl.isEmpty()) {
        result.error = QStringLiteral("Mojang version document has no usable asset index");
        return result;
    }

    const QJsonObject client = mojang.value(QStringLiteral("downloads"))
                                   .toObject()
                                   .value(QStringLiteral("client"))
                                   .toObject();
    const QString clientUrl = client.value(QStringLiteral("url")).toString();
    const QString clientSha1 = client.value(QStringLiteral("sha1")).toString();
    if (clientUrl.isEmpty() || clientSha1.isEmpty()) {
        result.error = QStringLiteral("Mojang version document has no client jar");
        return result;
    }

    QString loaderVersion;
    const QJsonArray fabricLibraries = fabric.value(QStringLiteral("libraries")).toArray();
    for (const QJsonValue &value : fabricLibraries) {
        const QString name = value.toObject().value(QStringLiteral("name")).toString();
        if (name.startsWith(QLatin1String("net.fabricmc:fabric-loader:"))) {
            const QStringList parts = name.split(QLatin1Char(':'));
            if (parts.size() >= 3)
                loaderVersion = parts.at(2);
            break;
        }
    }
    if (loaderVersion.isEmpty()) {
        // The profile id is "fabric-loader-<loader>-<minecraft>".
        const QString profileId = fabric.value(QStringLiteral("id")).toString();
        const QString prefix = QStringLiteral("fabric-loader-");
        if (profileId.startsWith(prefix)) {
            const QString rest = profileId.mid(prefix.size());
            const int dash = rest.indexOf(QLatin1Char('-'));
            if (dash > 0)
                loaderVersion = rest.left(static_cast<int>(dash));
        }
    }

    QString mainClass = fabric.value(QStringLiteral("mainClass")).toString();
    if (mainClass.isEmpty())
        mainClass = mojang.value(QStringLiteral("mainClass")).toString();
    if (mainClass.isEmpty()) {
        result.error = QStringLiteral("no main class in the Mojang or Fabric metadata");
        return result;
    }

    QJsonArray libraries;
    QHash<QString, int> indexByPath;

    // Mojang libraries: game artifacts and host natives.
    const QString wantedClassifier = hostClassifier(host);
    const QJsonArray mojangLibraries = mojang.value(QStringLiteral("libraries")).toArray();
    for (const QJsonValue &value : mojangLibraries) {
        const QJsonObject lib = value.toObject();
        if (!rulesAllow(lib.value(QStringLiteral("rules")).toArray(), host))
            continue;

        const QString name = lib.value(QStringLiteral("name")).toString();
        const QString classifier = coordinateClassifier(name);
        const QJsonObject downloads = lib.value(QStringLiteral("downloads")).toObject();

        if (classifier.startsWith(QLatin1String("natives-"))) {
            if (classifier != wantedClassifier)
                continue;
            const QJsonObject artifact = downloads.value(QStringLiteral("artifact")).toObject();
            const QString path = artifact.value(QStringLiteral("path")).toString();
            if (path.isEmpty())
                continue;
            addLibrary(&libraries, &indexByPath,
                       downloadEntry(path,
                                     artifact.value(QStringLiteral("url")).toString(),
                                     artifact.value(QStringLiteral("sha1")).toString(),
                                     false, true,
                                     static_cast<qint64>(artifact.value(QStringLiteral("size")).toDouble())));
            continue;
        }
        if (!classifier.isEmpty())
            continue; // platform-specific non-native artifact, not needed

        // Legacy "natives" map: the classifier is chosen by OS key.
        const QJsonObject nativesMap = lib.value(QStringLiteral("natives")).toObject();
        if (!nativesMap.isEmpty()) {
            QString osKey;
            if (host.osName == QLatin1String("windows"))
                osKey = QStringLiteral("windows");
            else if (host.osName == QLatin1String("osx"))
                osKey = QStringLiteral("osx");
            else if (host.osName == QLatin1String("linux"))
                osKey = QStringLiteral("linux");
            const QString nativesClassifier =
                nativesMap.value(osKey).toString().replace(QLatin1String("${arch}"),
                                                           host.arch == QLatin1String("x64")
                                                               ? QStringLiteral("64")
                                                               : host.arch);
            const QJsonObject artifact =
                downloads.value(QStringLiteral("classifiers")).toObject()
                    .value(nativesClassifier).toObject();
            const QString path = artifact.value(QStringLiteral("path")).toString();
            if (path.isEmpty() || nativesClassifier.isEmpty())
                continue;
            addLibrary(&libraries, &indexByPath,
                       downloadEntry(path,
                                     artifact.value(QStringLiteral("url")).toString(),
                                     artifact.value(QStringLiteral("sha1")).toString(),
                                     false, true,
                                     static_cast<qint64>(artifact.value(QStringLiteral("size")).toDouble())));
            continue;
        }

        const QJsonObject artifact = downloads.value(QStringLiteral("artifact")).toObject();
        const QString path = artifact.value(QStringLiteral("path")).toString(mavenPath(name));
        const QString url = artifact.value(QStringLiteral("url")).toString();
        const QString sha1 = artifact.value(QStringLiteral("sha1")).toString();
        if (path.isEmpty() || url.isEmpty() || sha1.isEmpty())
            continue;
        addLibrary(&libraries, &indexByPath,
                   downloadEntry(path, url, sha1, true, false,
                                 static_cast<qint64>(artifact.value(QStringLiteral("size")).toDouble())));
    }

    // Fabric loader libraries. Some entries have no published hash; the caller
    // resolves those before activating the manifest.
    for (const QJsonValue &value : fabricLibraries) {
        const QJsonObject lib = value.toObject();
        if (!rulesAllow(lib.value(QStringLiteral("rules")).toArray(), host))
            continue;
        const QString name = lib.value(QStringLiteral("name")).toString();
        const QString path = mavenPath(name);
        if (path.isEmpty())
            continue;
        QString url = lib.value(QStringLiteral("url")).toString();
        if (url.isEmpty())
            url = QStringLiteral("https://libraries.minecraft.net/");
        if (!url.endsWith(QLatin1String(".jar")))
            url = url.endsWith(QLatin1Char('/')) ? url + path : url + QLatin1Char('/') + path;
        addLibrary(&libraries, &indexByPath,
                   downloadEntry(path, url, lib.value(QStringLiteral("sha1")).toString(),
                                 true, false,
                                 static_cast<qint64>(lib.value(QStringLiteral("size")).toDouble())));
    }

    QJsonArray jvmArgsArray;
    const QJsonArray jvmArgs = fabric.value(QStringLiteral("arguments"))
                                   .toObject()
                                   .value(QStringLiteral("jvm"))
                                   .toArray();
    for (const QJsonValue &value : jvmArgs) {
        if (value.isString())
            jvmArgsArray.append(value.toString());
    }
    const QStringList safeJvmArgs = sanitizeJvmArgs(
        [&jvmArgsArray]() {
            QStringList list;
            for (const QJsonValue &value : jvmArgsArray)
                list.append(value.toString());
            return list;
        }());

    QJsonArray components;
    {
        QJsonObject component;
        component.insert(QStringLiteral("uid"), QStringLiteral("net.minecraft"));
        component.insert(QStringLiteral("version"), minecraftVersion);
        component.insert(QStringLiteral("name"), QStringLiteral("Minecraft %1").arg(minecraftVersion));
        components.append(component);
    }
    if (!loaderVersion.isEmpty()) {
        QJsonObject component;
        component.insert(QStringLiteral("uid"), QStringLiteral("net.fabricmc.fabric-loader"));
        component.insert(QStringLiteral("version"), loaderVersion);
        component.insert(QStringLiteral("name"), QStringLiteral("Fabric Loader %1").arg(loaderVersion));
        components.append(component);
    }

    const QJsonObject javaVersion = mojang.value(QStringLiteral("javaVersion")).toObject();

    QJsonObject manifest;
    manifest.insert(QStringLiteral("id"), loaderVersion.isEmpty()
                                               ? minecraftVersion
                                               : QStringLiteral("%1-fabric%2")
                                                     .arg(minecraftVersion, loaderVersion));
    manifest.insert(QStringLiteral("components"), components);
    manifest.insert(QStringLiteral("main_class"), mainClass);
    manifest.insert(QStringLiteral("asset_index"),
                    QJsonObject{{QStringLiteral("id"), assetId},
                                {QStringLiteral("sha1"), assetSha1},
                                {QStringLiteral("url"), assetUrl}});
    manifest.insert(QStringLiteral("client_jar"),
                    QJsonObject{{QStringLiteral("path"),
                                 QStringLiteral("net/minecraft/client/%1/client-%1.jar")
                                     .arg(minecraftVersion)},
                                {QStringLiteral("url"), clientUrl},
                                {QStringLiteral("sha1"), clientSha1}});
    manifest.insert(QStringLiteral("libraries"), libraries);
    if (!safeJvmArgs.isEmpty()) {
        QJsonArray safeArray;
        for (const QString &arg : safeJvmArgs)
            safeArray.append(arg);
        manifest.insert(QStringLiteral("jvm_args"), safeArray);
    }
    if (!javaVersion.isEmpty()) {
        QJsonObject java;
        java.insert(QStringLiteral("major"),
                    javaVersion.value(QStringLiteral("majorVersion")).toInt(21));
        java.insert(QStringLiteral("component"),
                    javaVersion.value(QStringLiteral("component")).toString());
        manifest.insert(QStringLiteral("java_version"), java);
    }

    result.ok = true;
    result.manifest = manifest;
    return result;
}

} // namespace VersionManifestBuilder
