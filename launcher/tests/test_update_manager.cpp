// SPDX-License-Identifier: GPL-3.0-only
#include <QCoreApplication>
#include <QEventLoop>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

#include "core/UpdateManager.h"
#include "core/UpdateManagerHMAC.h"

#include <cstdio>

static int failures = 0;
static void check(bool cond, const char *msg)
{
    if (!cond) {
        std::fprintf(stderr, "FAIL: %s\n", msg);
        ++failures;
    }
}

// Helper: compute expected HMAC signature for manifest fields.
static QString expectedSignature(const QString &key,
                                 const QString &version,
                                 const QString &url,
                                 const QString &sha256,
                                 bool mandatory)
{
    return hmacManifestSignature(key, version, url, sha256, mandatory);
}

static QByteArray manifestJson(const QString &version,
                               const QString &url,
                               const QString &sha256,
                               bool mandatory,
                               const QString &signature)
{
    QJsonObject u;
    u.insert(QStringLiteral("version"), version);
    u.insert(QStringLiteral("url"), url);
    u.insert(QStringLiteral("sha256"), sha256);
    if (mandatory)
        u.insert(QStringLiteral("mandatory"), true);
    u.insert(QStringLiteral("signature"), signature);
    QJsonObject root;
    root.insert(QStringLiteral("update"), u);
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

struct ManifestResult {
    int updateInfoCount = 0;
    int checkFailedCount = 0;
    QByteArray requestLine;
    QString version;
    QString url;
    QString sha256;
    QString reason;
    bool mandatory = false;
};

// Serves exactly one manifest response over loopback and returns what
// UpdateManager reported for it.
static ManifestResult requestManifest(const QByteArray &body, const QString &signingKey)
{
    ManifestResult result;
    QByteArray received;
    bool responded = false;

    QTcpServer server;
    check(server.listen(QHostAddress::LocalHost, 0), "listen");
    QObject::connect(&server, &QTcpServer::newConnection, &server,
                     [&server, &received, &responded, body]() {
        QTcpSocket *sock = server.nextPendingConnection();
        QObject::connect(sock, &QTcpSocket::readyRead, sock,
                         [sock, &received, &responded, body]() {
            received += sock->readAll();
            if (responded || !received.contains("\r\n\r\n"))
                return;
            responded = true;
            sock->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: "
                        + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
            sock->disconnectFromHost();
        });
    });

    UpdateManager updater;
    updater.setEndpoints(QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort()),
                         QStringLiteral("0.1.0"));
    updater.setSigningKey(signingKey);

    bool finished = false;
    QEventLoop loop;
    QObject::connect(&updater, &UpdateManager::updateInfo, &loop,
                     [&](const QString &v, const QString &url, const QString &sha, bool mandatory) {
                         ++result.updateInfoCount;
                         result.version = v;
                         result.url = url;
                         result.sha256 = sha;
                         result.mandatory = mandatory;
                         finished = true;
                         loop.quit();
                     });
    QObject::connect(&updater, &UpdateManager::checkFailed, &loop, [&](const QString &reason) {
        ++result.checkFailedCount;
        result.reason = reason;
        finished = true;
        loop.quit();
    });

    updater.checkForUpdate();
    QTimer::singleShot(15000, &loop, &QEventLoop::quit);
    loop.exec();
    check(finished, "manifest request completed");
    const int lineEnd = received.indexOf("\r\n");
    result.requestLine = lineEnd < 0 ? received : received.left(lineEnd);
    return result;
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);

    // Verify currentVersion passthrough and endpoint trimming.
    UpdateManager mgr;
    mgr.setEndpoints(QStringLiteral("http://127.0.0.1:9/"), QStringLiteral("0.1.0"));
    check(mgr.currentVersion() == QStringLiteral("0.1.0"), "current version stored");
    // (Endpoint trimming + network behavior is covered by the running server below.)

    // --- HMAC verification unit tests (TDD) ---
    const QString signingKey = QStringLiteral("test-signing-key-12345");
    const QString version = QStringLiteral("0.2.0");
    const QString url = QStringLiteral("https://cdn.example.com/updates/x.exe");
    const QString sha256 = QStringLiteral("abcdef1234567890");

    // Valid signature should verify.
    QString validSig = expectedSignature(signingKey, version, url, sha256, true);
    check(verifyManifestSignature(signingKey, version, url, sha256, true, validSig),
          "valid HMAC signature accepted");

    // Empty key should reject.
    check(!verifyManifestSignature(QString(), version, url, sha256, true, validSig),
          "empty key rejected");

    // Empty signature should reject.
    check(!verifyManifestSignature(signingKey, version, url, sha256, true, QString()),
          "empty signature rejected");

    // Wrong signature should reject.
    check(!verifyManifestSignature(signingKey, version, url, sha256, true, QStringLiteral("badsig")),
          "invalid HMAC signature rejected");

    // Different mandatory flag should reject.
    QString sigNotMandatory = expectedSignature(signingKey, version, url, sha256, false);
    check(!verifyManifestSignature(signingKey, version, url, sha256, true, sigNotMandatory),
          "mandatory mismatch rejected");

    // Tampering with URL should reject.
    QString sigTamperedUrl = expectedSignature(signingKey, version, url, sha256, true);
    check(!verifyManifestSignature(signingKey, version, QStringLiteral("https://evil.com/x.exe"), sha256, true, sigTamperedUrl),
          "tampered URL rejected");

    // Tampered SHA-256 should reject.
    QString sigTamperedSha = expectedSignature(signingKey, version, url, sha256, true);
    check(!verifyManifestSignature(signingKey, version, url, QStringLiteral("0000aabb"), true, sigTamperedSha),
          "tampered sha256 rejected");

    // --- End HMAC verification unit tests ---

    // --- End-to-end compatibility with the Go backend canonical form ---
    // Fixed HMAC-SHA256 generated independently with the Go backend's
    // canonical string (version|url|sha256|mandatory as 1/0), not with
    // hmacManifestSignature. Explicit test-only key; never a real secret.
    const QString backendKey = QStringLiteral("b5-test-only-update-signing-key");
    const QString backendVersion = QStringLiteral("1.2.3");
    const QString backendUrl =
        QStringLiteral("https://cdn.example.com/MinecraftServerLauncher-1.2.3-setup.exe");
    const QString backendSha256 =
        QStringLiteral("aaaabbbbccccddddeeeeffff0000111122223333444455556666777788889999");
    const QString backendSignature =
        QStringLiteral("58af8638295d607d50e77b258e98edc1d211982fe31b01fcb166250c5330c83f");

    // Valid backend signature is accepted with the exact manifest fields.
    ManifestResult valid =
        requestManifest(manifestJson(backendVersion, backendUrl, backendSha256, true,
                                     backendSignature),
                        backendKey);
    check(valid.updateInfoCount == 1 && valid.checkFailedCount == 0,
          "valid backend vector emits updateInfo only");
    check(valid.requestLine.startsWith("GET /api/v1/updates/manifest "),
          "backend vector requested GET /api/v1/updates/manifest");
    check(valid.version == backendVersion, "backend vector version");
    check(valid.url == backendUrl, "backend vector url");
    check(valid.sha256 == backendSha256, "backend vector sha256");
    check(valid.mandatory, "backend vector mandatory");

    // Tampering with a signed field while keeping the signature is rejected.
    ManifestResult tampered =
        requestManifest(manifestJson(backendVersion, QStringLiteral("https://evil.example.com/x.exe"),
                                     backendSha256, true, backendSignature),
                        backendKey);
    check(tampered.updateInfoCount == 0 && tampered.checkFailedCount == 1,
          "tampered signed field rejected via checkFailed");
    check(!tampered.reason.isEmpty(), "tampered field failure reason present");

    // A bad signature is rejected through checkFailed without updateInfo.
    ManifestResult badSig =
        requestManifest(manifestJson(backendVersion, backendUrl, backendSha256, true,
                                     QStringLiteral("0000000000000000000000000000000000000000000000000000000000000000")),
                        backendKey);
    check(badSig.updateInfoCount == 0 && badSig.checkFailedCount == 1,
          "bad signature rejected via checkFailed");
    check(!badSig.reason.isEmpty(), "bad signature failure reason present");

    if (failures == 0)
        std::printf("update_manager: all checks passed\n");
    return failures == 0 ? 0 : 1;
}