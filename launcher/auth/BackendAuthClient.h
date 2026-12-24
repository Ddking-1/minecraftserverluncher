// SPDX-License-Identifier: GPL-3.0-only
// Project-owned launcher core. HTTP client for the backend auth API.
// Replaces Prism's Mojang/MSA auth flow entirely.
#pragma once

#include <QObject>
#include <QString>
#include <functional>

#include "core/InstanceTypes.h"

class QNetworkAccessManager;
class QNetworkReply;

// Result of an auth request against the backend.
struct AuthResult {
    bool success = false;
    QString error; // human-readable error message on failure
    QString accessToken;
    QString refreshToken;
    int expiresIn = 0; // seconds until the access token expires
    // Canonical account name as stored by the backend (login/register). Empty
    // when the response does not carry it; callers then fall back to what the
    // player typed.
    QString username;
};

// Result of asking the backend for a single-use join ticket. The ticket is a
// bearer credential for exactly one join, so it is never logged and never
// stored anywhere but the handoff file.
struct JoinTicketResult {
    bool success = false;
    QString error;
    QString ticket;
    QString username;
    int expiresIn = 0; // seconds until the ticket stops working
};

// Presence of the account on a game server. The launcher asks before it
// launches so it can ask the player whether to close the other session instead
// of failing the launch after the fact.
struct PresenceStatus {
    bool ok = false;      // the backend answered
    bool inGame = false;  // a live connection currently holds the account
    QString serverName;   // where that connection is, when known
    int switchesRemaining = 0;
    QString error;
};

// Async client for the backend auth endpoints (server/api/handlers.go):
//   POST /api/v1/auth/register
//   POST /api/v1/auth/login
//   POST /api/v1/auth/refresh
//   POST /api/v1/auth/logout
//   POST /api/v1/auth/logout-all
class BackendAuthClient : public QObject
{
    Q_OBJECT
public:
    using Callback = std::function<void(const AuthResult &)>;

    explicit BackendAuthClient(QObject *parent = nullptr);

    // Base URL of the backend, e.g. "https://api.example.com".
    [[nodiscard]]
    QString backendUrl() const;
    void setBackendUrl(const QString &url);

    // Latest access token from a successful login/refresh. Used by API clients
    // (e.g. SkinClient) that authenticate their own requests.
    [[nodiscard]]
    QString accessToken() const;
    void setAccessToken(const QString &token);

    // Shared network manager, so API clients (SkinClient) reuse the same
    // connection pool / proxy settings as the auth requests.
    [[nodiscard]]
    QNetworkAccessManager *networkAccessManager() const;

    void registerAccount(const QString &username, const QString &password,
                         const QString &deviceId, const QString &deviceName, Callback cb);
    // Launcher registration: the backend stores the display name and e-mail.
    // The old overload stays for the web/tests and sends neither field.
    void registerWithProfile(const QString &username, const QString &password,
                             const QString &displayName, const QString &email,
                             const QString &deviceId, const QString &deviceName, Callback cb);
    void login(const QString &username, const QString &password,
               const QString &deviceId, const QString &deviceName, Callback cb);
    void refresh(const QString &refreshToken, Callback cb);
    void logout(const QString &refreshToken, Callback cb);
    // Logout with the caller's access token as the Bearer header as well, so
    // the backend revokes that access token together with the refresh token
    // (and its idempotent-retry grace entry).
    void logout(const QString &refreshToken, const QString &accessToken, Callback cb);
    void logoutAll(const QString &accessToken, Callback cb);

    // Asks the backend for a single-use join ticket for the authenticated
    // account. The ticket is bound to the account and its username, expires in
    // two minutes and can be spent once. See DECISION-010.
    using JoinTicketCallback = std::function<void(const JoinTicketResult &)>;
    // takeover tells the backend that the player explicitly agreed to displace
    // an existing game connection. It is never set on the player's behalf.
    void requestJoinTicket(const QString &accessToken, bool takeover, JoinTicketCallback cb);
    // Removed startServer as it's no longer used in the player launcher client.

    // Reads whether the account is already in game, for the pre-launch
    // question. A failure is reported as ok=false, never as inGame=true.
    using PresenceCallback = std::function<void(const PresenceStatus &)>;
    void requestPresenceStatus(const QString &accessToken, PresenceCallback cb);

private:
    void post(const QString &path, const QByteArray &jsonBody, const QString &bearerToken,
              Callback cb);
    void handleReply(QNetworkReply *reply, Callback cb);

    QString m_backendUrl;
    QString m_accessToken;
    QNetworkAccessManager *m_network;
};
