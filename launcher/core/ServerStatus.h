// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>

class QTcpSocket;
class QTimer;

// Minecraft Server List Ping (SLP) client for the launcher's right rail: asks
// the configured server's Java port whether it is online and how many players
// are connected. One query is in flight at a time; a refused connection, DNS
// failure or timeout reports offline instead of hanging the UI.
class ServerStatus : public QObject
{
    Q_OBJECT
public:
    struct Result
    {
        bool online = false;
        int players = 0;
        int maxPlayers = 0;
        QString versionName;
        QString description;
    };

    explicit ServerStatus(QObject *parent = nullptr);
    ~ServerStatus() override;

    // Begins polling address ("host" or "host:port"). An empty or malformed
    // address stops polling and reports the offline/unknown result. The first
    // query starts immediately and repeats every pollIntervalMs while the
    // address stays the same.
    void setAddress(const QString &address, int pollIntervalMs = 30000);
    void refreshNow();

    // Splits "host", "host:port" or "[ipv6]:port"; the port defaults to 25565.
    static bool parseAddress(const QString &address, QString *host, quint16 *port);

    // Builds the SLP handshake + status request packet for host/port.
    static QByteArray statusRequestPacket(const QString &host, quint16 port);
    // Decodes one complete length-prefixed SLP status response (the whole
    // frame, including its length prefix).
    static bool parseStatusResponse(const QByteArray &packet, Result *result,
                                    QString *error = nullptr);

    [[nodiscard]] Result lastResult() const;
    [[nodiscard]] bool isOnline() const;
    [[nodiscard]] QString address() const;

signals:
    void statusChanged(const ServerStatus::Result &result);

private:
    void query();
    void dropSocket();
    // Publishes a result for the current query generation; a stale callback
    // (cancelled by a newer query or by setAddress) is ignored.
    void finish(quint64 generation, const Result &result);
    void reset(const Result &result);

    QTimer *m_pollTimer = nullptr;
    QTcpSocket *m_socket = nullptr;
    QString m_host;
    quint16 m_port = 0;
    QString m_address;
    QByteArray m_buffer;
    quint64 m_generation = 0;
    Result m_last;
};
