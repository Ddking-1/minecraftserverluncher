// SPDX-License-Identifier: GPL-3.0-only
// Project-owned launcher core. Content fingerprint for jar files used by the
// integrity check.
#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

// A jar is a ZIP archive. Anti-cheat cannot trust the file name, the size or the
// modification time: a modified jar can be renamed and its metadata copied. The
// fingerprint therefore has two parts:
//
//  - sha256: a hash of the whole file. Any byte change changes it.
//  - contentDigest: a hash of the sorted central-directory entries (name,
//    uncompressed size, CRC-32, compression method). The CRC-32 is derived from
//    the entry content by the producer, so a modified class changes it, while a
//    re-zip of identical content keeps it. Forging the stored CRC to the old
//    value makes the jar fail at load time (the JVM verifies it), so it cannot
//    be used as a silent edit.
//
// Only the central directory is read, so scanning a large mod folder is cheap.
namespace JarFingerprint {

struct Entry
{
    QString name;
    quint32 crc32 = 0;
    qint64 uncompressedSize = 0;
    quint16 method = 0;
};

struct Result
{
    bool valid = false;
    QString error;
    QString sha256;
    QString contentDigest;
    qint64 size = 0;
    QVector<Entry> entries;
};

// Reads path and computes both digests. A file that is not a readable ZIP
// archive returns valid == false with a reason; it is never treated as "empty".
Result compute(const QString &path);

} // namespace JarFingerprint
