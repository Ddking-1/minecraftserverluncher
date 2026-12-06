// SPDX-License-Identifier: GPL-3.0-only
// Project-owned launcher core. The single implementation of the metadata and
// archive path guards. Every subsystem that turns an untrusted relative name
// into a filesystem path must call these instead of rolling its own check.
#pragma once

#include <QString>

namespace PathGuards {

// A relative path that cannot escape the directory it is resolved against:
// non-empty, not absolute, no drive/stream colon, and no ".." segment with
// either separator.
bool isSafeRelativePath(const QString &path);

// True when targetPath stays inside baseDir after lexical cleanup. Accepts the
// base directory itself, rejects siblings reached through "..".
bool pathInside(const QString &baseDir, const QString &targetPath);

} // namespace PathGuards
