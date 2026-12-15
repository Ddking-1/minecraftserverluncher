// SPDX-License-Identifier: GPL-3.0-only
// Project-owned launcher core. Game process launcher (JVM bootstrap).
#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QProcessEnvironment>

class QProcess;

// LaunchRequest describes a single JVM launch.
struct LaunchRequest
{
    QString javaPath;
    QString classpath;
    QString mainClass;
    QString nativesDir;
    QString workingDir;
    int maxMemoryMb = 0;
    int minMemoryMb = 0;
    QStringList extraJvmArgs;
    QStringList gameArgs;
};

// GameLauncher starts the Minecraft JVM via QProcess. No credential is passed
// to the game: authorization travels through the single-use join-ticket file
// the Fabric client mod reads during login (DECISION-010).
class GameLauncher : public QObject
{
    Q_OBJECT
public:
    explicit GameLauncher(QObject *parent = nullptr);

    // Validate the request and start the process. Returns false and emits
    // launchFailed if the request is not safe (no java path, no classpath,
    // empty main class, or an implausible java executable).
    bool start(const LaunchRequest &req);

    bool isRunning() const;
    void stop();

    // Test hook: expose the prepared environment and arguments so tests can
    // assert no credential is placed in either.
    QProcessEnvironment preparedEnvironment(const LaunchRequest &req) const;
    QStringList preparedArguments(const LaunchRequest &req) const;

signals:
    void gameStarted(qint64 pid);
    void gameFinished(int exitCode);
    void launchFailed(const QString &reason);

private:
    QProcess *m_process = nullptr;
};
