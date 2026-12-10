// SPDX-License-Identifier: GPL-3.0-only
// Project-owned launcher core. Builds the integrity snapshot that is compared
// with the server's signed instance descriptor.
#pragma once

#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace IntegritySnapshot {

struct ModExpectation
{
    QString filename;
    QString sha256;
    QString contentDigest;
    qint64 size = 0;
    bool optional = false;
};

struct Bounds
{
    int min = 0;
    int max = 0;
};

// Server-provided permission table. Everything is data: a policy change does
// not need a new launcher binary.
struct PermissionPolicy
{
    QStringList tunable;
    QStringList locked;
    QHash<QString, Bounds> bounds;
    QHash<QString, QString> expected; // locked key -> accepted value

    static PermissionPolicy fromJson(const QJsonObject &object);
};

struct ModState
{
    QString filename;
    QString sha256;
    QString contentDigest;
    qint64 size = 0;
    QString state; // ok | modified | missing | extra | unreadable
};

struct SettingObservation
{
    QString key;
    QString value;
    QString klass; // tunable | bounded_violation | locked
};

struct Finding
{
    QString kind;
    QString detail;
};

struct Snapshot
{
    QString instanceId;
    qint64 revision = 0;
    QString reporter = QStringLiteral("launcher");
    QVector<ModState> mods;
    QVector<SettingObservation> settings;
    QVector<Finding> findings;
    QString snapshotDigest;

    QJsonObject toJson() const;
};

// Scans modsDir (*.jar), compares every file with the descriptor expectations
// and classifies the selected Minecraft options. findings are deterministic so
// the same disk state always produces the same snapshot digest.
Snapshot collect(const QString &instanceId,
                 qint64 revision,
                 const QVector<ModExpectation> &expected,
                 const QString &modsDir,
                 const QString &optionsFile,
                 const PermissionPolicy &policy);

// Exposed for tests: the canonical digest of a mod set and its findings.
QString digestFor(const QVector<ModState> &mods, const QVector<Finding> &findings);

} // namespace IntegritySnapshot
