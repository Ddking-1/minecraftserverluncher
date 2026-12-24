// SPDX-License-Identifier: GPL-3.0-only
// Project-owned launcher core. Keeps the client side of a server instance
// (mods, configs and other files under .minecraft) in sync with the backend's
// manifest. Files are SHA-256 verified before they replace the local copy, and
// files removed from the manifest are deleted only when the previous manifest
// listed them.
#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <functional>

class QNetworkAccessManager;

class InstanceContentSync : public QObject
{
    Q_OBJECT
public:
    struct Request
    {
        QString serverId;
        // Backend origin without a trailing slash, e.g. https://mc.example.com
        QString backendUrl;
        QString instanceRoot;
    };

    explicit InstanceContentSync(QNetworkAccessManager *network, QObject *parent = nullptr);
    ~InstanceContentSync() override;

    // The caller connects to finished/failed before calling start.
    void start(const Request &request);
    void cancel();

    bool isRunning() const;
    QString serverId() const;

    // Parses a manifest payload. Returns the validated path -> sha256 map, or
    // an empty map with a reason in error.
    static QJsonObject parseManifest(const QByteArray &payload, const QString &backendUrl,
                                     QString *error);

    // Name of the file that records which files this launcher owns.
    static QString recordPath(const QString &instanceRoot);

    // Default options for a fresh instance: options.txt is intentionally never
    // part of the manifest (options, saves and screenshots are local player
    // files), so when it is missing the launcher writes a minimal one with FOV
    // 95 and GUI scale 3. An existing file is never touched: the player's
    // in-game choices always win.
    static bool writeDefaultOptionsIfMissing(const QString &gameRoot);

signals:
    void finished(const QString &serverId);
    void failed(const QString &serverId, const QString &reason);
    void progress(const QString &serverId, const QString &message);

private:
    void finishWithError(const QString &reason);
    void downloadMissing(const QList<QPair<QString, QJsonObject>> &pending);
    void applyDeletionsAndFinish();
    bool writeRecord();

    QNetworkAccessManager *m_network = nullptr;
    Request m_request;
    QJsonObject m_previous;
    QJsonObject m_target;
    QList<QPair<QString, QJsonObject>> m_pending;
    QString m_firstError;
    quint64 m_generation = 0;
    bool m_running = false;
};
