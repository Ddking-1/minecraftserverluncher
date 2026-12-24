// SPDX-License-Identifier: GPL-3.0-only
// Project-owned launcher core. Abstract base for a single launch step.
#pragma once

#include <QObject>
#include <QString>

class LaunchTask;

// One stage of a launch pipeline. A step performs its work in executeTask()
// and signals readyForLaunch() when done so LaunchTask can proceed to the next
// step. Steps are re-entrant and abortable.
class LaunchStep : public QObject
{
    Q_OBJECT
public:
    explicit LaunchStep(LaunchTask *parent);
    ~LaunchStep() override;

    // Perform the step's work. Must eventually emit readyForLaunch() (or
    // emitFailed()) exactly once.
    virtual void executeTask() = 0;

    // Called by LaunchTask when the step is aborted.
    virtual void abort() {}

    // Called by LaunchTask when the step has finished and the launch ended.
    virtual void finalize() {}

    // Called when the launcher is about to exit while this step still owns a
    // running child process. The default does nothing; a step that started a
    // process must release it so quitting the launcher does not kill the game.
    virtual void detach() {}

signals:
    // Append a line to the launch log.
    void logLine(const QString &line);
    // Emitted when the step has completed its work.
    void readyForLaunch();
    // Emitted when the step failed; the launch is aborted.
    void failed(const QString &reason);
    // Emitted when a process this step started ended on its own (the player
    // quit the game). A crash or a failed start reports through failed().
    void gameStopped();
    // Human-readable phase text for the launch button's status line.
    // percent is 0..100 when the step can measure progress, -1 otherwise.
    void progress(const QString &message, int percent);
    // Emitted right after the game process exists, so the UI can wait for its
    // window before claiming that the game is running.
    void gameProcessStarted(qint64 pid);

protected:
    LaunchTask *m_parent;
};
