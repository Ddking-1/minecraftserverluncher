// SPDX-License-Identifier: GPL-3.0-only
#include "IntegritySnapshot.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QSet>
#include <algorithm>

#include "JarFingerprint.h"

namespace {

QString capped(const QString &value, int limit)
{
    return value.size() <= limit ? value : value.left(limit);
}

bool contains(const QStringList &list, const QString &key)
{
    return list.contains(key, Qt::CaseInsensitive);
}

} // namespace

namespace IntegritySnapshot {

PermissionPolicy PermissionPolicy::fromJson(const QJsonObject &object)
{
    PermissionPolicy policy;
    for (const QJsonValue &value : object.value(QStringLiteral("tunable")).toArray()) {
        if (value.isString())
            policy.tunable.append(value.toString());
    }
    for (const QJsonValue &value : object.value(QStringLiteral("locked")).toArray()) {
        if (value.isString())
            policy.locked.append(value.toString());
    }
    const QJsonObject bounds = object.value(QStringLiteral("bounded")).toObject();
    for (auto it = bounds.begin(); it != bounds.end(); ++it) {
        const QJsonObject range = it.value().toObject();
        if (!range.contains(QStringLiteral("min")) && !range.contains(QStringLiteral("max")))
            continue;
        Bounds b;
        b.min = range.value(QStringLiteral("min")).toInt(0);
        b.max = range.value(QStringLiteral("max")).toInt(0);
        if (b.max < b.min)
            continue;
        policy.bounds.insert(it.key(), b);
    }
    const QJsonObject expected = object.value(QStringLiteral("expected")).toObject();
    for (auto it = expected.begin(); it != expected.end(); ++it) {
        if (it.value().isString() || it.value().isDouble())
            policy.expected.insert(it.key(), it.value().toVariant().toString());
    }
    return policy;
}

QString digestFor(const QVector<ModState> &mods, const QVector<Finding> &findings)
{
    QVector<ModState> sorted = mods;
    std::sort(sorted.begin(), sorted.end(), [](const ModState &a, const ModState &b) {
        return a.filename < b.filename;
    });
    QVector<Finding> sortedFindings = findings;
    std::sort(sortedFindings.begin(), sortedFindings.end(), [](const Finding &a, const Finding &b) {
        return a.kind == b.kind ? a.detail < b.detail : a.kind < b.kind;
    });

    QCryptographicHash hash(QCryptographicHash::Sha256);
    for (const ModState &mod : sorted) {
        QByteArray line = mod.filename.toUtf8();
        line += '|';
        line += mod.state.toUtf8();
        line += '|';
        line += mod.sha256.toUtf8();
        line += '|';
        line += mod.contentDigest.toUtf8();
        line += '|';
        line += QByteArray::number(mod.size);
        line += '\n';
        hash.addData(line);
    }
    for (const Finding &finding : sortedFindings) {
        QByteArray line = QStringLiteral("!").toUtf8();
        line += finding.kind.toUtf8();
        line += '|';
        line += finding.detail.toUtf8();
        line += '\n';
        hash.addData(line);
    }
    return QString::fromLatin1(hash.result().toHex());
}

Snapshot collect(const QString &instanceId,
                 qint64 revision,
                 const QVector<ModExpectation> &expected,
                 const QString &modsDir,
                 const QString &optionsFile,
                 const PermissionPolicy &policy)
{
    Snapshot snapshot;
    snapshot.instanceId = instanceId;
    snapshot.revision = revision;

    QHash<QString, ModExpectation> expectedByName;
    for (const ModExpectation &mod : expected) {
        if (!mod.filename.isEmpty())
            expectedByName.insert(mod.filename, mod);
    }

    QVector<QFileInfo> files;
    const QDir dir(modsDir);
    if (dir.exists()) {
        const QFileInfoList entries =
            dir.entryInfoList({QStringLiteral("*.jar")}, QDir::Files | QDir::Readable, QDir::Name);
        for (const QFileInfo &info : entries)
            files.append(info);
        std::sort(files.begin(), files.end(), [](const QFileInfo &a, const QFileInfo &b) {
            return a.fileName().compare(b.fileName(), Qt::CaseInsensitive) < 0;
        });
    }

    QSet<QString> seen;
    for (const QFileInfo &info : files) {
        const QString filename = info.fileName();
        seen.insert(filename);

        const JarFingerprint::Result fingerprint = JarFingerprint::compute(info.absoluteFilePath());
        ModState state;
        state.filename = filename;
        state.size = info.size();
        if (!fingerprint.valid) {
            state.state = QStringLiteral("unreadable");
            snapshot.findings.append(
                {QStringLiteral("unreadable_mod"), capped(filename, 128)});
        } else {
            state.sha256 = fingerprint.sha256;
            state.contentDigest = fingerprint.contentDigest;
            state.state = QStringLiteral("ok");
        }

        const auto expectation = expectedByName.constFind(filename);
        if (expectation != expectedByName.constEnd()) {
            if (fingerprint.valid) {
                const ModExpectation &want = expectation.value();
                const bool shaMatches = want.sha256.isEmpty()
                                        || want.sha256.compare(state.sha256,
                                                               Qt::CaseInsensitive) == 0;
                const bool contentMatches =
                    want.contentDigest.isEmpty()
                    || want.contentDigest.compare(state.contentDigest, Qt::CaseInsensitive) == 0;
                if (!shaMatches || !contentMatches) {
                    state.state = QStringLiteral("modified");
                    snapshot.findings.append(
                        {QStringLiteral("modified_mod"), capped(filename, 128)});
                }
            }
        } else if (!expected.isEmpty()) {
            state.state = QStringLiteral("extra");
            snapshot.findings.append({QStringLiteral("extra_mod"), capped(filename, 128)});
        }
        snapshot.mods.append(state);
    }

    if (!expected.isEmpty()) {
        for (const ModExpectation &want : expected) {
            if (seen.contains(want.filename) || want.filename.isEmpty())
                continue;
            ModState state;
            state.filename = want.filename;
            state.state = QStringLiteral("missing");
            state.size = want.size;
            snapshot.mods.append(state);
            if (!want.optional)
                snapshot.findings.append(
                    {QStringLiteral("missing_mod"), capped(want.filename, 128)});
        }
    }

    // Minecraft options.txt: only keys the server policy mentions are observed.
    QFile options(optionsFile);
    if (!optionsFile.isEmpty() && options.open(QIODevice::ReadOnly)) {
        int lines = 0;
        int observed = 0;
        while (!options.atEnd() && lines < 4096 && observed < 64) {
            const QString line = QString::fromUtf8(options.readLine()).trimmed();
            ++lines;
            if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
                continue;
            const int colon = line.indexOf(QLatin1Char(':'));
            if (colon <= 0)
                continue;
            const QString key = line.left(colon).trimmed();
            const QString value = line.mid(colon + 1).trimmed();
            if (key.isEmpty())
                continue;

            QString klass;
            if (contains(policy.locked, key)) {
                klass = QStringLiteral("locked");
                const auto want = policy.expected.constFind(key);
                if (want != policy.expected.constEnd() && want.value() != value) {
                    snapshot.findings.append(
                        {QStringLiteral("locked_setting"),
                         capped(key + QLatin1Char('=') + value, 256)});
                }
            } else if (policy.bounds.contains(key)) {
                const Bounds bounds = policy.bounds.value(key);
                bool numeric = false;
                const int number = value.toInt(&numeric);
                if (numeric && (number < bounds.min || number > bounds.max)) {
                    klass = QStringLiteral("bounded_violation");
                    snapshot.findings.append(
                        {QStringLiteral("setting_out_of_range"),
                         capped(QStringLiteral("%1=%2 (max %3)")
                                    .arg(key, value)
                                    .arg(bounds.max),
                                256)});
                } else {
                    klass = QStringLiteral("tunable");
                }
            } else if (contains(policy.tunable, key)) {
                klass = QStringLiteral("tunable");
            } else {
                continue;
            }

            snapshot.settings.append({key, capped(value, 64), klass});
            ++observed;
        }
    }

    snapshot.snapshotDigest = digestFor(snapshot.mods, snapshot.findings);
    return snapshot;
}

QJsonObject Snapshot::toJson() const
{
    QJsonArray modArray;
    for (int i = 0; i < mods.size() && i < 256; ++i) {
        const ModState &mod = mods.at(i);
        modArray.append(QJsonObject{{QStringLiteral("filename"), capped(mod.filename, 128)},
                                    {QStringLiteral("sha256"), mod.sha256},
                                    {QStringLiteral("content_digest"), mod.contentDigest},
                                    {QStringLiteral("size"), mod.size},
                                    {QStringLiteral("state"), mod.state}});
    }
    QJsonArray settingArray;
    for (int i = 0; i < settings.size() && i < 64; ++i) {
        const SettingObservation &setting = settings.at(i);
        settingArray.append(QJsonObject{{QStringLiteral("key"), capped(setting.key, 64)},
                                        {QStringLiteral("value"), capped(setting.value, 64)},
                                        {QStringLiteral("class"), setting.klass}});
    }
    QJsonArray findingArray;
    for (int i = 0; i < findings.size() && i < 32; ++i) {
        const Finding &finding = findings.at(i);
        findingArray.append(QJsonObject{{QStringLiteral("kind"), capped(finding.kind, 64)},
                                        {QStringLiteral("detail"), capped(finding.detail, 256)}});
    }

    QJsonObject object;
    object.insert(QStringLiteral("instance_id"), instanceId);
    object.insert(QStringLiteral("revision"), revision);
    object.insert(QStringLiteral("reporter"), reporter);
    object.insert(QStringLiteral("snapshot_digest"), snapshotDigest);
    object.insert(QStringLiteral("mods"), modArray);
    object.insert(QStringLiteral("settings"), settingArray);
    object.insert(QStringLiteral("findings"), findingArray);
    object.insert(QStringLiteral("observed_at"), QDateTime::currentMSecsSinceEpoch());
    return object;
}

} // namespace IntegritySnapshot
