// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QString>

// Client-side pre-flight check for a crash report's log text.
//
// The report is sent to a server that other people operate, so the launcher
// refuses to upload a log that looks like it carries an attack payload (shell
// commands aimed at Windows or Linux, script injection, log injection with
// terminal control characters). This is a courtesy filter: it must never turn a
// normal stack trace into a "malicious" one, so it only matches unambiguous
// command/payload shapes and reports the first offending line.
class LogSafetyScanner
{
public:
    struct Result
    {
        // True when the log may be sent. An empty log is allowed here; the
        // dialog decides separately whether an entirely empty report is usable.
        bool safe = true;
        // Human readable reason with the line number, empty when safe.
        QString reason;
        // The matching line, trimmed and capped, for the dialog to show.
        QString excerpt;
        int lineNumber = 0;
    };

    [[nodiscard]] static Result scan(const QString &logText);

    // Exposed for tests: one line against the same rules.
    [[nodiscard]] static bool isSuspiciousLine(const QString &line);
};
