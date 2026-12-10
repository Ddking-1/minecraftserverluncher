// SPDX-License-Identifier: GPL-3.0-only
// Test fixtures for test_instance_provisioning.cpp. Kept out of the test
// translation unit on purpose: moc parses the test source and the JSON raw
// strings below are not part of the class it has to find. Moving them here
// keeps moc's input small and unambiguous.
#pragma once

#include <QByteArray>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QVector>

namespace InstanceProvisioningFixtures {

inline const QString kSha1A =
    QStringLiteral("0123456789abcdef0123456789abcdef01234567");
inline const QString kSha1B =
    QStringLiteral("89abcdef0123456789abcdef0123456789abcdef");

inline quint32 crc32(const QByteArray &data)
{
    static quint32 table[256];
    static bool ready = false;
    if (!ready) {
        for (quint32 i = 0; i < 256; ++i) {
            quint32 c = i;
            for (int k = 0; k < 8; ++k)
                c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        ready = true;
    }
    quint32 crc = 0xFFFFFFFFu;
    for (const char ch : data)
        crc = table[(crc ^ static_cast<quint8>(ch)) & 0xFF] ^ (crc >> 8);
    return crc ^ 0xFFFFFFFFu;
}

inline void appendLe16(QByteArray *out, quint16 value)
{
    out->append(static_cast<char>(value & 0xFF));
    out->append(static_cast<char>((value >> 8) & 0xFF));
}

inline void appendLe32(QByteArray *out, quint32 value)
{
    out->append(static_cast<char>(value & 0xFF));
    out->append(static_cast<char>((value >> 8) & 0xFF));
    out->append(static_cast<char>((value >> 16) & 0xFF));
    out->append(static_cast<char>((value >> 24) & 0xFF));
}

struct ZipItem
{
    QByteArray name;
    QByteArray data;
    quint16 dosTime = 0;
    quint16 dosDate = 0;
};

// Minimal stored-only ZIP writer for the fingerprint tests. The launcher reads
// real jars produced by Gradle; this only has to be a valid archive.
inline QByteArray makeZip(const QVector<ZipItem> &items)
{
    QByteArray out;
    QVector<quint32> offsets;
    offsets.reserve(items.size());
    for (const ZipItem &item : items) {
        offsets.append(static_cast<quint32>(out.size()));
        const quint32 crc = crc32(item.data);
        appendLe32(&out, 0x04034b50);
        appendLe16(&out, 20);
        appendLe16(&out, 0);
        appendLe16(&out, 0); // stored
        appendLe16(&out, item.dosTime);
        appendLe16(&out, item.dosDate);
        appendLe32(&out, crc);
        appendLe32(&out, static_cast<quint32>(item.data.size()));
        appendLe32(&out, static_cast<quint32>(item.data.size()));
        appendLe16(&out, static_cast<quint16>(item.name.size()));
        appendLe16(&out, 0);
        out += item.name;
        out += item.data;
    }

    const quint32 directoryOffset = static_cast<quint32>(out.size());
    for (int i = 0; i < items.size(); ++i) {
        const ZipItem &item = items.at(i);
        const quint32 crc = crc32(item.data);
        appendLe32(&out, 0x02014b50);
        appendLe16(&out, 20);
        appendLe16(&out, 20);
        appendLe16(&out, 0);
        appendLe16(&out, 0); // stored
        appendLe16(&out, item.dosTime);
        appendLe16(&out, item.dosDate);
        appendLe32(&out, crc);
        appendLe32(&out, static_cast<quint32>(item.data.size()));
        appendLe32(&out, static_cast<quint32>(item.data.size()));
        appendLe16(&out, static_cast<quint16>(item.name.size()));
        appendLe16(&out, 0);
        appendLe16(&out, 0);
        appendLe16(&out, 0);
        appendLe16(&out, 0);
        appendLe32(&out, 0);
        appendLe32(&out, offsets.at(i));
        out += item.name;
    }
    const quint32 directorySize = static_cast<quint32>(out.size()) - directoryOffset;
    appendLe32(&out, 0x06054b50);
    appendLe16(&out, 0);
    appendLe16(&out, 0);
    appendLe16(&out, static_cast<quint16>(items.size()));
    appendLe16(&out, static_cast<quint16>(items.size()));
    appendLe32(&out, directorySize);
    appendLe32(&out, directoryOffset);
    appendLe16(&out, 0);
    return out;
}

inline bool writeFile(const QString &path, const QByteArray &data)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    return file.write(data) == data.size();
}

inline QByteArray mojangFixture()
{
    return R"JSON({
      "id": "1.21.11",
      "mainClass": "net.minecraft.client.main.Main",
      "javaVersion": {"majorVersion": 21, "component": "java-runtime-delta"},
      "assetIndex": {"id": "29", "sha1": "0123456789abcdef0123456789abcdef01234567",
                     "url": "https://piston-meta.example/29.json"},
      "downloads": {"client": {"sha1": "0123456789abcdef0123456789abcdef01234567",
                               "url": "https://piston-data.example/client.jar", "size": 10}},
      "libraries": [
        {"name": "com.example:plain:1.0",
         "downloads": {"artifact": {"path": "com/example/plain/1.0/plain-1.0.jar",
                                    "sha1": "0123456789abcdef0123456789abcdef01234567",
                                    "url": "https://libraries.example/plain.jar", "size": 5}}},
        {"name": "com.example:maconly:1.0",
         "rules": [{"action": "allow", "os": {"name": "osx"}}],
         "downloads": {"artifact": {"path": "com/example/maconly/1.0/maconly-1.0.jar",
                                    "sha1": "0123456789abcdef0123456789abcdef01234567",
                                    "url": "https://libraries.example/mac.jar"}}},
        {"name": "org.lwjgl:lwjgl:3.3.3:natives-windows",
         "rules": [{"action": "allow", "os": {"name": "windows"}}],
         "downloads": {"artifact": {"path": "org/lwjgl/lwjgl/3.3.3/lwjgl-3.3.3-natives-windows.jar",
                                    "sha1": "0123456789abcdef0123456789abcdef01234567",
                                    "url": "https://libraries.example/natives-windows.jar"}}},
        {"name": "org.lwjgl:lwjgl:3.3.3:natives-windows-arm64",
         "rules": [{"action": "allow", "os": {"name": "windows"}}],
         "downloads": {"artifact": {"path": "org/lwjgl/lwjgl/3.3.3/lwjgl-3.3.3-natives-windows-arm64.jar",
                                    "sha1": "0123456789abcdef0123456789abcdef01234567",
                                    "url": "https://libraries.example/natives-windows-arm64.jar"}}}
      ]
    })JSON";
}

inline QByteArray fabricFixture()
{
    return R"JSON({
      "id": "fabric-loader-0.19.2-1.21.11",
      "mainClass": "net.fabricmc.loader.impl.launch.knot.KnotClient",
      "arguments": {"jvm": ["-DFabricMcEmu= net.minecraft.client.main.Main ",
                            "-javaagent:/tmp/evil.jar",
                            "-XX:+UnlockDiagnosticVMOptions"]},
      "libraries": [
        {"name": "net.fabricmc:intermediary:1.21.11", "url": "https://maven.fabricmc.net/"},
        {"name": "net.fabricmc:fabric-loader:0.19.2", "url": "https://maven.fabricmc.net/",
         "sha1": "89abcdef0123456789abcdef0123456789abcdef"}
      ]
    })JSON";
}

inline QJsonObject libraryByPath(const QJsonArray &libraries, const QString &path)
{
    for (const QJsonValue &value : libraries) {
        const QJsonObject object = value.toObject();
        if (object.value(QStringLiteral("path")).toString() == path)
            return object;
    }
    return QJsonObject();
}

} // namespace InstanceProvisioningFixtures
