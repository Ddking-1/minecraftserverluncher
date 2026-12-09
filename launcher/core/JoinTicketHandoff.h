// SPDX-License-Identifier: GPL-3.0-only
// Project-owned launcher core. Writes the single-use join ticket that the
// client mod reads during login. The format is shared with the mod
// (client-mod/src/main/java/net/minecraftserverlauncher/client/TicketHandoff.java)
// and with the tool that documents it (docs/TOKEN_TRANSPORT.md).
#pragma once

#include <QString>

namespace JoinTicketHandoff {

// The ticket has the same alphabet the backend uses for its tokens
// (base64url without padding).
bool isValidTicket(const QString &ticket);

// Serializes the handoff document. Exposed so the format can be tested
// without touching the filesystem.
QString serialize(const QString &ticket, const QString &username, qint64 expiresAtMillis);

// Absolute path of the handoff file for this user. The launcher writes it; the
// game process receives it through MCSERVER_JOIN_TICKET_FILE and the mod
// deletes it after reading.
QString handoffPath();

// Writes the document atomically, owner-only where the platform supports it,
// and returns false with a human-readable *error on failure.
bool write(const QString &path, const QString &ticket, const QString &username,
           qint64 expiresAtMillis, QString *error);

// Removes a handoff file, ignoring a missing file.
void remove(const QString &path);

} // namespace JoinTicketHandoff
