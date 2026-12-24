// SPDX-License-Identifier: GPL-3.0-only
// Project-owned launcher core. Orchestrates session lifecycle: login, token
// refresh on expiry, and logout, backed by TokenStorage.
#pragma once

#include <QObject>
#include <QString>
#include <memory>
#include <functional>
#include <vector>

#include "core/InstanceTypes.h"

class BackendAuthClient;
class TokenStorage;

// Manages the lifecycle of a backend-authenticated session. On login it stores
// the token pair; on later launches it restores and refreshes the access token
// when it has expired. Replaces Prism's AccountList/AuthFlow.
class SessionManager : public QObject
{
    Q_OBJECT
public:
    using Callback = std::function<void(bool ok, const QString &error)>;

    SessionManager(BackendAuthClient *client, TokenStorage *storage, QObject *parent = nullptr);

    // Login with username/password. On success the session is stored and
    // currentSession() is updated.
    void login(const QString &username, const QString &password,
               const QString &deviceId, const QString &deviceName, Callback cb);

    // Create a new account. The backend issues a session on success, so a
    // freshly registered player is already logged in.
    void registerWithProfile(const QString &username, const QString &password,
                             const QString &displayName, const QString &email,
                             const QString &deviceId, const QString &deviceName, Callback cb);
    void registerAccount(const QString &username, const QString &password,
                         const QString &deviceId, const QString &deviceName, Callback cb);

    // Restore a stored session for username, refreshing the access token if
    // it has expired. On success currentSession() is updated.
    void restore(const QString &username, Callback cb);

    // Log out the current session (revokes the refresh token server-side and
    // clears local storage). A refresh that was already in flight when logout
    // was called is discarded and never resurrects the session.
    void logout(Callback cb);

    // Hands the caller a usable access token. When the current token is about
    // to expire (or already has) the session is refreshed first; concurrent
    // callers share one in-flight refresh request. cb receives the token, or
    // an empty string and an error when no valid session can be provided.
    using TokenCallback = std::function<void(const QString &accessToken, const QString &error)>;
    void withValidAccessToken(TokenCallback cb);

    // The current valid session, or nullptr if none.
    [[nodiscard]]
    AuthSessionPtr currentSession() const;

    // True if the access token is missing or expired.
    [[nodiscard]]
    static bool isExpired(const AuthSession &session);

    // True if the access token is missing, expired or expires within skewMs.
    // A session without a known expiry is treated as valid.
    [[nodiscard]]
    static bool isExpiringSoon(const AuthSession &session, qint64 skewMs);

private:
    void applyTokens(const QString &username, const QString &uuid,
                     const QString &accessToken, const QString &refreshToken, int expiresIn);

    BackendAuthClient *m_client;
    TokenStorage *m_storage;
    AuthSessionPtr m_session;
    // Bumped whenever the session is replaced or ended; an in-flight refresh
    // remembers the epoch it started in and drops its result if it changed.
    int m_sessionEpoch = 0;
    bool m_refreshInFlight = false;
    std::vector<TokenCallback> m_refreshWaiters;
};
