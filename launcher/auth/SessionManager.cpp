// SPDX-License-Identifier: GPL-3.0-only
#include "SessionManager.h"

#include <QDateTime>
#include <QDebug>

#include "BackendAuthClient.h"
#include "TokenStorage.h"

namespace {
// Refresh slightly before the access token actually expires (the backend
// issues 24 h tokens; 5 minutes of headroom avoids starting a request with a
// token that dies mid-flight).
constexpr qint64 kRefreshSkewMs = 5 * 60 * 1000;
}

SessionManager::SessionManager(BackendAuthClient *client, TokenStorage *storage, QObject *parent)
    : QObject(parent), m_client(client), m_storage(storage)
{
}

void SessionManager::login(const QString &username, const QString &password,
                           const QString &deviceId, const QString &deviceName, Callback cb)
{
    m_client->login(username, password, deviceId, deviceName,
                    [this, username, cb](const AuthResult &res) {
                        if (!res.success) {
                            if (cb)
                                cb(false, res.error);
                            return;
                        }
                        // The backend's canonical spelling wins over what was
                        // typed: the account name (and the --username passed
                        // to Minecraft) must match the stored account exactly.
                        applyTokens(res.username.isEmpty() ? username : res.username, QString(),
                                    res.accessToken, res.refreshToken, res.expiresIn);
                        if (cb)
                            cb(true, QString());
                    });
}

void SessionManager::registerWithProfile(const QString &username, const QString &password,
                                         const QString &displayName, const QString &email,
                                         const QString &deviceId, const QString &deviceName,
                                         Callback cb)
{
    m_client->registerWithProfile(username, password, displayName, email, deviceId, deviceName,
                                  [this, username, cb](const AuthResult &res) {
                                      if (!res.success) {
                                          if (cb)
                                              cb(false, res.error);
                                          return;
                                      }
                                      applyTokens(res.username.isEmpty() ? username : res.username,
                                                  QString(), res.accessToken, res.refreshToken,
                                                  res.expiresIn);
                                      if (cb)
                                          cb(true, QString());
                                  });
}

void SessionManager::registerAccount(const QString &username, const QString &password,
                                     const QString &deviceId, const QString &deviceName,
                                     Callback cb)
{
    m_client->registerAccount(username, password, deviceId, deviceName,
                              [this, username, cb](const AuthResult &res) {
                                  if (!res.success) {
                                      if (cb)
                                          cb(false, res.error);
                                      return;
                                  }
                                  applyTokens(res.username.isEmpty() ? username : res.username,
                                              QString(), res.accessToken, res.refreshToken,
                                              res.expiresIn);
                                  if (cb)
                                      cb(true, QString());
                              });
}

void SessionManager::restore(const QString &username, Callback cb)
{
    AuthSession stored;
    if (!m_storage->load(username, stored)) {
        if (cb)
            cb(false, QStringLiteral("no stored session"));
        return;
    }

    if (!isExpired(stored)) {
        m_session = std::make_shared<AuthSession>(stored);
        // Restoring a still-valid session must also restore the HTTP client's
        // bearer token, otherwise API clients (SkinClient) stay unauthenticated.
        if (m_client != nullptr)
            m_client->setAccessToken(stored.access_token);
        if (cb)
            cb(true, QString());
        return;
    }

    // Access token expired: refresh using the stored refresh token.
    m_client->refresh(stored.refresh_token, [this, stored, cb](const AuthResult &res) {
        if (!res.success) {
            if (m_client != nullptr)
                m_client->setAccessToken(QString());
            if (cb)
                cb(false, res.error);
            return;
        }
        applyTokens(stored.username, stored.uuid, res.accessToken, res.refreshToken, res.expiresIn);
        if (cb)
            cb(true, QString());
    });
}

void SessionManager::logout(Callback cb)
{
    if (!m_session) {
        if (cb)
            cb(true, QString());
        return;
    }
    const QString username = m_session->username;
    const QString refreshToken = m_session->refresh_token;
    const QString accessToken = m_session->access_token;
    m_session.reset();
    // Ending the session bumps the epoch: a refresh already in flight compares
    // against this value and drops its result instead of signing the player
    // back in. Callers waiting on that refresh are told it is gone.
    ++m_sessionEpoch;
    m_refreshInFlight = false;
    std::vector<TokenCallback> waiters;
    waiters.swap(m_refreshWaiters);
    // Drop the bearer token immediately so no request can use the ended
    // session, even if the server-side logout call fails.
    if (m_client != nullptr)
        m_client->setAccessToken(QString());
    for (const TokenCallback &waiter : waiters) {
        if (waiter)
            waiter(QString(), QStringLiteral("signed out"));
    }

    m_client->logout(refreshToken, accessToken, [this, username, cb](const AuthResult &res) {
        m_storage->remove(username);
        if (cb)
            cb(res.success, res.error);
    });
}

void SessionManager::withValidAccessToken(TokenCallback cb)
{
    if (!cb)
        return;
    const AuthSessionPtr session = m_session;
    if (session == nullptr || session->access_token.isEmpty() || session->refresh_token.isEmpty()) {
        cb(QString(), QStringLiteral("not signed in"));
        return;
    }
    // Five minutes of headroom: a request that takes a while must not start
    // with a token that expires mid-flight.
    if (!isExpiringSoon(*session, kRefreshSkewMs)) {
        cb(session->access_token, QString());
        return;
    }
    if (m_refreshInFlight) {
        m_refreshWaiters.push_back(std::move(cb));
        return;
    }
    m_refreshInFlight = true;
    m_refreshWaiters.push_back(std::move(cb));
    const int epoch = m_sessionEpoch;
    const QString refreshToken = session->refresh_token;
    m_client->refresh(refreshToken, [this, epoch](const AuthResult &res) {
        if (epoch != m_sessionEpoch) {
            // The session was ended or replaced while the refresh was in
            // flight; never bring a signed-out session back to life. The
            // client's handleReply has already stored the fresh token, so put
            // back what the session state actually is: nothing after logout,
            // or the current token after a new login.
            if (m_client != nullptr) {
                m_client->setAccessToken(m_session != nullptr ? m_session->access_token : QString());
            }
            return;
        }
        m_refreshInFlight = false;
        std::vector<TokenCallback> waiters;
        waiters.swap(m_refreshWaiters);
        if (!res.success) {
            for (const TokenCallback &waiter : waiters) {
                if (waiter)
                    waiter(QString(), res.error);
            }
            return;
        }
        const AuthSessionPtr current = m_session;
        if (current == nullptr) {
            for (const TokenCallback &waiter : waiters) {
                if (waiter)
                    waiter(QString(), QStringLiteral("not signed in"));
            }
            return;
        }
        // applyTokens also syncs the HTTP clients' bearer token and bumps the
        // epoch, so waiters are called after the new pair is in place.
        applyTokens(current->username, current->uuid, res.accessToken, res.refreshToken,
                    res.expiresIn);
        for (const TokenCallback &waiter : waiters) {
            if (waiter)
                waiter(res.accessToken, QString());
        }
    });
}

AuthSessionPtr SessionManager::currentSession() const
{
    return m_session;
}

bool SessionManager::isExpired(const AuthSession &session)
{
    if (session.access_token.isEmpty())
        return true;
    if (session.expires_at <= 0)
        return false; // unknown expiry: treat as valid
    return QDateTime::currentMSecsSinceEpoch() >= session.expires_at;
}

bool SessionManager::isExpiringSoon(const AuthSession &session, qint64 skewMs)
{
    if (session.access_token.isEmpty())
        return true;
    if (session.expires_at <= 0)
        return false; // unknown expiry: treat as valid
    return QDateTime::currentMSecsSinceEpoch() + skewMs >= session.expires_at;
}

void SessionManager::applyTokens(const QString &username, const QString &uuid,
                                 const QString &accessToken, const QString &refreshToken,
                                 int expiresIn)
{
    auto session = std::make_shared<AuthSession>();
    session->username = username;
    session->uuid = uuid;
    session->access_token = accessToken;
    session->refresh_token = refreshToken;
    session->expires_at = QDateTime::currentMSecsSinceEpoch() + static_cast<qint64>(expiresIn) * 1000;
    session->is_online = true;
    ++m_sessionEpoch;
    m_session = session;
    // Keep the HTTP client's bearer token in sync so other API clients
    // (SkinClient) can authenticate without a separate token source.
    if (m_client != nullptr)
        m_client->setAccessToken(accessToken);
    // The in-memory session stays valid for this run, so a persistence failure
    // (disk full, DPAPI unavailable) must not fail the login, but it cannot be
    // silently ignored either: the next launch would ask for credentials again.
    if (!m_storage->save(*session))
        qWarning() << "Could not persist the auth session for" << username;
}
