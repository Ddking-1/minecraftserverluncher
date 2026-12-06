// SPDX-License-Identifier: GPL-3.0-only
#include "PathGuards.h"

#include <QDir>
#include <QRegularExpression>

namespace PathGuards {

bool isSafeRelativePath(const QString &path)
{
    if (path.isEmpty())
        return false;
    if (QDir::isAbsolutePath(path))
        return false;
    if (path.contains(QLatin1Char(':')))
        return false;
    const QStringList parts = path.split(QRegularExpression(QStringLiteral("[/\\\\]")),
                                         Qt::SkipEmptyParts);
    for (const QString &part : parts) {
        if (part == QLatin1String(".."))
            return false;
    }
    return !parts.isEmpty();
}

bool pathInside(const QString &baseDir, const QString &targetPath)
{
    const QDir base(baseDir);
    const QString rel = base.relativeFilePath(QDir::cleanPath(targetPath));
    if (rel.isEmpty() || rel == QLatin1String("."))
        return true;
    return !rel.startsWith(QStringLiteral("../")) && rel != QStringLiteral("..");
}

} // namespace PathGuards
