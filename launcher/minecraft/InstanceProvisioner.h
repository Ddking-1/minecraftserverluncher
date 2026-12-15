// SPDX-License-Identifier: GPL-3.0-only
// Project-owned launcher core. Prepares a server instance's launch manifest from
// the official Mojang and Fabric metadata.
#pragma once

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <functional>

class QNetworkAccessManager;

// Fetches the Minecraft version document and the Fabric loader profile, composes
// version.json and records the source choices in provisioning.json. All hashes
// come from the upstream metadata; nothing is invented. The step is idempotent:
// an already prepared instance with the same component versions makes no
// network request.
class InstanceProvisioner : public QObject
{
    Q_OBJECT
public:
    struct Request
    {
        QString serverId;
        QString displayName;
        QString minecraftVersion;
        QString fabricLoaderVersion;
        QString instanceRoot;
    };

    explicit InstanceProvisioner(QNetworkAccessManager *network, QObject *parent = nullptr);
    ~InstanceProvisioner() override;

    // The caller connects to finished/failed before calling start: an already
    // prepared instance emits finished synchronously.
    void start(const Request &request);
    void cancel();

    bool isRunning() const;
    QString serverId() const;

    // True when version.json declares a main class and an asset index, i.e. the
    // launch pipeline has everything it needs.
    static bool isPrepared(const QString &instanceRoot);

signals:
    void finished(const QString &serverId);
    void failed(const QString &serverId, const QString &reason);
    void progress(const QString &serverId, const QString &message);

private:
    void fetch(const QString &url, int limit,
               std::function<void(bool, const QByteArray &, const QString &)> callback);
    void finishWithError(const QString &reason);
    void resolveMissingHashes(const QJsonArray &libraries, int index);
    void writeManifest();

    QNetworkAccessManager *m_network = nullptr;
    Request m_request;
    QJsonArray m_libraries;
    QJsonObject m_manifest;
    QString m_versionUrl;
    QString m_versionSha1;
    quint64 m_generation = 0;
    bool m_running = false;
};
