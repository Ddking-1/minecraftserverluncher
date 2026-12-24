// SPDX-License-Identifier: GPL-3.0-only
// Tests for the Minecraft Server List Ping client behind the right-rail
// server status: address parsing, packet encoding/decoding and a real local
// server that answers once and is then shut down (offline).
#include <QHostAddress>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest>

#include "core/ServerStatus.h"

namespace {

void appendVarInt(QByteArray &out, qint32 value)
{
    quint32 v = static_cast<quint32>(value);
    while (true) {
        if ((v & ~0x7Fu) == 0) {
            out.append(static_cast<char>(v));
            return;
        }
        out.append(static_cast<char>((v & 0x7Fu) | 0x80u));
        v >>= 7;
    }
}

// One SLP status response frame: length, packet id 0, JSON string.
QByteArray statusFrame(const QByteArray &json)
{
    QByteArray body;
    appendVarInt(body, 0x00);
    appendVarInt(body, static_cast<qint32>(json.size()));
    body.append(json);
    QByteArray frame;
    appendVarInt(frame, static_cast<qint32>(body.size()));
    frame.append(body);
    return frame;
}

class FakeSlpServer : public QObject
{
public:
    explicit FakeSlpServer(QByteArray json)
        : m_json(std::move(json))
    {
        connect(&m_server, &QTcpServer::newConnection, this, [this]() {
            while (QTcpSocket *socket = m_server.nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {
                    m_received.append(socket->readAll());
                    if (socket->property("answered").toBool())
                        return;
                    socket->setProperty("answered", true);
                    socket->write(statusFrame(m_json));
                    socket->flush();
                });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
    }

    bool start() { return m_server.listen(QHostAddress::LocalHost, 0); }
    quint16 port() const { return m_server.serverPort(); }
    QString address() const { return QStringLiteral("127.0.0.1:%1").arg(port()); }
    void stop() { m_server.close(); }

    QByteArray m_received;

private:
    QTcpServer m_server;
    QByteArray m_json;
};

} // namespace

class TestServerStatus : public QObject
{
    Q_OBJECT
private slots:
    void parseAddressHandlesHostPortAndIpv6();
    void statusRequestPacketMatchesProtocol();
    void parseStatusResponseDecodesJson();
    void parseStatusResponseRejectsGarbage();
    void pollsLocalServerOnlineThenOffline();
    void malformedAddressReportsUnknown();
};

void TestServerStatus::parseAddressHandlesHostPortAndIpv6()
{
    QString host;
    quint16 port = 0;

    QVERIFY(ServerStatus::parseAddress(QStringLiteral("szetfagyunksmp.hopto.org:10203"), &host,
                                       &port));
    QCOMPARE(host, QStringLiteral("szetfagyunksmp.hopto.org"));
    QCOMPARE(port, quint16(10203));

    QVERIFY(ServerStatus::parseAddress(QStringLiteral("mc.example.com"), &host, &port));
    QCOMPARE(host, QStringLiteral("mc.example.com"));
    QCOMPARE(port, quint16(25565));

    QVERIFY(ServerStatus::parseAddress(QStringLiteral("  [::1]:5009  "), &host, &port));
    QCOMPARE(host, QStringLiteral("::1"));
    QCOMPARE(port, quint16(5009));

    QVERIFY(!ServerStatus::parseAddress(QString(), &host, &port));
    QVERIFY(!ServerStatus::parseAddress(QStringLiteral("host:0"), &host, &port));
    QVERIFY(!ServerStatus::parseAddress(QStringLiteral("host:70000"), &host, &port));
    QVERIFY(!ServerStatus::parseAddress(QStringLiteral("host:abc"), &host, &port));
    QVERIFY(!ServerStatus::parseAddress(QStringLiteral("[::1"), &host, &port));
    QVERIFY(!ServerStatus::parseAddress(QStringLiteral("bad host:25565"), &host, &port));
}

void TestServerStatus::statusRequestPacketMatchesProtocol()
{
    // Handshake: id 0, protocol -1 (0xFFFFFFFF -> FF FF FF FF 0F), host
    // "localhost" (length 9), port 25565 (0x63DD), next state 1. Then the
    // status request: length 1, id 0.
    QByteArray expected;
    expected.append(char(0x13)); // handshake length: 19
    expected.append(char(0x00));
    expected.append("\xFF\xFF\xFF\xFF\x0F", 5);
    expected.append(char(0x09));
    expected.append("localhost");
    expected.append(char(0x63));
    expected.append(char(0xDD));
    expected.append(char(0x01));
    expected.append(char(0x01));
    expected.append(char(0x00));

    QCOMPARE(ServerStatus::statusRequestPacket(QStringLiteral("localhost"), 25565), expected);
}

void TestServerStatus::parseStatusResponseDecodesJson()
{
    const QByteArray json =
        R"({"version":{"name":"1.20.1","protocol":763},"players":{"max":20,"online":3},)"
        R"("description":{"text":"A Minecraft Server","extra":[{"text":"!"}]}})";
    ServerStatus::Result result;
    QString error;
    QVERIFY2(ServerStatus::parseStatusResponse(statusFrame(json), &result, &error),
             qPrintable(error));
    QVERIFY(result.online);
    QCOMPARE(result.players, 3);
    QCOMPARE(result.maxPlayers, 20);
    QCOMPARE(result.versionName, QStringLiteral("1.20.1"));
    QCOMPARE(result.description, QStringLiteral("A Minecraft Server!"));

    // A plain string description and a missing players object are valid too.
    const QByteArray legacy =
        R"({"version":{"name":"1.19.4"},"description":"Legacy MOTD"})";
    QVERIFY(ServerStatus::parseStatusResponse(statusFrame(legacy), &result));
    QVERIFY(result.online);
    QCOMPARE(result.players, 0);
    QCOMPARE(result.maxPlayers, 0);
    QCOMPARE(result.versionName, QStringLiteral("1.19.4"));
    QCOMPARE(result.description, QStringLiteral("Legacy MOTD"));
}

void TestServerStatus::parseStatusResponseRejectsGarbage()
{
    ServerStatus::Result result;
    QString error;
    QVERIFY(!ServerStatus::parseStatusResponse(QByteArray(), &result, &error));
    QVERIFY(!error.isEmpty());

    // Not JSON.
    QVERIFY(!ServerStatus::parseStatusResponse(statusFrame("not json"), &result));
    // Truncated frame.
    const QByteArray full = statusFrame(R"({"players":{"online":1,"max":2}})");
    QVERIFY(!ServerStatus::parseStatusResponse(full.left(full.size() - 3), &result));

    // Wrong packet id.
    QByteArray body;
    appendVarInt(body, 0x05);
    const QByteArray json = R"({"players":{"online":1}})";
    appendVarInt(body, static_cast<qint32>(json.size()));
    body.append(json);
    QByteArray wrongId;
    appendVarInt(wrongId, static_cast<qint32>(body.size()));
    wrongId.append(body);
    QVERIFY(!ServerStatus::parseStatusResponse(wrongId, &result));
}

void TestServerStatus::pollsLocalServerOnlineThenOffline()
{
    FakeSlpServer server(
        R"({"version":{"name":"1.20.1","protocol":763},"players":{"max":20,"online":5},)"
        R"("description":{"text":"A Minecraft Server"}})");
    QVERIFY(server.start());

    ServerStatus status;
    ServerStatus::Result latest;
    int changes = 0;
    connect(&status, &ServerStatus::statusChanged, this,
            [&latest, &changes](const ServerStatus::Result &result) {
                latest = result;
                ++changes;
            });

    status.setAddress(server.address(), 60000);
    QCOMPARE(status.address(), server.address());
    QTRY_VERIFY_WITH_TIMEOUT(latest.online, 5000);
    QCOMPARE(latest.players, 5);
    QCOMPARE(latest.maxPlayers, 20);
    QCOMPARE(latest.versionName, QStringLiteral("1.20.1"));
    QVERIFY(status.isOnline());
    QVERIFY(changes >= 1);
    // The server received the handshake + status request.
    QVERIFY(server.m_received.size() > 10);
    QCOMPARE(server.m_received.at(0), char(0x13));

    // Shutting the server down: the next poll reports offline.
    server.stop();
    status.refreshNow();
    QTRY_VERIFY_WITH_TIMEOUT(!latest.online, 5000);
    QVERIFY(!status.isOnline());
    QCOMPARE(status.lastResult().players, 0);

    // Clearing the address stops polling and reports the unknown state.
    status.setAddress(QString());
    QVERIFY(status.address().isEmpty());
    QVERIFY(!status.isOnline());
}

void TestServerStatus::malformedAddressReportsUnknown()
{
    ServerStatus status;
    int changes = 0;
    connect(&status, &ServerStatus::statusChanged, this,
            [&changes](const ServerStatus::Result &) { ++changes; });
    status.setAddress(QStringLiteral("this is not an address"), 60000);
    QVERIFY(status.address().isEmpty());
    QVERIFY(!status.isOnline());
    QCOMPARE(changes, 1);
}

QTEST_MAIN(TestServerStatus)
#include "test_server_status.moc"
