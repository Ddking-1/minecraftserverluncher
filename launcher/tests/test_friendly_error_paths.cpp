// SPDX-License-Identifier: GPL-3.0-only
// The two error sources that used to emit raw English text (the game process
// launcher and the update checker) must hand the UI a plain Hungarian
// explanation, so no technical string can reach a player.
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>

#include "core/UpdateManager.h"
#include "core/GameLauncher.h"

#include <cstdio>

static int failures = 0;
static void check(bool cond, const char *msg)
{
    if (!cond) {
        std::fprintf(stderr, "FAIL: %s\n", msg);
        ++failures;
    }
}

namespace {

// True when the message is a plain Hungarian sentence: it must contain at
// least one of the Hungarian action words used by FriendlyError and it must not
// be the raw technical text (which is English).
bool looksFriendly(const QString &message)
{
    static const char *const kHungarian[] = {
        "nem sikerült", "nem található", "nem indult", "próbáld", "ellenőrizd",
        "telepíts",     "válassz",      "indítsd",    "jelentkezz", "csökkentsd",
        "frissítsd",    "aláírás",      "frissítés",  "leállt",     "hiba",
    };
    // Case-insensitive: the real messages are sentences, so they start with a
    // capital ("Telepíts Java 17-et..."). Matching case-sensitively made this
    // check fail on correct output.
    for (const char *word : kHungarian) {
        if (message.contains(QString::fromUtf8(word), Qt::CaseInsensitive))
            return true;
    }
    return false;
}

// Minimal one-shot HTTP server used to feed UpdateManager a fixed body.
class OneShotHttpServer : public QTcpServer
{
public:
    explicit OneShotHttpServer(QByteArray body) : m_body(std::move(body))
    {
        connect(this, &QTcpServer::newConnection, this, [this]() {
            QTcpSocket *sock = nextPendingConnection();
            connect(sock, &QTcpSocket::readyRead, sock, [this, sock]() {
                sock->readAll();
                sock->write("HTTP/1.1 200 OK\r\nContent-Length: " +
                            QByteArray::number(m_body.size()) +
                            "\r\nConnection: close\r\n\r\n" + m_body);
                sock->disconnectFromHost();
            });
        });
    }

private:
    QByteArray m_body;
};

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);

    // --- GameLauncher -------------------------------------------------------
    {
        // The same failure classes the old MinecraftLauncher path was tested for,
        // asserted on the launcher that is actually used. What must hold: every
        // rejection reaches the player in Hungarian, never as raw English, and a
        // missing Java is reported as such before any classpath detail.
        GameLauncher launcher;
        QString lastError;
        int errors = 0;
        QObject::connect(&launcher, &GameLauncher::launchFailed, &launcher,
                         [&lastError, &errors](const QString &error) {
                             ++errors;
                             lastError = error;
                         });

        QTemporaryDir gameDir;
        check(gameDir.isValid(), "temporary game directory");

        // javaPath is validated first, so a request with nothing set reports the
        // Java problem rather than a missing classpath.
        LaunchRequest empty;
        check(!launcher.start(empty), "a request with no java path is rejected");
        check(errors >= 1, "missing java reports an error");
        check(looksFriendly(lastError), "missing java explained in Hungarian");

        LaunchRequest noClasspath;
        noClasspath.javaPath = QStringLiteral("C:/definitely/missing/java.exe");
        noClasspath.mainClass = QStringLiteral("net.minecraft.client.main.Main");
        noClasspath.workingDir = gameDir.path();
        check(!launcher.start(noClasspath), "a missing java is rejected");
        check(errors >= 2, "missing java reported before the classpath check");
        check(looksFriendly(lastError), "missing java explained in Hungarian (second case)");
        check(lastError.contains(QStringLiteral("Java")),
              "the message names the Java runtime as the problem");

        LaunchRequest emptyMain;
        emptyMain.javaPath = QStringLiteral("C:/definitely/missing/java.exe");
        emptyMain.classpath = QStringLiteral("a.jar");
        emptyMain.workingDir = gameDir.path();
        check(!launcher.start(emptyMain), "an implausible java path is rejected");
        check(errors >= 3, "implausible java reports an error");
        check(looksFriendly(lastError), "implausible java explained in Hungarian");

        // No internal English text may survive into the player-facing message.
        check(!lastError.contains(QStringLiteral("Invalid parameters")),
              "raw parameter text is not shown");
        check(!lastError.contains(QStringLiteral("implausible")),
              "raw internal wording is not shown");
    }

    // --- UpdateManager ------------------------------------------------------
    {
        OneShotHttpServer server(QByteArrayLiteral("{\"not_an_update\":true}"));
        check(server.listen(QHostAddress::LocalHost), "update server listening");

        UpdateManager updater;
        updater.setEndpoints(QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort()),
                             QStringLiteral("0.1.0"));
        updater.setSigningKey(QStringLiteral("test-key"));

        QString reason;
        QEventLoop loop;
        QObject::connect(&updater, &UpdateManager::checkFailed, &loop,
                         [&reason, &loop](const QString &text) {
                             reason = text;
                             loop.quit();
                         });
        QObject::connect(&updater, &UpdateManager::updateInfo, &loop,
                         [&loop](const QString &, const QString &, const QString &, bool) {
                             loop.quit();
                         });
        updater.checkForUpdate();
        QTimer::singleShot(10000, &loop, &QEventLoop::quit);
        loop.exec();

        check(!reason.isEmpty(), "broken manifest is rejected");
        check(looksFriendly(reason), "broken manifest explained in Hungarian");
        check(!reason.contains(QStringLiteral("update object")),
              "raw manifest text is not shown");
    }

    {
        // Signed-looking manifest with a wrong signature: the message must be
        // the safe "not installing" explanation, not the technical wording.
        OneShotHttpServer server(QByteArrayLiteral(
            "{\"update\":{\"version\":\"0.2.0\",\"url\":\"https://cdn.example.com/x.exe\","
            "\"sha256\":\"aabb\",\"mandatory\":true,\"signature\":\"deadbeef\"}}"));
        check(server.listen(QHostAddress::LocalHost), "signature server listening");

        UpdateManager updater;
        updater.setEndpoints(QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort()),
                             QStringLiteral("0.1.0"));
        updater.setSigningKey(QStringLiteral("test-key"));

        QString reason;
        QEventLoop loop;
        QObject::connect(&updater, &UpdateManager::checkFailed, &loop,
                         [&reason, &loop](const QString &text) {
                             reason = text;
                             loop.quit();
                         });
        QObject::connect(&updater, &UpdateManager::updateInfo, &loop,
                         [&loop](const QString &, const QString &, const QString &, bool) {
                             loop.quit();
                         });
        updater.checkForUpdate();
        QTimer::singleShot(10000, &loop, &QEventLoop::quit);
        loop.exec();

        check(!reason.isEmpty(), "unverified manifest is rejected");
        check(looksFriendly(reason), "unverified manifest explained in Hungarian");
        check(reason.contains(QString::fromUtf8("aláírás")),
              "unverified manifest names the signature problem");
        check(!reason.contains(QStringLiteral("signature verification")),
              "raw signature text is not shown");
    }

    if (failures == 0)
        std::printf("friendly_error_paths: all checks passed\n");
    return failures == 0 ? 0 : 1;
}
