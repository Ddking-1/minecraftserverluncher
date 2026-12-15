// SPDX-License-Identifier: GPL-3.0-only
#include "LogSafetyScanner.h"

#include <QRegularExpression>
#include <QStringList>
#include <QVector>

namespace {

// One compiled rule: a pattern matched case-insensitively against a single log
// line plus the short, user-facing reason. The reason stays generic on purpose:
// the dialog says what kind of payload it saw, not how to get past the filter.
struct Rule
{
    QRegularExpression pattern;
    const char *reason;
};

Rule makeRule(const QString &pattern, const char *reason)
{
    Rule rule;
    rule.pattern = QRegularExpression(pattern, QRegularExpression::CaseInsensitiveOption);
    rule.reason = reason;
    return rule;
}

const QVector<Rule> &rules()
{
    static const QVector<Rule> compiled = {
        // Windows shell execution with arguments or encoded payloads.
        makeRule(QStringLiteral(
                     R"((?:\bcmd(?:\.exe)?\s+/[ck]\b)|(?:\bpowershell(?:\.exe)?\b[^\n]*-[eE]nc))"),
                 "Windows parancs-végrehajtás"),
        // Linux/Mac destructive one-liners.
        makeRule(QStringLiteral(R"(\brm\s+-[a-zA-Z]*[rf][a-zA-Z]*\s+/(?:\s|$|\*))"),
                 "gyökér könyvtár törlése"),
        makeRule(QStringLiteral(R"(\bmkfs(?:\.\w+)?\b|\bdd\s+if=/dev/zero\b)"),
                 "lemez formázás"),
        // Classic remote shell patterns.
        makeRule(QStringLiteral(
                     R"((?:/bin/(?:ba)?sh\s+-[ci]\b)|(?:bash\s+-c\s+['"])|(?:curl\s+[^|\n]*\|\s*(?:ba)?sh\b))"),
                 "távoli parancsfuttatás"),
        // Terminal escape / log injection: colour codes are common in a log, but
        // OSC 52 (clipboard write) or a screen clear rewrites what the reader
        // sees, which is an injection attempt.
        makeRule(QStringLiteral(R"(\x1b\]52;|\x1b\]0;|\x1b\[2J)"),
                 "terminál vezérlő karaktersorozat"),
        // HTML/script payloads aimed at an admin web UI that shows the log.
        makeRule(QStringLiteral(R"(<\s*script\b|javascript\s*:)"), "beágyazott szkript"),
        // Path traversal into the server's own files.
        makeRule(QStringLiteral(R"(\.\./\.\./\.\./|\.\.\\\.\.\\\.\.\\)"), "könyvtár-bejárás"),
    };
    return compiled;
}

constexpr int kMaxExcerpt = 160;
constexpr int kMaxLines = 20000;

} // namespace

bool LogSafetyScanner::isSuspiciousLine(const QString &line)
{
    if (line.isEmpty())
        return false;
    for (const Rule &rule : rules()) {
        if (rule.pattern.match(line).hasMatch())
            return true;
    }
    return false;
}

LogSafetyScanner::Result LogSafetyScanner::scan(const QString &logText)
{
    Result result;
    if (logText.trimmed().isEmpty())
        return result; // Empty is not dangerous; the dialog handles emptiness.

    const QStringList lines = logText.split(QLatin1Char('\n'));
    const int limit = static_cast<int>(qMin<qsizetype>(lines.size(), kMaxLines));
    for (int i = 0; i < limit; ++i) {
        const QString &line = lines.at(i);
        if (line.isEmpty())
            continue;
        for (const Rule &rule : rules()) {
            if (!rule.pattern.match(line).hasMatch())
                continue;
            result.safe = false;
            result.lineNumber = i + 1;
            QString excerpt = line.trimmed();
            if (excerpt.size() > kMaxExcerpt)
                excerpt = excerpt.left(kMaxExcerpt) + QChar(0x2026);
            // Strip control characters from the excerpt, so showing it back
            // cannot trigger the same problem inside this dialog.
            static const QRegularExpression control(
                QStringLiteral("[\\x00-\\x08\\x0B\\x0C\\x0E-\\x1F]"));
            excerpt.remove(control);
            result.excerpt = excerpt;
            result.reason = QStringLiteral("%1 (sor: %2)")
                                .arg(QString::fromUtf8(rule.reason),
                                     QString::number(result.lineNumber));
            return result;
        }
    }
    return result;
}
