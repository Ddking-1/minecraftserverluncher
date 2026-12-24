// SPDX-License-Identifier: GPL-3.0-only
#include "ServerStatus.h"

#include <QAbstractSocket>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QTcpSocket>
#include <QTimer>

namespace {

// The status query is a single round trip on a healthy server; a slow or
// filtered port should not keep a stale socket around for longer than this.
constexpr int kTimeoutMs = 4000;
constexpr int kMaxResponseBytes = 2 * 1024 * 1024;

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

// Returns false when data[offset..] does not hold a complete VarInt (or holds
// more than the protocol's five bytes).
bool readVarInt(const QByteArray &data, int offset, qint32 *value, int *size)
{
    quint32 result = 0;
    int shift = 0;
    for (int i = 0; i < 5; ++i) {
        if (offset + i >= data.size())
            return false;
        const quint8 byte = static_cast<quint8>(data.at(offset + i));
        result |= static_cast<quint32>(byte & 0x7Fu) << shift;
        if ((byte & 0x80u) == 0) {
            if (value != nullptr)
                *value = static_cast<qint32>(result);
            if (size != nullptr)
                *size = i + 1;
            return true;
        }
        shift += 7;
    }
    return false;
}

// The description is either a plain string or a chat component: {"text": ...}
// with optional nested "extra" entries. Only the visible text is needed.
QString descriptionText(const QJsonValue &value)
{
    if (value.isString())
        return value.toString();
    if (value.isObject()) {
        const QJsonObject object = value.toObject();
        QString text = object.value(QStringLiteral("text")).toString();
        const QJsonArray extra = object.value(QStringLiteral("extra")).toArray();
        for (const QJsonValue &child : extra)
            text += descriptionText(child);
        return text;
    }
    if (value.isArray()) {
        QString text;
        const QJsonArray list = value.toArray();
        for (const QJsonValue &child : list)
            text += descriptionText(child);
        return text;
    }
    return QString();
}

} // namespace

ServerStatus::ServerStatus(QObject *parent)
    : QObject(parent)
    , m_pollTimer(new QTimer(this))
{
    m_pollTimer->setInterval(30000);
    connect(m_pollTimer, &QTimer::timeout, this, &ServerStatus::refreshNow);
}

ServerStatus::~ServerStatus() = default;

bool ServerStatus::parseAddress(const QString &address, QString *host, quint16 *port)
{
    QString text = address.trimmed();
    if (text.isEmpty())
        return false;
    QString hostPart;
    QString portPart;
    if (text.startsWith(QLatin1Char('['))) {
        const int close = text.indexOf(QLatin1Char(']'));
        if (close <= 1)
            return false;
        hostPart = text.mid(1, close - 1);
        const QString rest = text.mid(close + 1);
        if (!rest.isEmpty()) {
            if (!rest.startsWith(QLatin1Char(':')))
                return false;
            portPart = rest.mid(1);
        }
    } else {
        const int colon = text.lastIndexOf(QLatin1Char(':'));
        if (colon < 0) {
            hostPart = text;
        } else {
            hostPart = text.left(colon);
            portPart = text.mid(colon + 1);
        }
    }
    hostPart = hostPart.trimmed();
    if (hostPart.isEmpty() || hostPart.contains(QLatin1Char(' '))
        || hostPart.contains(QLatin1Char('/')))
        return false;

    quint16 parsedPort = 25565;
    if (!portPart.isEmpty()) {
        bool ok = false;
        const uint number = portPart.toUInt(&ok);
        if (!ok || number == 0 || number > 65535)
            return false;
        parsedPort = static_cast<quint16>(number);
    }
    if (host != nullptr)
        *host = hostPart;
    if (port != nullptr)
        *port = parsedPort;
    return true;
}

QByteArray ServerStatus::statusRequestPacket(const QString &host, quint16 port)
{
    // Handshake: packet id 0, protocol version -1 ("status ping only"), the
    // server address string, the big-endian port, next state 1 (status).
    QByteArray handshake;
    appendVarInt(handshake, 0x00);
    appendVarInt(handshake, -1);
    const QByteArray hostBytes = host.toUtf8();
    appendVarInt(handshake, static_cast<qint32>(hostBytes.size()));
    handshake.append(hostBytes);
    handshake.append(static_cast<char>((port >> 8) & 0xFF));
    handshake.append(static_cast<char>(port & 0xFF));
    appendVarInt(handshake, 1);

    QByteArray out;
    appendVarInt(out, static_cast<qint32>(handshake.size()));
    out.append(handshake);
    // Status request: length 1, packet id 0.
    out.append(static_cast<char>(0x01));
    out.append(static_cast<char>(0x00));
    return out;
}

bool ServerStatus::parseStatusResponse(const QByteArray &packet, Result *result, QString *error)
{
    auto fail = [error](const QString &reason) {
        if (error != nullptr)
            *error = reason;
        return false;
    };

    qint32 frameLength = 0;
    int lengthSize = 0;
    if (!readVarInt(packet, 0, &frameLength, &lengthSize) || frameLength < 0)
        return fail(QStringLiteral("hiányos vagy érvénytelen csomaghossz"));
    if (frameLength > kMaxResponseBytes)
        return fail(QStringLiteral("túl nagy válasz"));
    if (packet.size() < lengthSize + frameLength)
        return fail(QStringLiteral("hiányos válasz"));

    const int frameStart = lengthSize;
    const int frameEnd = lengthSize + frameLength;
    int offset = frameStart;
    qint32 packetId = 0;
    int idSize = 0;
    if (!readVarInt(packet.left(frameEnd), offset, &packetId, &idSize) || packetId != 0)
        return fail(QStringLiteral("váratlan csomagazonosító"));
    offset += idSize;

    qint32 jsonLength = 0;
    int jsonLengthSize = 0;
    if (!readVarInt(packet.left(frameEnd), offset, &jsonLength, &jsonLengthSize)
        || jsonLength < 0) {
        return fail(QStringLiteral("hiányos JSON hossz"));
    }
    offset += jsonLengthSize;
    if (offset + jsonLength > frameEnd)
        return fail(QStringLiteral("hiányos JSON tartalom"));

    QJsonParseError parseError{};
    const QJsonDocument doc =
        QJsonDocument::fromJson(packet.mid(offset, jsonLength), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject())
        return fail(QStringLiteral("érvénytelen JSON"));

    const QJsonObject root = doc.object();
    Result parsed;
    parsed.online = true;
    const QJsonObject players = root.value(QStringLiteral("players")).toObject();
    parsed.players = qMax(0, players.value(QStringLiteral("online")).toInt(0));
    parsed.maxPlayers = qMax(0, players.value(QStringLiteral("max")).toInt(0));
    parsed.versionName =
        root.value(QStringLiteral("version")).toObject().value(QStringLiteral("name")).toString();
    parsed.description = descriptionText(root.value(QStringLiteral("description")));
    if (result != nullptr)
        *result = parsed;
    return true;
}

void ServerStatus::setAddress(const QString &address, int pollIntervalMs)
{
    const QString trimmed = address.trimmed();
    const int interval = qMax(1000, pollIntervalMs);
    if (trimmed == m_address) {
        if (trimmed.isEmpty())
            return;
        m_pollTimer->setInterval(interval);
        if (!m_pollTimer->isActive()) {
            m_pollTimer->start();
            query();
        }
        return;
    }

    m_address = trimmed;
    m_host.clear();
    m_port = 0;
    m_pollTimer->stop();
    quint16 port = 0;
    if (trimmed.isEmpty() || !parseAddress(trimmed, &m_host, &port)) {
        m_address.clear();
        m_host.clear();
        m_port = 0;
        reset(Result{});
        return;
    }
    m_port = port;
    m_pollTimer->setInterval(interval);
    m_pollTimer->start();
    query();
}

void ServerStatus::refreshNow()
{
    if (m_address.isEmpty() || m_host.isEmpty())
        return;
    query();
}

ServerStatus::Result ServerStatus::lastResult() const
{
    return m_last;
}

bool ServerStatus::isOnline() const
{
    return m_last.online;
}

QString ServerStatus::address() const
{
    return m_address;
}

void ServerStatus::query()
{
    ++m_generation;
    const quint64 generation = m_generation;
    dropSocket();
    m_buffer.clear();
    if (m_host.isEmpty())
        return;

    auto *socket = new QTcpSocket(this);
    m_socket = socket;
    connect(socket, &QTcpSocket::connected, this, [this, socket, generation]() {
        if (generation != m_generation)
            return;
        socket->write(statusRequestPacket(m_host, m_port));
        socket->flush();
    });
    connect(socket, &QTcpSocket::readyRead, this, [this, socket, generation]() {
        if (generation != m_generation)
            return;
        m_buffer.append(socket->readAll());
        qint32 frameLength = 0;
        int lengthSize = 0;
        if (!readVarInt(m_buffer, 0, &frameLength, &lengthSize)) {
            // A length VarInt is at most five bytes; more than that is garbage.
            if (m_buffer.size() > 5)
                finish(generation, Result{});
            return;
        }
        if (frameLength < 0 || frameLength > kMaxResponseBytes) {
            finish(generation, Result{});
            return;
        }
        if (m_buffer.size() < lengthSize + frameLength)
            return;
        Result result;
        if (!parseStatusResponse(m_buffer.left(lengthSize + frameLength), &result))
            finish(generation, Result{});
        else
            finish(generation, result);
    });
    connect(socket, &QTcpSocket::errorOccurred, this,
            [this, generation](QAbstractSocket::SocketError) {
                if (generation != m_generation)
                    return;
                finish(generation, Result{});
            });
    connect(socket, &QTcpSocket::disconnected, this, [this, generation]() {
        if (generation != m_generation)
            return;
        finish(generation, Result{});
    });
    QTimer::singleShot(kTimeoutMs, this, [this, generation]() {
        if (generation != m_generation)
            return;
        finish(generation, Result{});
    });
    socket->connectToHost(m_host, m_port);
}

void ServerStatus::dropSocket()
{
    if (m_socket == nullptr)
        return;
    m_socket->disconnect(this);
    m_socket->abort();
    m_socket->deleteLater();
    m_socket = nullptr;
}

void ServerStatus::finish(quint64 generation, const Result &result)
{
    if (generation != m_generation)
        return;
    reset(result);
}

void ServerStatus::reset(const Result &result)
{
    ++m_generation;
    dropSocket();
    m_buffer.clear();
    m_last = result;
    emit statusChanged(m_last);
}
