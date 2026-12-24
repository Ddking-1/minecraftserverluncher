// SPDX-License-Identifier: GPL-3.0-only
// Tests for the instance content sync (mods/config update from the backend).
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest>

#include "core/FileIntegrity.h"
#include "minecraft/InstanceContentSync.h"

namespace {

class LocalHttpServer : public QObject
{
public:
    struct Route
    {
        QByteArray body;
    };

    bool start()
    {
        connect(&m_server, &QTcpServer::newConnection, this, [this]() {
            while (QTcpSocket *socket = m_server.nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {
                    const QByteArray req = socket->readAll();
                    if (!req.contains("\r\n\r\n"))
                        return;
                    const QList<QByteArray> parts = req.split(' ');
                    const QByteArray path = parts.size() >= 2 ? parts.at(1) : QByteArrayLiteral("/");
                    ++requestCount;
                    if (!routes.contains(path)) {
                        socket->write("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                        socket->disconnectFromHost();
                        return;
                    }
                    const QByteArray body = routes.value(path).body;
                    QByteArray resp = "HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Length: "
                                      + QByteArray::number(body.size())
                                      + "\r\nConnection: close\r\n\r\n";
                    resp.append(body);
                    socket->write(resp);
                    socket->disconnectFromHost();
                });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
        return m_server.listen(QHostAddress::LocalHost, 0);
    }

    QString origin() const
    {
        return QStringLiteral("http://127.0.0.1:%1").arg(m_server.serverPort());
    }

    QMap<QByteArray, Route> routes;
    int requestCount = 0;

private:
    QTcpServer m_server;
};

QString sha(const QByteArray &data)
{
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}

void writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(f.write(data), data.size());
}

QByteArray readFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QByteArray();
    return f.readAll();
}

QByteArray manifestFor(const QString &origin,
                       const QList<QPair<QString, QByteArray>> &files)
{
    QJsonArray arr;
    for (const auto &pair : files) {
        QJsonObject entry;
        entry.insert(QStringLiteral("path"), pair.first);
        entry.insert(QStringLiteral("sha256"), sha(pair.second));
        entry.insert(QStringLiteral("size"), pair.second.size());
        entry.insert(QStringLiteral("url"),
                     origin + QStringLiteral("/files/demo/") + pair.first);
        arr.append(entry);
    }
    QJsonObject root;
    root.insert(QStringLiteral("server_id"), QStringLiteral("demo"));
    root.insert(QStringLiteral("revision"), QStringLiteral("r1"));
    root.insert(QStringLiteral("files"), arr);
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

} // namespace

class TestInstanceContentSync : public QObject
{
    Q_OBJECT
private slots:
    void parseManifestRejectsUnsafeEntries();
    void writesDefaultOptionsOnlyWhenMissing();
    void syncsDownloadsUpdatesAndDeletes();
};

void TestInstanceContentSync::writesDefaultOptionsOnlyWhenMissing()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString gameRoot = dir.filePath(QStringLiteral("fresh"));

    // Fresh instance: options.txt is created with FOV 95 (0.625) and GUI scale 3.
    QVERIFY(InstanceContentSync::writeDefaultOptionsIfMissing(gameRoot));
    const QByteArray created = readFile(gameRoot + QStringLiteral("/options.txt"));
    QVERIFY(created.contains("fov:0.625\n"));
    QVERIFY(created.contains("guiScale:3\n"));

    // The player's file is never overwritten, even by a second run.
    const QByteArray custom = QByteArrayLiteral("fov:0.5\nguiScale:2\n");
    writeFile(gameRoot + QStringLiteral("/options.txt"), custom);
    QVERIFY(InstanceContentSync::writeDefaultOptionsIfMissing(gameRoot));
    QCOMPARE(readFile(gameRoot + QStringLiteral("/options.txt")), custom);
}

void TestInstanceContentSync::parseManifestRejectsUnsafeEntries()
{
    const QString origin = QStringLiteral("https://launcher.example.com");
    const QString goodSha = sha("mod");
    const auto entry = [&](const QString &path, const QString &url, const QString &hash) {
        QJsonObject o;
        o.insert(QStringLiteral("path"), path);
        o.insert(QStringLiteral("url"), url);
        o.insert(QStringLiteral("sha256"), hash);
        QJsonObject root;
        root.insert(QStringLiteral("files"), QJsonArray{o});
        return QJsonDocument(root).toJson(QJsonDocument::Compact);
    };
    QString error;
    QVERIFY(InstanceContentSync::parseManifest(
                entry(QStringLiteral("../evil.txt"), origin + "/files/demo/x", goodSha),
                origin, &error)
                .isEmpty());
    QVERIFY(!error.isEmpty());
    error.clear();
    QVERIFY(InstanceContentSync::parseManifest(
                entry(QStringLiteral("mods/a.jar"), QStringLiteral("http://evil.invalid/a.jar"), goodSha),
                origin, &error)
                .isEmpty());
    error.clear();
    QVERIFY(InstanceContentSync::parseManifest(
                entry(QStringLiteral("mods/a.jar"), origin + "/files/demo/a.jar", QStringLiteral("deadbeef")),
                origin, &error)
                .isEmpty());
    error.clear();
    const QJsonObject ok = InstanceContentSync::parseManifest(
        entry(QStringLiteral("mods/a.jar"), QStringLiteral("/files/demo/mods/a.jar"), goodSha),
        origin, &error);
    QVERIFY(error.isEmpty());
    QCOMPARE(ok.size(), 1);
    QCOMPARE(ok.value(QStringLiteral("mods/a.jar")).toObject().value(QStringLiteral("url")).toString(),
             origin + QStringLiteral("/files/demo/mods/a.jar"));
}

void TestInstanceContentSync::syncsDownloadsUpdatesAndDeletes()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString instanceRoot = dir.filePath(QStringLiteral("demo"));
    QVERIFY(QDir().mkpath(instanceRoot + QStringLiteral("/.minecraft")));

    const QByteArray modV1 = "mod-bytes-v1";
    const QByteArray cfgV1 = "config-v1";
    const QByteArray modV2 = "mod-bytes-v2";
    const QByteArray cfgV2 = "config-v2";
    const QByteArray newCfg = "brand-new";

    LocalHttpServer server;
    QVERIFY(server.start());
    const QString origin = server.origin();
    server.routes.insert("/api/v1/launcher/servers/demo/instance",
                         {manifestFor(origin, {{QStringLiteral("mods/a.jar"), modV1},
                                               {QStringLiteral("config/old.txt"), cfgV1}})});
    server.routes.insert("/files/demo/mods/a.jar", {modV1});
    server.routes.insert("/files/demo/config/old.txt", {cfgV1});

    QNetworkAccessManager nam;
    InstanceContentSync sync(&nam);
    QSignalSpy finishedSpy(&sync, &InstanceContentSync::finished);
    QSignalSpy failedSpy(&sync, &InstanceContentSync::failed);

    InstanceContentSync::Request req;
    req.serverId = QStringLiteral("demo");
    req.backendUrl = origin;
    req.instanceRoot = instanceRoot;
    sync.start(req);
    QTRY_VERIFY_WITH_TIMEOUT(finishedSpy.count() == 1 || failedSpy.count() == 1, 5000);
    QVERIFY2(failedSpy.isEmpty(),
             failedSpy.isEmpty() ? "" : qPrintable(failedSpy.first().at(1).toString()));
    QCOMPARE(readFile(instanceRoot + QStringLiteral("/.minecraft/mods/a.jar")), modV1);
    QCOMPARE(readFile(instanceRoot + QStringLiteral("/.minecraft/config/old.txt")), cfgV1);
    // The first sync also seeds the default options (FOV 95, GUI scale 3).
    const QByteArray seededOptions = readFile(instanceRoot + QStringLiteral("/.minecraft/options.txt"));
    QVERIFY(seededOptions.contains("fov:0.625\n"));
    QVERIFY(seededOptions.contains("guiScale:3\n"));

    // A local file the manifest never listed survives every later sync.
    writeFile(instanceRoot + QStringLiteral("/.minecraft/options.txt"), QByteArrayLiteral("local"));

    // Second sync: mod changed, config replaced. Nothing new is downloaded for
    // the unchanged manifest part (here the mod is changed too).
    const int requestsBefore = server.requestCount;
    server.routes.insert("/api/v1/launcher/servers/demo/instance",
                         {manifestFor(origin, {{QStringLiteral("mods/a.jar"), modV2},
                                               {QStringLiteral("config/new.txt"), newCfg}})});
    server.routes.insert("/files/demo/mods/a.jar", {modV2});
    server.routes.insert("/files/demo/config/new.txt", {newCfg});
    sync.start(req);
    QTRY_VERIFY_WITH_TIMEOUT(finishedSpy.count() == 2 || failedSpy.count() == 2, 5000);
    QCOMPARE(failedSpy.count(), 0);
    QCOMPARE(finishedSpy.count(), 2);
    QCOMPARE(readFile(instanceRoot + QStringLiteral("/.minecraft/mods/a.jar")), modV2);
    QCOMPARE(readFile(instanceRoot + QStringLiteral("/.minecraft/config/new.txt")), newCfg);
    QVERIFY(!QFileInfo::exists(instanceRoot + QStringLiteral("/.minecraft/config/old.txt")));
    QCOMPARE(readFile(instanceRoot + QStringLiteral("/.minecraft/options.txt")),
             QByteArrayLiteral("local"));
    // Two requests: the manifest and the two changed files (mod + new config).
    QVERIFY(server.requestCount - requestsBefore <= 3);

    // Third sync with the same manifest: only the manifest request, no files.
    const int beforeThird = server.requestCount;
    sync.start(req);
    QTRY_VERIFY_WITH_TIMEOUT(finishedSpy.count() == 3 || failedSpy.count() == 3, 5000);
    QCOMPARE(failedSpy.count(), 0);
    QCOMPARE(server.requestCount - beforeThird, 1);
}

QTEST_MAIN(TestInstanceContentSync)
#include "test_instance_content_sync.moc"
