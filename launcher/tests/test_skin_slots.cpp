// SPDX-License-Identifier: GPL-3.0-only
// The local five-slot skin shelf (docs/LAUNCHER_GUI_PLAN.md package B): only
// validated 64x64/64x32 PNGs are stored, SHA-256 dedupes, the index is newest
// first and never grows past five entries. The store is Core-only, so these
// tests use synthetic PNG headers instead of decoded images.
#include <QtTest>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include "core/SkinSlotStore.h"

namespace {

// A minimal PNG header: signature + IHDR length/type + width/height. The store
// only reads the header, so the bytes after it are arbitrary. `variant` makes
// otherwise identical skins hash differently.
QByteArray pngBytes(int width, int height, int variant = 0)
{
    QByteArray data;
    data.append(QByteArray::fromHex("89504e470d0a1a0a"));
    data.append(QByteArray::fromHex("0000000d"));
    data.append(QByteArrayLiteral("IHDR"));
    for (const int word : {width, height}) {
        data.append(static_cast<char>((word >> 24) & 0xFF));
        data.append(static_cast<char>((word >> 16) & 0xFF));
        data.append(static_cast<char>((word >> 8) & 0xFF));
        data.append(static_cast<char>(word & 0xFF));
    }
    data.append(QByteArray(16 + variant, '\0'));
    return data;
}

} // namespace

class TestSkinSlots : public QObject
{
    Q_OBJECT

private slots:
    void validateAcceptsBothSkinSizes();
    void validateRejectsBrokenAndOversizedInput();
    void addStoresAndReloadsNewestFirst();
    void addDedupesAndMovesTheHashToTheFront();
    void addEvictsTheOldestEntryAndFile();
    void invalidInputLeavesTheIndexUntouched();
};

void TestSkinSlots::validateAcceptsBothSkinSizes()
{
    QString error;
    QVERIFY2(SkinSlotStore::validate(pngBytes(64, 64), &error), qPrintable(error));
    QVERIFY(error.isEmpty());
    QVERIFY(SkinSlotStore::validate(pngBytes(64, 32)));}

void TestSkinSlots::validateRejectsBrokenAndOversizedInput()
{
    QVERIFY(!SkinSlotStore::validate(QByteArray()));
    QVERIFY(!SkinSlotStore::validate(QByteArrayLiteral("not a png at all")));

    QByteArray wrongChunk = pngBytes(64, 64);
    wrongChunk.replace(12, 4, QByteArrayLiteral("IDAT"));
    QVERIFY(!SkinSlotStore::validate(wrongChunk));

    QVERIFY(!SkinSlotStore::validate(pngBytes(32, 32)));
    QVERIFY(!SkinSlotStore::validate(pngBytes(64, 128)));

    QByteArray oversized = pngBytes(64, 64);
    oversized.append(QByteArray(SkinSlotStore::kMaxBytes, '\0'));
    QVERIFY(oversized.size() > SkinSlotStore::kMaxBytes);
    QString error;
    QVERIFY(!SkinSlotStore::validate(oversized, &error));
    QVERIFY(!error.isEmpty());
}

void TestSkinSlots::addStoresAndReloadsNewestFirst()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString root = dir.path() + QStringLiteral("/skins");

    SkinSlotStore::Slot first;
    SkinSlotStore::Slot second;
    QString error;
    QVERIFY2(SkinSlotStore::add(root, pngBytes(64, 64, 0), &first, &error), qPrintable(error));
    QVERIFY2(SkinSlotStore::add(root, pngBytes(64, 64, 1), &second), qPrintable(error));
    QVERIFY(first.path != second.path);
    QVERIFY(QFile::exists(first.path));
    QVERIFY(QFile::exists(second.path));
    QVERIFY(QFile::exists(root + QStringLiteral("/index.json")));

    // A fresh read (the next app start) keeps the stored order: newest first.
    const QList<SkinSlotStore::Slot> listed = SkinSlotStore::list(root);
    QCOMPARE(listed.size(), 2);
    QCOMPARE(listed.at(0).sha256, second.sha256);
    QCOMPARE(listed.at(1).sha256, first.sha256);

    // The index is plain JSON next to the files, never in the app data root.
    QCOMPARE(QFileInfo(first.path).absolutePath(), QDir::cleanPath(root));
}

void TestSkinSlots::addDedupesAndMovesTheHashToTheFront()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString root = dir.path() + QStringLiteral("/skins");

    SkinSlotStore::Slot a;
    SkinSlotStore::Slot b;
    QVERIFY(SkinSlotStore::add(root, pngBytes(64, 64, 0), &a));
    QVERIFY(SkinSlotStore::add(root, pngBytes(64, 64, 1), &b));
    QCOMPARE(SkinSlotStore::list(root).size(), 2);

    // The same bytes again are not a new slot; they move to the front.
    SkinSlotStore::Slot again;
    QVERIFY(SkinSlotStore::add(root, pngBytes(64, 64, 0), &again));
    QCOMPARE(again.sha256, a.sha256);
    const QList<SkinSlotStore::Slot> listed = SkinSlotStore::list(root);
    QCOMPARE(listed.size(), 2);
    QCOMPARE(listed.at(0).sha256, a.sha256);
    QCOMPARE(listed.at(1).sha256, b.sha256);
}

void TestSkinSlots::addEvictsTheOldestEntryAndFile()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString root = dir.path() + QStringLiteral("/skins");

    QList<SkinSlotStore::Slot> stored;
    for (int i = 0; i <= SkinSlotStore::kMaxSlots; ++i) {
        SkinSlotStore::Slot slot;
        QVERIFY2(SkinSlotStore::add(root, pngBytes(64, 64, i), &slot), "add failed");
        stored.append(slot);
    }

    const QList<SkinSlotStore::Slot> listed = SkinSlotStore::list(root);
    QCOMPARE(listed.size(), SkinSlotStore::kMaxSlots);
    QCOMPARE(listed.first().sha256, stored.last().sha256);

    // The evicted file is gone, the kept ones stay.
    QVERIFY(!QFile::exists(stored.first().path));
    QVERIFY(QFile::exists(stored.at(1).path));
    QVERIFY(QFile::exists(stored.last().path));
}

void TestSkinSlots::invalidInputLeavesTheIndexUntouched()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString root = dir.path() + QStringLiteral("/skins");

    SkinSlotStore::Slot kept;
    QVERIFY(SkinSlotStore::add(root, pngBytes(64, 64), &kept));
    QFile index(root + QStringLiteral("/index.json"));
    QVERIFY(index.open(QIODevice::ReadOnly));
    const QByteArray before = index.readAll();
    index.close();

    QString error;
    SkinSlotStore::Slot reject;
    QVERIFY(!SkinSlotStore::add(root, QByteArrayLiteral("broken"), &reject, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!SkinSlotStore::add(root, pngBytes(32, 64), &reject, &error));

    QVERIFY(index.open(QIODevice::ReadOnly));
    QCOMPARE(index.readAll(), before);
    index.close();
    QCOMPARE(SkinSlotStore::list(root).size(), 1);
}

QTEST_GUILESS_MAIN(TestSkinSlots)
#include "test_skin_slots.moc"
