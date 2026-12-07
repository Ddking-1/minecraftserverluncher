// SPDX-License-Identifier: GPL-3.0-only
#include "PathDisplay.h"

namespace PathDisplay {

QString withSoftBreaks(const QString &path)
{
    if (path.isEmpty())
        return path;

    // U+200B ZERO WIDTH SPACE: a legal break opportunity that renders as
    // nothing. It must be a QStringLiteral, not QLatin1String, because the
    // character is not ASCII.
    static const QChar softBreak(0x200B);

    QString out;
    out.reserve(path.size() + path.size() / 8);
    for (const QChar ch : path) {
        out.append(ch);
        if (ch == QLatin1Char('/') || ch == QLatin1Char('\\'))
            out.append(softBreak);
    }
    return out;
}

} // namespace PathDisplay
