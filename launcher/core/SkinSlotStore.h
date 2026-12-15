// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

// A five-entry local skin shelf for the hub's skin editor (design 7.2.5).
//
// The slots are a cache, not the source of truth: the backend owns the active
// skin, and choosing a slot re-uploads that PNG. Files are content-addressed
// (`<sha256>.png`) so the same skin never appears twice, and the ordering lives
// in `index.json`, newest first. Both the PNG and the index are written
// atomically (QSaveFile), and invalid input never touches the index.
namespace SkinSlotStore {

constexpr int kMaxSlots = 5;
constexpr int kMaxBytes = 100 * 1024;

struct Slot
{
    QString path;
    QString sha256;
};

// Slots newest first. Missing files are dropped from the result; the index is
// left to the next write to reconcile.
[[nodiscard]] QList<Slot> list(const QString &dir);

// Validate and store one PNG. Returns false and sets *error on invalid input or
// a failed write, and leaves the index untouched in that case. An already
// cached hash is moved to the front instead of being stored twice. Beyond
// kMaxSlots the oldest entries (and their files) are removed.
[[nodiscard]] bool add(const QString &dir, const QByteArray &png, Slot *stored = nullptr,
                       QString *error = nullptr);

// The validation gate on its own, so the overlay can refuse a file before any
// network call. Checks the PNG signature, the size limit and the dimensions in
// the IHDR header (64x64 or the legacy 64x32) — the same numbers a decoder
// reads, without needing QtGui in the core store.
[[nodiscard]] bool validate(const QByteArray &png, QString *error = nullptr);

} // namespace SkinSlotStore
