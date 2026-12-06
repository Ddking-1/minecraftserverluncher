// SPDX-License-Identifier: GPL-3.0-only
#include "AppStartup.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QStandardPaths>
#include <QtGlobal>

#include "core/RotatingFileLogger.h"

namespace {

// The handler runs on whatever thread logged, including worker threads, so the
// log file is written under a mutex. It must not recurse: writing inside the
// handler must never produce another message.
QMutex g_logMutex;
QString g_logPath;
qint64 g_maxBytes = 1048576;
int g_maxFiles = 3;

const char *levelName(QtMsgType type)
{
    switch (type) {
    case QtDebugMsg:
        return "DEBUG";
    case QtInfoMsg:
        return "INFO";
    case QtWarningMsg:
        return "WARN";
    case QtCriticalMsg:
        return "ERROR";
    case QtFatalMsg:
        return "FATAL";
    }
    return "LOG";
}

void fileLogHandler(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    // Nothing to write to (logging not configured): fall back to stderr so a
    // message is never silently dropped.
    QString path;
    qint64 maxBytes = 0;
    int maxFiles = 0;
    {
        QMutexLocker locker(&g_logMutex);
        path = g_logPath;
        maxBytes = g_maxBytes;
        maxFiles = g_maxFiles;
    }
    if (path.isEmpty()) {
        std::fprintf(stderr, "%s\n", qPrintable(message));
        return;
    }

    QString line = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    line += QLatin1Char(' ');
    line += QLatin1String(levelName(type));
    line += QLatin1Char(' ');
    if (context.category != nullptr && qstrcmp(context.category, "default") != 0) {
        line += QLatin1Char('[');
        line += QLatin1String(context.category);
        line += QLatin1String("] ");
    }
    line += message;

    QMutexLocker locker(&g_logMutex);
    RotatingFileLogger::log(path, line, maxBytes, maxFiles);
}

} // namespace

namespace AppStartup {

QtMessageHandler installFileLogging(const QString &logPath, qint64 maxBytes, int maxFiles)
{
    {
        QMutexLocker locker(&g_logMutex);
        g_logPath = logPath;
        g_maxBytes = maxBytes > 0 ? maxBytes : 1048576;
        g_maxFiles = maxFiles;
    }
    if (!logPath.isEmpty()) {
        // Create the directory up front: the first log line must not be lost
        // because the app data directory did not exist yet.
        QDir().mkpath(QFileInfo(logPath).absolutePath());
    }
    return qInstallMessageHandler(fileLogHandler);
}

QString defaultLogPath()
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (dir.isEmpty())
        dir = QDir::homePath() + QStringLiteral("/.minecraftserverlauncher");
    return dir + QStringLiteral("/launcher.log");
}

void startUpdateCheck(UpdateSource *source,
                      const std::function<void(const QString &, const QString &,
                                               const QString &, bool)> &onAvailable,
                      const std::function<void(const QString &)> &onFailure)
{
    if (source == nullptr)
        return;

    if (onAvailable) {
        QObject::connect(source, &UpdateSource::available, source,
                         [onAvailable](const QString &version, const QString &url,
                                       const QString &sha256, bool mandatory) {
                             onAvailable(version, url, sha256, mandatory);
                         });
    }
    if (onFailure) {
        QObject::connect(source, &UpdateSource::failed, source,
                         [onFailure](const QString &reason) { onFailure(reason); });
    }

    // Deliberately not called inline: the check must not delay the window. The
    // source is expected to emit later (it does network I/O).
    source->check();
}

} // namespace AppStartup
