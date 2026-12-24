// SPDX-License-Identifier: GPL-3.0-only
// Qt Test for SessionManager: concurrent callers share one refresh request,
// a fresh token is used as is, logout sends the access token as a Bearer
// header together with the refresh token, and a refresh that completes after
// logout (or a new login) never resurrects the ended session.
#include <QtTest>

#include <QEventLoop>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>

#include "auth/BackendAuthClient.h"
#include "auth/SessionManager.h"
#include "auth/TokenStorage.h"

class FakeAuthServer : public QObject
{
    Q_OBJECT
public:
    explicit FakeAuthServer(QObject *parent = nullptr) : QObject(parent)
    {
        if (!m_server.listen(QHostAddress::LocalHost, 0))
            qFatal("cannot listen");
        connect(&m_server, &QTcpServer::newConnection, this, [this]() {
            while (QTcpSocket *socket = m_server.nextPendingConnection()) {
                m_conns.append(Conn{socket, QByteArray()});
                connect(socket, &QTcpSocket::readyRead, this, [this, socket]() { handle(socket); });
                connect(socket, &QTcpSocket::disconnected, this, [this, socket]() {
                    for (int i = 0; i < m_conns.size(); ++i) {
                        if (m_conns.at(i).socket == socket) {
                            m_conns.removeAt(i);
                            break;
                        }
                    }
                    socket->deleteLater();
                });
            }
        });
    }

    quint16 port() const { return m_server.serverPort(); }

    // Defaults: login issues a token that is already inside the refresh skew
    // window (2 minutes), so withValidAccessToken refresh it.
    QByteArray loginResponse = QByteArrayLiteral(
        "{\"access_token\":\"a1\",\"refresh_token\":\"r1\","
        "\"token_type\":\"Bearer\",\"expires_in\":120}");
    QByteArray refreshResponse = QByteArrayLiteral(
        "{\"access_token\":\"a2\",\"refresh_token\":\"r2\","
        "\"token_type\":\"Bearer\",\"expires_in\":3600}");
    QByteArray logoutResponse = QByteArrayLiteral("{\"status\":\"ok\"}");

    int refreshDelayMs = 0;

    int loginCount = 0;
    int refreshCount = 0;
    int logoutCount = 0;
    QString lastRefreshToken;
    QString logoutAuthorization;
    QByteArray logoutBody;

private:
    struct Conn {
        QTcpSocket *socket = nullptr;
        QByteArray buffer;
    };

    void handle(QTcpSocket *socket)
    {
        Conn *conn = nullptr;
        for (int i = 0; i < m_conns.size(); ++i) {
            if (m_conns.at(i).socket == socket) {
                conn = &m_conns[i];
                break;
            }
        }
        if (conn == nullptr)
            return;
        conn->buffer += socket->readAll();

        const int headerEnd = conn->buffer.indexOf("\r\n\r\n");
        if (headerEnd < 0)
            return;
        const QByteArray header = conn->buffer.left(headerEnd);
        int contentLength = 0;
        QString authorization;
        const QList<QByteArray> lines = header.split('\n');
        for (const QByteArray &rawLine : lines) {
            const QByteArray line = rawLine.trimmed();
            const int colon = line.indexOf(':');
            if (colon <= 0)
                continue;
            const QByteArray name = line.left(colon).trimmed().toLower();
            const QByteArray value = line.mid(colon + 1).trimmed();
            if (name == "content-length")
                contentLength = value.toInt();
            else if (name == "authorization")
                authorization = QString::fromLatin1(value);
        }
        const int bodyStart = headerEnd + 4;
        if (conn->buffer.size() < bodyStart + contentLength)
            return;

        const QList<QByteArray> requestLine = lines.value(0).trimmed().split(' ');
        const QString path = requestLine.size() >= 2 ? QString::fromLatin1(requestLine.at(1))
                                                      : QString();
        const QByteArray body = conn->buffer.mid(bodyStart, contentLength);
        conn->buffer.remove(0, bodyStart + contentLength);

        QByteArray responseBody;
        int delay = 0;
        if (path == QLatin1String("/api/v1/auth/login")) {
            ++loginCount;
            responseBody = loginResponse;
        } else if (path == QLatin1String("/api/v1/auth/refresh")) {
            ++refreshCount;
            lastRefreshToken =
                QJsonDocument::fromJson(body).object().value(QStringLiteral("refresh_token")).toString();
            responseBody = refreshResponse;
            delay = refreshDelayMs;
        } else if (path == QLatin1String("/api/v1/auth/logout")) {
            ++logoutCount;
            logoutAuthorization = authorization;
            logoutBody = body;
            responseBody = logoutResponse;
        } else {
            responseBody = QByteArrayLiteral("{\"error\":\"not found\"}");
        }

        QByteArray response = "HTTP/1.1 200 OK\r\n";
        response += "Content-Type: application/json\r\n";
        response += "Content-Length: " + QByteArray::number(responseBody.size()) + "\r\n";
        response += "Connection: close\r\n\r\n";
        response += responseBody;
        const auto send = [socket, response]() {
            if (socket->state() == QAbstractSocket::ConnectedState) {
                socket->write(response);
                socket->flush();
                socket->disconnectFromHost();
            }
        };
        if (delay > 0)
            QTimer::singleShot(delay, socket, send);
        else
            send();
    }

    QTcpServer m_server;
    QList<Conn> m_conns;
};

namespace {

bool loginUser(SessionManager &manager)
{
    QEventLoop loop;
    bool ok = false;
    manager.login(QStringLiteral("player1"), QStringLiteral("secret"), QStringLiteral("dev-1"),
                  QStringLiteral("Desktop"), [&](bool success, const QString &) {
                      ok = success;
                      loop.quit();
                  });
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    loop.exec();
    return ok;
}

bool logoutUser(SessionManager &manager)
{
    QEventLoop loop;
    bool ok = false;
    manager.logout([&](bool success, const QString &) {
        ok = success;
        loop.quit();
    });
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    loop.exec();
    return ok;
}

} // namespace

class TestSessionManager : public QObject
{
    Q_OBJECT

private slots:
    void expiringSoonWindow();
    void freshTokenNeedsNoRefresh();
    void concurrentRefreshUsesSingleRequest();
    void logoutSendsBearerAndClearsStorage();
    void logoutDuringInFlightRefreshDoesNotResurrect();
    void loginUsesCanonicalUsernameFromResponse();
};

void TestSessionManager::expiringSoonWindow()
{
    AuthSession session;
    session.access_token = QStringLiteral("token");
    session.expires_at = 0; // unknown expiry: treated as valid
    QVERIFY(!SessionManager::isExpiringSoon(session, 5 * 60 * 1000));

    session.expires_at = QDateTime::currentMSecsSinceEpoch() + 10 * 60 * 1000LL;
    QVERIFY(!SessionManager::isExpiringSoon(session, 5 * 60 * 1000));
    session.expires_at = QDateTime::currentMSecsSinceEpoch() + 2 * 60 * 1000LL;
    QVERIFY(SessionManager::isExpiringSoon(session, 5 * 60 * 1000));
    session.access_token.clear();
    QVERIFY(SessionManager::isExpiringSoon(session, 5 * 60 * 1000));
}

void TestSessionManager::freshTokenNeedsNoRefresh()
{
    FakeAuthServer server;
    server.loginResponse = QByteArrayLiteral(
        "{\"access_token\":\"a1\",\"refresh_token\":\"r1\","
        "\"token_type\":\"Bearer\",\"expires_in\":3600}");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    TokenStorage storage(dir.path());
    BackendAuthClient client;
    client.setBackendUrl(QStringLiteral("http://127.0.0.1:%1").arg(server.port()));
    SessionManager manager(&client, &storage);
    QVERIFY(loginUser(manager));

    QEventLoop loop;
    QString gotToken;
    QString gotError;
    bool called = false;
    manager.withValidAccessToken([&](const QString &token, const QString &error) {
        gotToken = token;
        gotError = error;
        called = true;
        loop.quit();
    });
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    loop.exec();

    QVERIFY(called);
    QCOMPARE(gotError, QString());
    QCOMPARE(gotToken, QStringLiteral("a1"));
    QCOMPARE(server.refreshCount, 0);
    QCOMPARE(server.loginCount, 1);
}

void TestSessionManager::concurrentRefreshUsesSingleRequest()
{
    FakeAuthServer server;
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    TokenStorage storage(dir.path());
    BackendAuthClient client;
    client.setBackendUrl(QStringLiteral("http://127.0.0.1:%1").arg(server.port()));
    SessionManager manager(&client, &storage);
    QVERIFY(loginUser(manager));
    QCOMPARE(manager.currentSession()->access_token, QStringLiteral("a1"));
    QCOMPARE(server.refreshCount, 0);

    QString token1, token2, err1, err2;
    int callbacks = 0;
    QEventLoop loop;
    const auto onToken = [&](QString &token, QString &error) {
        return [&token, &error, &callbacks, &loop](const QString &t, const QString &e) {
            token = t;
            error = e;
            if (++callbacks == 2)
                loop.quit();
        };
    };
    // Both calls are made before the event loop runs: the second caller must
    // wait for the first caller's refresh instead of sending its own.
    manager.withValidAccessToken(onToken(token1, err1));
    manager.withValidAccessToken(onToken(token2, err2));
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    loop.exec();

    QCOMPARE(callbacks, 2);
    QCOMPARE(err1, QString());
    QCOMPARE(err2, QString());
    QCOMPARE(token1, QStringLiteral("a2"));
    QCOMPARE(token2, QStringLiteral("a2"));
    QCOMPARE(server.refreshCount, 1);
    QCOMPARE(server.lastRefreshToken, QStringLiteral("r1"));
    QVERIFY(manager.currentSession() != nullptr);
    QCOMPARE(manager.currentSession()->access_token, QStringLiteral("a2"));
    QCOMPARE(manager.currentSession()->refresh_token, QStringLiteral("r2"));
    QCOMPARE(client.accessToken(), QStringLiteral("a2"));
    AuthSession stored;
    QVERIFY(storage.load(QStringLiteral("player1"), stored));
    QCOMPARE(stored.access_token, QStringLiteral("a2"));
    QCOMPARE(stored.refresh_token, QStringLiteral("r2"));

    // The new token is outside the skew window: the next call does not refresh.
    QEventLoop loop2;
    QString token3;
    bool called = false;
    manager.withValidAccessToken([&](const QString &token, const QString &) {
        token3 = token;
        called = true;
        loop2.quit();
    });
    QTimer::singleShot(5000, &loop2, &QEventLoop::quit);
    loop2.exec();
    QVERIFY(called);
    QCOMPARE(token3, QStringLiteral("a2"));
    QCOMPARE(server.refreshCount, 1);
}

void TestSessionManager::logoutSendsBearerAndClearsStorage()
{
    FakeAuthServer server;
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    TokenStorage storage(dir.path());
    BackendAuthClient client;
    client.setBackendUrl(QStringLiteral("http://127.0.0.1:%1").arg(server.port()));
    SessionManager manager(&client, &storage);
    QVERIFY(loginUser(manager));

    QVERIFY(logoutUser(manager));

    QCOMPARE(server.logoutCount, 1);
    QCOMPARE(server.logoutAuthorization, QStringLiteral("Bearer a1"));
    const QJsonObject body = QJsonDocument::fromJson(server.logoutBody).object();
    QCOMPARE(body.value(QStringLiteral("refresh_token")).toString(), QStringLiteral("r1"));
    QVERIFY(manager.currentSession() == nullptr);
    QCOMPARE(client.accessToken(), QString());
    AuthSession stored;
    QVERIFY(!storage.load(QStringLiteral("player1"), stored));
}

void TestSessionManager::logoutDuringInFlightRefreshDoesNotResurrect()
{
    FakeAuthServer server;
    server.refreshDelayMs = 250;
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    TokenStorage storage(dir.path());
    BackendAuthClient client;
    client.setBackendUrl(QStringLiteral("http://127.0.0.1:%1").arg(server.port()));
    SessionManager manager(&client, &storage);
    QVERIFY(loginUser(manager));

    QEventLoop loop;
    QString waiterToken = QStringLiteral("unset");
    QString waiterError;
    bool waiterCalled = false;
    manager.withValidAccessToken([&](const QString &token, const QString &error) {
        waiterToken = token;
        waiterError = error;
        waiterCalled = true;
        loop.quit();
    });

    // Logout while the refresh request is still waiting for its response.
    bool logoutOk = false;
    manager.logout([&](bool success, const QString &) {
        logoutOk = success;
        loop.quit();
    });
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    loop.exec();
    QVERIFY(waiterCalled);
    QVERIFY(logoutOk);

    // Give the delayed refresh response time to arrive.
    QEventLoop settle;
    QTimer::singleShot(450, &settle, &QEventLoop::quit);
    settle.exec();

    QCOMPARE(waiterToken, QString());
    QVERIFY(!waiterError.isEmpty());
    QVERIFY(manager.currentSession() == nullptr);
    QCOMPARE(client.accessToken(), QString());
    AuthSession stored;
    QVERIFY(!storage.load(QStringLiteral("player1"), stored));
    QCOMPARE(server.refreshCount, 1); // no second refresh after logout
}

void TestSessionManager::loginUsesCanonicalUsernameFromResponse()
{
    FakeAuthServer server;
    server.loginResponse = QByteArrayLiteral(
        "{\"access_token\":\"a1\",\"refresh_token\":\"r1\",\"username\":\"MixedCase_User\","
        "\"token_type\":\"Bearer\",\"expires_in\":3600}");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    TokenStorage storage(dir.path());
    BackendAuthClient client;
    client.setBackendUrl(QStringLiteral("http://127.0.0.1:%1").arg(server.port()));
    SessionManager manager(&client, &storage);

    QEventLoop loop;
    bool ok = false;
    // The player typed a different casing than the registered account.
    manager.login(QStringLiteral("mixedcase_user"), QStringLiteral("secret"),
                  QStringLiteral("dev-1"), QStringLiteral("Desktop"),
                  [&](bool success, const QString &) {
                      ok = success;
                      loop.quit();
                  });
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    loop.exec();

    QVERIFY(ok);
    QVERIFY(manager.currentSession() != nullptr);
    // The backend's canonical spelling wins: this is what becomes --username
    // (and therefore the offline UUID) and the key of the stored session.
    QCOMPARE(manager.currentSession()->username, QStringLiteral("MixedCase_User"));
    AuthSession stored;
    QVERIFY(storage.load(QStringLiteral("MixedCase_User"), stored));
    // The name saved inside the session is the canonical one, not the typed
    // one (on a case-insensitive filesystem both spellings share one file).
    QCOMPARE(stored.username, QStringLiteral("MixedCase_User"));
    QCOMPARE(stored.access_token, QStringLiteral("a1"));
    QCOMPARE(stored.refresh_token, QStringLiteral("r1"));
}

QTEST_GUILESS_MAIN(TestSessionManager)
#include "test_session_manager.moc"
