// SPDX-License-Identifier: GPL-3.0-only
#include "JoinTicketHandoff.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>
#include <QtGlobal>

namespace JoinTicketHandoff {

namespace {
// 43 bytes today; the bounds leave room for a format change without letting a
// malformed value through.
constexpr int kMinTicketLength = 20;
constexpr int kMaxTicketLength = 128;
} // namespace

bool isValidTicket(const QString &ticket)
{
    if (ticket.size() < kMinTicketLength || ticket.size() > kMaxTicketLength)
        return false;
    for (const QChar ch : ticket) {
        const ushort c = ch.unicode();
        const bool allowed = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')
            || (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!allowed)
            return false;
    }
    return true;
}

QString serialize(const QString &ticket, const QString &username, qint64 expiresAtMillis)
{
    return QStringLiteral("MCSERVER-JOIN-TICKET 1\n"
                          "ticket=%1\n"
                          "username=%2\n"
                          "expires=%3\n")
        .arg(ticket, username)
        .arg(expiresAtMillis);
}

QString handoffPath()
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (base.isEmpty())
        base = QDir::tempPath();
    return base + QStringLiteral("/launch/join-ticket.txt");
}

bool write(const QString &path, const QString &ticket, const QString &username,
           qint64 expiresAtMillis, QString *error)
{
    if (!isValidTicket(ticket)) {
        if (error)
            *error = QStringLiteral("invalid join ticket");
        return false;
    }
    if (username.isEmpty()) {
        if (error)
            *error = QStringLiteral("missing username for the join ticket");
        return false;
    }
    const QFileInfo info(path);
    if (!QDir().mkpath(info.absolutePath())) {
        if (error)
            *error = QStringLiteral("cannot create %1").arg(info.absolutePath());
        return false;
    }

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = QStringLiteral("cannot write %1").arg(path);
        return false;
    }
    const QByteArray body =
        serialize(ticket, username, expiresAtMillis).toUtf8();
    if (file.write(body) != body.size()) {
        if (error)
            *error = QStringLiteral("cannot write %1").arg(path);
        return false;
    }
    // Owner-only while the file is still the private temporary file, so the
    // rename cannot expose a ticket with wider permissions, even briefly. On
    // Windows the file inherits the per-user AppData ACL anyway.
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    if (!file.commit()) {
        if (error)
            *error = QStringLiteral("cannot write %1").arg(path);
        return false;
    }
    return true;
}

void remove(const QString &path)
{
    QFile::remove(path);
}

} // namespace JoinTicketHandoff
