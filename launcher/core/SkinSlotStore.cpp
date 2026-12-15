// SPDX-License-Identifier: GPL-3.0-only
#include "SkinSlotStore.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSaveFile>

namespace SkinSlotStore {
namespace {

QString indexFilePath(const QString &dir)
{
    return dir + QStringLiteral("/index.json");
}

// A hash from the index becomes a file name, so only a real SHA-256 hex string
// is accepted. A hand-edited index cannot point outside the slot directory.
bool isHashName(const QString &value)
{
    if (value.size() != 64)
        return false;
    for (const QChar c : value) {
        const bool hex = (c >= QLatin1Char('0') && c <= QLatin1Char('9'))
                         || (c >= QLatin1Char('a') && c <= QLatin1Char('f'));
        if (!hex)
            return false;
    }
    return true;
}

quint32 readBigEndian32(const QByteArray &data, int offset)
{
    return (static_cast<quint32>(static_cast<unsigned char>(data.at(offset))) << 24)
           | (static_cast<quint32>(static_cast<unsigned char>(data.at(offset + 1))) << 16)
           | (static_cast<quint32>(static_cast<unsigned char>(data.at(offset + 2))) << 8)
           | static_cast<quint32>(static_cast<unsigned char>(data.at(offset + 3)));
}

bool hasPngSignature(const QByteArray &data)
{
    if (data.size() < 8)
        return false;
    return static_cast<unsigned char>(data.at(0)) == 0x89U && data.at(1) == 'P'
           && data.at(2) == 'N' && data.at(3) == 'G'
           && static_cast<unsigned char>(data.at(4)) == 0x0DU
           && static_cast<unsigned char>(data.at(5)) == 0x0AU
           && static_cast<unsigned char>(data.at(6)) == 0x1AU
           && static_cast<unsigned char>(data.at(7)) == 0x0AU;
}

bool writeAtomically(const QString &path, const QByteArray &data)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    if (file.write(data) != data.size())
        return false;
    return file.commit();
}

QByteArray hashOf(const QByteArray &data)
{
    return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex();
}

// The stored order, filtered down to hashes that still have a file on disk.
QList<Slot> readIndex(const QString &dir)
{
    QList<Slot> result;
    QFile file(indexFilePath(dir));
    if (!file.open(QIODevice::ReadOnly))
        return result;

    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject())
        return result;

    const QJsonArray entries = doc.object().value(QStringLiteral("slots")).toArray();
    for (const QJsonValue &value : entries) {
        const QString sha = value.toObject().value(QStringLiteral("sha256")).toString();
        if (!isHashName(sha))
            continue;
        const QString path = dir + QLatin1Char('/') + sha + QStringLiteral(".png");
        if (!QFileInfo::exists(path))
            continue;
        result.append(Slot{path, sha});
        if (result.size() == kMaxSlots)
            break;
    }
    return result;
}

bool writeIndex(const QString &dir, const QList<Slot> &entries)
{
    QJsonArray array;
    for (const Slot &slot : entries) {
        QJsonObject entry;
        entry.insert(QStringLiteral("sha256"), slot.sha256);
        array.append(entry);
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("slots"), array);
    return writeAtomically(indexFilePath(dir),
                           QJsonDocument(root).toJson(QJsonDocument::Indented));
}

bool fileHasHash(const QString &path, const QByteArray &hash)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    QCryptographicHash hasher(QCryptographicHash::Sha256);
    hasher.addData(&file);
    return hasher.result().toHex() == hash;
}

} // namespace

bool validate(const QByteArray &png, QString *error)
{
    if (!hasPngSignature(png)) {
        if (error)
            *error = QStringLiteral("not a PNG file");
        return false;
    }
    if (png.size() > kMaxBytes) {
        if (error)
            *error = QStringLiteral("skin file is too large");
        return false;
    }
    // 8 signature + 4 length + 4 type + 13 IHDR payload: the first chunk must
    // be IHDR, and its width/height are the two big-endian words at 16 and 20.
    if (png.size() < 24 || png.mid(12, 4) != QByteArrayLiteral("IHDR")) {
        if (error)
            *error = QStringLiteral("invalid PNG header");
        return false;
    }
    const quint32 width = readBigEndian32(png, 16);
    const quint32 height = readBigEndian32(png, 20);
    if (!((width == 64 && height == 64) || (width == 64 && height == 32))) {
        if (error)
            *error = QStringLiteral("skin must be 64x64 or 64x32");
        return false;
    }
    return true;
}

QList<Slot> list(const QString &dir)
{
    if (dir.isEmpty())
        return {};
    return readIndex(dir);
}

bool add(const QString &dir, const QByteArray &png, Slot *stored, QString *error)
{
    if (dir.isEmpty()) {
        if (error)
            *error = QStringLiteral("no slot directory");
        return false;
    }
    if (!validate(png, error))
        return false;

    if (!QDir().mkpath(dir)) {
        if (error)
            *error = QStringLiteral("could not create the slot directory");
        return false;
    }

    const QByteArray hash = hashOf(png);
    const QString sha = QString::fromLatin1(hash);
    const QString path = dir + QLatin1Char('/') + sha + QStringLiteral(".png");

    // The PNG is written before the index: a crash in between leaves an
    // orphan file, never an index entry that points at nothing.
    if (!QFileInfo::exists(path) || !fileHasHash(path, hash)) {
        if (!writeAtomically(path, png)) {
            if (error)
                *error = QStringLiteral("could not write the skin file");
            return false;
        }
    }

    const QList<Slot> previous = readIndex(dir);
    QList<Slot> next;
    next.append(Slot{path, sha});
    for (const Slot &slot : previous) {
        if (slot.sha256 == sha || next.size() >= kMaxSlots)
            continue;
        next.append(slot);
    }

    if (!writeIndex(dir, next)) {
        if (error)
            *error = QStringLiteral("could not write the slot index");
        return false;
    }
    // Only after the new index is durable: slots that fell off the end lose
    // their file. A crash before this point leaves an orphan, not a gap.
    for (const Slot &slot : previous) {
        bool kept = false;
        for (const Slot &candidate : next) {
            if (candidate.sha256 == slot.sha256) {
                kept = true;
                break;
            }
        }
        if (!kept)
            (void)QFile::remove(slot.path);
    }
    if (stored != nullptr)
        *stored = Slot{path, sha};
    return true;
}

} // namespace SkinSlotStore
