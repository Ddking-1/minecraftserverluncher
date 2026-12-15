// SPDX-License-Identifier: GPL-3.0-only
#include "JarFingerprint.h"

#include <QCryptographicHash>
#include <QFile>
#include <QtEndian>
#include <algorithm>

namespace {

constexpr quint32 kEndOfCentralDirectory = 0x06054b50;
constexpr quint32 kCentralDirectoryHeader = 0x02014b50;
constexpr int kEocdSize = 22;
constexpr int kCentralHeaderSize = 46;
constexpr int kMaxComment = 0xFFFF;
constexpr int kMaxEntries = 100000;
constexpr qint64 kMaxDirectoryBytes = 64LL * 1024 * 1024;

quint16 readLe16(const QByteArray &data, int offset)
{
    return qFromLittleEndian<quint16>(reinterpret_cast<const uchar *>(data.constData() + offset));
}

quint32 readLe32(const QByteArray &data, int offset)
{
    return qFromLittleEndian<quint32>(reinterpret_cast<const uchar *>(data.constData() + offset));
}

} // namespace

namespace JarFingerprint {

Result compute(const QString &path)
{
    Result result;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        result.error = QStringLiteral("cannot open %1").arg(path);
        return result;
    }
    const qint64 fileSize = file.size();
    result.size = fileSize;
    if (fileSize < kEocdSize) {
        result.error = QStringLiteral("file is too short to be a jar");
        return result;
    }

    // The EOCD record sits at the end, followed only by an optional comment.
    const qint64 tailSize = qMin<qint64>(fileSize, kEocdSize + kMaxComment);
    if (!file.seek(fileSize - tailSize)) {
        result.error = QStringLiteral("cannot seek in %1").arg(path);
        return result;
    }
    const QByteArray tail = file.read(tailSize);
    if (tail.size() != tailSize) {
        result.error = QStringLiteral("cannot read the end of %1").arg(path);
        return result;
    }

    int eocdPos = -1;
    for (int i = static_cast<int>(tail.size()) - kEocdSize; i >= 0; --i) {
        if (readLe32(tail, i) == kEndOfCentralDirectory) {
            eocdPos = i;
            break;
        }
    }
    if (eocdPos < 0) {
        result.error = QStringLiteral("no ZIP end-of-central-directory record");
        return result;
    }

    const quint16 declaredEntries = readLe16(tail, eocdPos + 10);
    const quint32 directorySize = readLe32(tail, eocdPos + 12);
    const quint32 directoryOffset = readLe32(tail, eocdPos + 16);
    const quint16 commentLength = readLe16(tail, eocdPos + 20);

    if (eocdPos + kEocdSize + commentLength != tail.size()) {
        result.error = QStringLiteral("truncated or inconsistent ZIP comment");
        return result;
    }
    if (declaredEntries == 0xFFFF || directorySize == 0xFFFFFFFF
        || directoryOffset == 0xFFFFFFFF) {
        result.error = QStringLiteral("ZIP64 archives are not supported");
        return result;
    }
    if (declaredEntries > kMaxEntries) {
        result.error = QStringLiteral("ZIP declares too many entries");
        return result;
    }
    if (static_cast<qint64>(directoryOffset) + static_cast<qint64>(directorySize) > fileSize
        || directorySize > kMaxDirectoryBytes) {
        result.error = QStringLiteral("ZIP central directory is out of bounds");
        return result;
    }

    if (!file.seek(directoryOffset)) {
        result.error = QStringLiteral("cannot read the ZIP central directory");
        return result;
    }
    const QByteArray directory = file.read(directorySize);
    if (directory.size() != static_cast<int>(directorySize)) {
        result.error = QStringLiteral("truncated ZIP central directory");
        return result;
    }

    int pos = 0;
    result.entries.reserve(declaredEntries);
    while (pos + kCentralHeaderSize <= directory.size()) {
        if (readLe32(directory, pos) != kCentralDirectoryHeader) {
            result.error = QStringLiteral("invalid ZIP central directory entry");
            return result;
        }
        const quint16 method = readLe16(directory, pos + 10);
        const quint32 crc = readLe32(directory, pos + 16);
        const quint32 uncompressed = readLe32(directory, pos + 24);
        const int nameLength = readLe16(directory, pos + 28);
        const int extraLength = readLe16(directory, pos + 30);
        const int entryCommentLength = readLe16(directory, pos + 32);
        const int total = kCentralHeaderSize + nameLength + extraLength + entryCommentLength;
        if (nameLength <= 0 || pos + total > directory.size()) {
            result.error = QStringLiteral("truncated ZIP central directory entry");
            return result;
        }

        Entry entry;
        entry.name = QString::fromUtf8(directory.constData() + pos + kCentralHeaderSize, nameLength);
        entry.crc32 = crc;
        entry.uncompressedSize = uncompressed;
        entry.method = method;
        if (entry.name.isEmpty()) {
            result.error = QStringLiteral("ZIP entry with an empty name");
            return result;
        }
        result.entries.push_back(entry);
        pos += total;
    }
    if (pos != directory.size()) {
        result.error = QStringLiteral("trailing bytes in the ZIP central directory");
        return result;
    }
    if (result.entries.size() != declaredEntries) {
        result.error = QStringLiteral("ZIP entry count does not match its directory");
        return result;
    }

    // Canonical content digest: sorted entry metadata. Sorting makes the digest
    // independent of the order the archive happened to be written in.
    QVector<Entry> sorted = result.entries;
    std::sort(sorted.begin(), sorted.end(), [](const Entry &a, const Entry &b) {
        return a.name < b.name;
    });
    QCryptographicHash contentHash(QCryptographicHash::Sha256);
    for (const Entry &entry : sorted) {
        QByteArray line = entry.name.toUtf8();
        line += '\0';
        line += QByteArray::number(entry.method);
        line += '|';
        line += QByteArray::number(entry.uncompressedSize);
        line += '|';
        line += QByteArray::number(entry.crc32, 16);
        line += '\n';
        contentHash.addData(line);
    }
    result.contentDigest = QString::fromLatin1(contentHash.result().toHex());

    if (!file.seek(0)) {
        result.error = QStringLiteral("cannot rewind %1").arg(path);
        return result;
    }
    QCryptographicHash fileHash(QCryptographicHash::Sha256);
    if (!fileHash.addData(&file)) {
        result.error = QStringLiteral("cannot read %1").arg(path);
        return result;
    }
    result.sha256 = QString::fromLatin1(fileHash.result().toHex());
    result.valid = true;
    return result;
}

} // namespace JarFingerprint
