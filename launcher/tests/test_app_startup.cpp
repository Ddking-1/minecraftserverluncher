// SPDX-License-Identifier: GPL-3.0-only
// The startup wiring has to be testable, otherwise it is untested code in the
// only place that runs before the window exists.
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <cstdio>

#include "app/AppStartup.h"

namespace {

int g_failures = 0;

void check(bool condition, const char *what)
{
    std::fprintf(stderr, "%s: %s\n", condition ? "ok  " : "FAIL", what);
    if (!condition)
        ++g_failures;
}

QByteArray readAll(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QByteArray();
    return f.readAll();
}

// A source that never answers. Used to prove the startup path returns instead
// of waiting for the network.
class SilentSource : public AppStartup::UpdateSource
{
public:
    void check() override { ++checks; }
    int checks = 0;
};

// Counts signals without needing QSignalSpy, so the test stays Core-only.
class CountingSource : public AppStartup::UpdateSource
{
public:
    void check() override { ++checks; }

    void answer(const QString &version, const QString &url, const QString &sha, bool mandatory)
    {
        emit available(version, url, sha, mandatory);
    }
    void fail(const QString &reason) { emit failed(reason); }

    int checks = 0;
};

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);

    // --- 1. every qInfo/qWarning lands in the file --------------------------
    {
        QTemporaryDir dir;
        check(dir.isValid(), "temp dir for logging");
        if (!dir.isValid())
            return 1;

        const QString logPath = dir.path() + QStringLiteral("/sub/launcher.log");
        const QtMessageHandler previous =
            AppStartup::installFileLogging(logPath, 4096, 2);

        qInfo().noquote() << QStringLiteral("startup-probe-alpha");
        qWarning().noquote() << QStringLiteral("startup-probe-beta");
        qCritical().noquote() << QStringLiteral("startup-probe-gamma");

        qInstallMessageHandler(previous);

        const QByteArray content = readAll(logPath);
        check(!content.isEmpty(), "log file created in a directory that did not exist");
        check(content.contains("startup-probe-alpha"), "qInfo written to the log file");
        check(content.contains("startup-probe-beta"), "qWarning written to the log file");
        check(content.contains("startup-probe-gamma"), "qCritical written to the log file");
        check(content.contains("WARN"), "the log line carries the severity");
        // The message must also still reach the developer when a log file is
        // configured; the handler replaces stderr, so the file is the record.
        check(content.count('\n') >= 3, "each message is one line");
    }

    // --- 2. the file rotates instead of growing without bound --------------
    {
        QTemporaryDir dir;
        check(dir.isValid(), "temp dir for rotation");
        if (!dir.isValid())
            return 1;

        const QString logPath = dir.path() + QStringLiteral("/rotate.log");
        const QtMessageHandler previous =
            AppStartup::installFileLogging(logPath, 256, 2);

        // 40 messages of ~60 bytes each: far past the 256-byte limit, so the
        // logger has to rotate more than once.
        for (int i = 0; i < 40; ++i) {
            qInfo().noquote() << QStringLiteral("rotation-message-%1-padding").arg(i);
        }
        qInstallMessageHandler(previous);

        const QString rotated1 = logPath + QStringLiteral(".1");
        check(QFileInfo::exists(logPath), "current log file exists after rotation");
        check(QFileInfo::exists(rotated1), "rotated file .1 exists");
        check(!QFileInfo::exists(logPath + QStringLiteral(".3")),
              "rotation keeps only the configured number of files");

        const qint64 size = QFileInfo(logPath).size();
        // Rotation happens when the file has already reached maxBytes, so the
        // file may hold at most one more line than the limit. Asserting `<= 256`
        // would be wrong: a single line can legitimately push past the limit,
        // and the point of the limit is an upper bound on growth, not an exact
        // size. One line is well under 100 bytes here.
        check(size <= 256 + 128, "current log file stays near maxBytes (one line over at most)");
        check(size < 40 * 60, "the file did not simply accumulate every message");
    }

    // --- 3. a silent update source cannot block the caller -----------------
    {
        SilentSource silent;
        bool called = false;
        AppStartup::startUpdateCheck(
            &silent, [&called](const QString &, const QString &, const QString &, bool) {
                called = true;
            },
            [&called](const QString &) { called = true; });

        // startUpdateCheck returned even though the source never answered: that
        // is the whole point. A network check must never delay the window.
        check(true, "startUpdateCheck returned without waiting");
        check(silent.checks == 1, "the check was started exactly once");
        check(!called, "no result callback fired for a pending check");
    }

    // --- 4. results reach the callbacks ------------------------------------
    {
        CountingSource source;
        QString gotVersion;
        QString gotFailure;
        int availableCalls = 0;
        int failureCalls = 0;

        AppStartup::startUpdateCheck(
            &source,
            [&](const QString &version, const QString &url, const QString &sha, bool mandatory) {
                ++availableCalls;
                gotVersion = version;
                check(!url.isEmpty(), "update url is passed through");
                check(!sha.isEmpty(), "update sha256 is passed through");
                check(mandatory, "mandatory flag is passed through");
            },
            [&](const QString &reason) {
                ++failureCalls;
                gotFailure = reason;
            });

        check(source.checks == 1, "check started for the answering source");

        source.answer(QStringLiteral("0.9.0"), QStringLiteral("https://example.test/u.zip"),
                      QStringLiteral("deadbeef"), true);
        check(availableCalls == 1, "available callback fired once");
        check(gotVersion == QStringLiteral("0.9.0"), "version passed to the callback");

        source.fail(QStringLiteral("manifest signature invalid"));
        check(failureCalls == 1, "failure callback fired once");
        check(gotFailure == QStringLiteral("manifest signature invalid"),
              "failure reason passed to the callback");

        // A null source is a no-op, not a crash.
        AppStartup::startUpdateCheck(nullptr, nullptr, nullptr);
        check(true, "null update source is ignored");
    }

    // --- 5. defaultLogPath is absolute and named launcher.log --------------
    {
        const QString path = AppStartup::defaultLogPath();
        check(path.endsWith(QStringLiteral("launcher.log")), "default log file name");
        check(QDir::isAbsolutePath(path), "default log path is absolute");
    }

    if (g_failures == 0)
        std::fprintf(stderr, "app_startup: all checks passed\n");
    return g_failures == 0 ? 0 : 1;
}
