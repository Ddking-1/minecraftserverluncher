// SPDX-License-Identifier: GPL-3.0-only
// Project-owned launcher core. The process-level wiring that has to happen
// before (and independently of) the window: one log file for every qInfo/
// qWarning/qCritical call in the process, and the startup update check.
//
// This lives outside main.cpp so it can be tested. main.cpp stays a
// composition root that calls these functions and then shows the window.
#pragma once

#include <QString>
#include <QObject>

#include <functional>

namespace AppStartup {

// Install the Qt message handler that appends every log message to logPath.
// Rotation keeps at most maxFiles old files. Returns the previous handler so a
// test can restore it with qInstallMessageHandler.
//
// Must be called before anything worth logging happens. Repeated calls replace
// the handler rather than stacking two of them.
QtMessageHandler installFileLogging(const QString &logPath, qint64 maxBytes = 1048576,
                                    int maxFiles = 3);

// Default log path: <AppDataLocation>/launcher.log, falling back to the home
// directory when QStandardPaths cannot resolve one.
QString defaultLogPath();

// Where the update check gets its manifest from. Injectable so the startup
// behaviour can be tested without a server; production passes a real object
// that has setEndpoints/setSigningKey applied.
class UpdateSource : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    // Starts a check. Exactly one of the two signals must follow; a source that
    // never answers simply leaves the check pending, which must never block the
    // window.
    virtual void check() = 0;

signals:
    // version, url, sha256, mandatory
    void available(const QString &version, const QString &url, const QString &sha256,
                   bool mandatory);
    void failed(const QString &reason);
};

// Connect `source` and its result signals to the two plain callbacks, start the
// check, and return immediately. Nothing here blocks or throws: a failed check
// is reported to `onFailure`, never fatal. Passing a null source is a no-op.
void startUpdateCheck(UpdateSource *source,
                      const std::function<void(const QString &, const QString &,
                                               const QString &, bool)> &onAvailable,
                      const std::function<void(const QString &)> &onFailure);

} // namespace AppStartup
