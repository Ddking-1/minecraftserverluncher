// SPDX-License-Identifier: GPL-3.0-only
#include "InstanceProvisioner.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUrl>

#include <algorithm>

#include "VersionManifestBuilder.h"

namespace {

constexpr int kMetadataLimit = 8 * 1024 * 1024;
constexpr int kHashLimit = 4 * 1024;
constexpr int kMaxMissingHashes = 64;

bool isSha1(const QString &hash)
{
    static const QRegularExpression re(QStringLiteral("^[A-Fa-f0-9]{40}$"));
    return re.match(hash).hasMatch();
}

bool readJson(const QString &path, QJsonObject *object)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QJsonDocument doc = QJsonDocument::fromJson(file.read(kMetadataLimit));
    if (!doc.isObject())
        return false;
    *object = doc.object();
    return true;
}

QString componentVersion(const QJsonObject &manifest, const QString &uid)
{
    for (const QJsonValue &value : manifest.value(QStringLiteral("components")).toArray()) {
        const QJsonObject component = value.toObject();
        if (component.value(QStringLiteral("uid")).toString() == uid)
            return component.value(QStringLiteral("version")).toString();
    }
    return QString();
}

} // namespace

InstanceProvisioner::InstanceProvisioner(QNetworkAccessManager *network, QObject *parent)
    : QObject(parent), m_network(network)
{
}

InstanceProvisioner::~InstanceProvisioner() = default;

bool InstanceProvisioner::isRunning() const
{
    return m_running;
}

QString InstanceProvisioner::serverId() const
{
    return m_request.serverId;
}

bool InstanceProvisioner::isPrepared(const QString &instanceRoot)
{
    QJsonObject manifest;
    if (!readJson(instanceRoot + QStringLiteral("/version.json"), &manifest))
        return false;
    if (manifest.value(QStringLiteral("main_class")).toString().isEmpty())
        return false;
    const QJsonObject assetIndex = manifest.value(QStringLiteral("asset_index")).toObject();
    if (assetIndex.value(QStringLiteral("id")).toString().isEmpty())
        return false;
    return !manifest.value(QStringLiteral("libraries")).toArray().isEmpty();
}

void InstanceProvisioner::cancel()
{
    if (!m_running)
        return;
    ++m_generation;
    m_running = false;
}

void InstanceProvisioner::start(const Request &request)
{
    m_request = request;
    m_manifest = QJsonObject();
    m_libraries = QJsonArray();
    m_versionUrl.clear();
    m_versionSha1.clear();
    ++m_generation;

    if (m_network == nullptr) {
        m_running = false;
        emit failed(m_request.serverId, QStringLiteral("no network manager"));
        return;
    }
    if (m_request.instanceRoot.isEmpty() || !QFileInfo(m_request.instanceRoot).isDir()) {
        m_running = false;
        emit failed(m_request.serverId, QStringLiteral("the instance directory is missing"));
        return;
    }

    const QString versionPath = m_request.instanceRoot + QStringLiteral("/version.json");
    QJsonObject existing;
    if (isPrepared(m_request.instanceRoot) && readJson(versionPath, &existing)) {
        const QString mc = componentVersion(existing, QStringLiteral("net.minecraft"));
        const QString loader =
            componentVersion(existing, QStringLiteral("net.fabricmc.fabric-loader"));
        const bool mcOk = m_request.minecraftVersion.isEmpty()
                          || mc == m_request.minecraftVersion;
        const bool loaderOk = m_request.fabricLoaderVersion.isEmpty()
                              || loader == m_request.fabricLoaderVersion;
        if (mcOk && loaderOk) {
            m_running = false;
            emit finished(m_request.serverId);
            return;
        }
    }

    m_running = true;
    emit progress(m_request.serverId, QStringLiteral("Minecraft meta lekérése…"));

    const quint64 generation = m_generation;
    fetch(QStringLiteral("https://piston-meta.mojang.com/mc/game/version_manifest_v2.json"),
          kMetadataLimit,
          [this, generation](bool ok, const QByteArray &payload, const QString &error) {
              if (generation != m_generation)
                  return;
              if (!ok) {
                  finishWithError(QStringLiteral("Mojang meta nem érhető el: %1").arg(error));
                  return;
              }
              QString reason;
              if (!VersionManifestBuilder::resolveVersionUrl(
                      payload, m_request.minecraftVersion, &m_versionUrl, &m_versionSha1,
                      &reason)) {
                  finishWithError(reason);
                  return;
              }
              emit progress(m_request.serverId, QStringLiteral("Minecraft verzió letöltése…"));
              fetch(m_versionUrl, kMetadataLimit,
                    [this, generation](bool versionOk, const QByteArray &versionPayload,
                                       const QString &versionError) {
                        if (generation != m_generation)
                            return;
                        if (!versionOk) {
                            finishWithError(
                                QStringLiteral("Minecraft verzió letöltése sikertelen: %1")
                                    .arg(versionError));
                            return;
                        }
                        emit progress(m_request.serverId,
                                      QStringLiteral("Fabric profil letöltése…"));
                        const QUrl fabricUrl(
                            QStringLiteral("https://meta.fabricmc.net/v2/versions/loader/%1/%2/profile/json")
                                .arg(QString::fromLatin1(
                                         QUrl::toPercentEncoding(m_request.minecraftVersion)),
                                     QString::fromLatin1(
                                         QUrl::toPercentEncoding(m_request.fabricLoaderVersion))));
                        fetch(fabricUrl.toString(), kMetadataLimit,
                              [this, generation, versionPayload](bool fabricOk,
                                                                 const QByteArray &fabricPayload,
                                                                 const QString &fabricError) {
                                  if (generation != m_generation)
                                      return;
                                  if (!fabricOk) {
                                      finishWithError(
                                          QStringLiteral("Fabric profil letöltése sikertelen: %1")
                                              .arg(fabricError));
                                      return;
                                  }
                                  const VersionManifestBuilder::Result built =
                                      VersionManifestBuilder::build(versionPayload, fabricPayload);
                                  if (!built.ok) {
                                      finishWithError(
                                          QStringLiteral("A verzió összeállítása sikertelen: %1")
                                              .arg(built.error));
                                      return;
                                  }
                                  m_manifest = built.manifest;
                                  m_libraries = m_manifest.value(QStringLiteral("libraries")).toArray();
                                  int missingHashes = 0;
                                  for (const QJsonValue &value : m_libraries) {
                                      if (value.toObject()
                                              .value(QStringLiteral("sha1"))
                                              .toString()
                                              .isEmpty()) {
                                          ++missingHashes;
                                      }
                                  }
                                  if (missingHashes > kMaxMissingHashes) {
                                      finishWithError(QStringLiteral(
                                          "túl sok hiányzó hash a manifesztben"));
                                      return;
                                  }
                                  emit progress(m_request.serverId,
                                                QStringLiteral("Hiányzó hash-ek feloldása…"));
                                  resolveMissingHashes(m_libraries, 0);
                              });
                    });
          });
}

void InstanceProvisioner::fetch(
    const QString &url, int limit,
    std::function<void(bool, const QByteArray &, const QString &)> callback)
{
    if (m_network == nullptr) {
        callback(false, QByteArray(), QStringLiteral("no network manager"));
        return;
    }
    const QUrl target{url};
    // Metadata decides which code runs, so it is fetched over TLS only. A
    // loopback URL stays allowed for the local development backend.
    const QString host = target.host();
    const bool loopback = host == QLatin1String("127.0.0.1")
                          || host == QLatin1String("localhost")
                          || host == QLatin1String("::1");
    if (!target.isValid() || (target.scheme() != QLatin1String("https")
                              && !(target.scheme() == QLatin1String("http") && loopback))) {
        callback(false, QByteArray(), QStringLiteral("nem biztonságos forrás: %1").arg(url));
        return;
    }
    QNetworkRequest request{target};
    request.setTransferTimeout(15000);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("BareLauncher"));
    QNetworkReply *reply = m_network->get(request);
    const quint64 generation = m_generation;
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, generation, limit, callback = std::move(callback)]() {
                reply->deleteLater();
                if (generation != m_generation)
                    return;
                const bool ok = reply->error() == QNetworkReply::NoError;
                const QString error = reply->errorString();
                if (!ok) {
                    callback(false, QByteArray(), error);
                    return;
                }
                const QByteArray payload = reply->read(limit + 1);
                if (payload.size() > limit) {
                    callback(false, QByteArray(),
                             QStringLiteral("a válasz túl nagy (%1 bájt)").arg(payload.size()));
                    return;
                }
                callback(true, payload, QString());
            });
}

void InstanceProvisioner::resolveMissingHashes(const QJsonArray &libraries, int index)
{
    if (index >= libraries.size()) {
        writeManifest();
        return;
    }
    QJsonObject library = libraries.at(index).toObject();
    const QString sha1 = library.value(QStringLiteral("sha1")).toString();
    if (!sha1.isEmpty()) {
        resolveMissingHashes(libraries, index + 1);
        return;
    }

    QString url = library.value(QStringLiteral("url")).toString();
    if (url.isEmpty()) {
        finishWithError(QStringLiteral("hiányzó letöltési URL a manifesztben"));
        return;
    }
    if (!url.endsWith(QLatin1String(".sha1")))
        url += QStringLiteral(".sha1");

    const quint64 generation = m_generation;
    fetch(url, kHashLimit, [this, generation, libraries, index](bool ok,
                                                               const QByteArray &payload,
                                                               const QString &error) {
        if (generation != m_generation)
            return;
        if (!ok) {
            finishWithError(QStringLiteral("hash letöltése sikertelen: %1").arg(error));
            return;
        }
        const QString hash = QString::fromLatin1(payload).trimmed().left(40);
        if (!isSha1(hash)) {
            finishWithError(QStringLiteral("érvénytelen hash a manifesztben"));
            return;
        }
        QJsonArray updated = libraries;
        QJsonObject library = updated.at(index).toObject();
        library.insert(QStringLiteral("sha1"), hash);
        updated[index] = library;
        // writeManifest() validates m_libraries, so the resolved hash must be
        // stored there and not only in the local recursion copy.
        m_libraries = updated;
        resolveMissingHashes(updated, index + 1);
    });
}

void InstanceProvisioner::writeManifest()
{
    const QJsonObject assetIndex = m_manifest.value(QStringLiteral("asset_index")).toObject();
    if (assetIndex.value(QStringLiteral("id")).toString().isEmpty()
        || !isSha1(assetIndex.value(QStringLiteral("sha1")).toString())) {
        finishWithError(QStringLiteral("a manifesztből hiányzik az asset index hash"));
        return;
    }

    for (const QJsonValue &value : m_libraries) {
        const QJsonObject library = value.toObject();
        if (library.value(QStringLiteral("path")).toString().isEmpty()
            || !isSha1(library.value(QStringLiteral("sha1")).toString())) {
            finishWithError(QStringLiteral("hiányos library bejegyzés a manifesztben"));
            return;
        }
    }

    m_manifest.insert(QStringLiteral("libraries"), m_libraries);
    m_manifest.insert(QStringLiteral("provisioned_by"),
                      QStringLiteral("BareLauncher"));

    const QByteArray payload = QJsonDocument(m_manifest).toJson(QJsonDocument::Indented);
    const QString versionPath = m_request.instanceRoot + QStringLiteral("/version.json");
    QSaveFile out(versionPath);
    if (!out.open(QIODevice::WriteOnly) || out.write(payload) != payload.size()
        || !out.commit()) {
        finishWithError(QStringLiteral("a version.json nem írható: %1").arg(versionPath));
        return;
    }

    QJsonObject provisioning;
    provisioning.insert(QStringLiteral("server_id"), m_request.serverId);
    provisioning.insert(QStringLiteral("minecraft"), m_request.minecraftVersion);
    provisioning.insert(QStringLiteral("fabric_loader"), m_request.fabricLoaderVersion);
    provisioning.insert(QStringLiteral("version_manifest_sha1"), m_versionSha1);
    provisioning.insert(QStringLiteral("manifest_id"),
                        m_manifest.value(QStringLiteral("id")).toString());
    provisioning.insert(QStringLiteral("revision"), 1);
    provisioning.insert(QStringLiteral("source"),
                        QJsonObject{{QStringLiteral("minecraft"),
                                     QStringLiteral("https://piston-meta.mojang.com")},
                                      {QStringLiteral("fabric"),
                                       QStringLiteral("https://meta.fabricmc.net")}});
    const QString provisioningPath =
        m_request.instanceRoot + QStringLiteral("/provisioning.json");
    QSaveFile provisioningFile(provisioningPath);
    if (provisioningFile.open(QIODevice::WriteOnly)) {
        provisioningFile.write(QJsonDocument(provisioning).toJson(QJsonDocument::Indented));
        provisioningFile.commit();
    }

    m_running = false;
    emit finished(m_request.serverId);
}

void InstanceProvisioner::finishWithError(const QString &reason)
{
    if (!m_running)
        return;
    ++m_generation;
    m_running = false;
    emit failed(m_request.serverId, reason);
}
