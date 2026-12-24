// SPDX-License-Identifier: GPL-3.0-only
#include "ResolveAssets.h"

#include <QCryptographicHash>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QUrl>

#include <functional>

#include "minecraft/MinecraftInstance.h"

namespace {

constexpr int kDownloadRetries = 3;
// 1.20.1 alone lists 3600 asset objects (~600 MB). Downloading them one by
// one with a fresh TLS connection each took many minutes; a small parallel
// pool over one shared QNetworkAccessManager (kept-alive connections) keeps
// the connection busy and finishes in a fraction of the time.
constexpr int kAssetWorkers = 8;
constexpr int kAssetTimeoutMs = 20000;

bool isSha1(const QString &hash)
{
    static const QRegularExpression re(QStringLiteral("^[A-Fa-f0-9]{40}$"));
    return re.match(hash).hasMatch();
}

QString sha1File(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return QString();
    QCryptographicHash hash(QCryptographicHash::Sha1);
    if (!hash.addData(&file))
        return QString();
    return QString::fromLatin1(hash.result().toHex());
}

bool fetchUrl(QNetworkAccessManager &manager, const QUrl &url, QByteArray &out, QString &error)
{
    if (!url.isValid()) {
        error = QStringLiteral("invalid url");
        return false;
    }
    if (url.isLocalFile()) {
        QFile f(url.toLocalFile());
        if (!f.open(QIODevice::ReadOnly)) {
            error = QStringLiteral("cannot open local file: %1").arg(url.toString());
            return false;
        }
        out = f.readAll();
        return true;
    }

    QNetworkRequest req(url);
    QNetworkReply *reply = manager.get(req);
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    if (!reply->isFinished())
        loop.exec();

    if (reply->error() != QNetworkReply::NoError) {
        error = reply->errorString();
        reply->deleteLater();
        return false;
    }
    out = reply->readAll();
    reply->deleteLater();
    return true;
}

bool fetchWithRetry(QNetworkAccessManager &manager, const QUrl &url, QByteArray &out,
                    QString &error)
{
    QString lastError;
    for (int attempt = 0; attempt < kDownloadRetries; ++attempt) {
        if (fetchUrl(manager, url, out, lastError))
            return true;
    }
    error = lastError;
    return false;
}

QUrl objectUrl(const QUrl &base, const QString &hash)
{
    const QString rel = QStringLiteral("%1/%2").arg(hash.left(2), hash);
    QUrl u(base);
    QString path = u.path();
    if (!path.endsWith(QLatin1Char('/')))
        path += QLatin1Char('/');
    path += rel;
    u.setPath(path);
    return u;
}

struct AssetJob
{
    QString name;
    QString hash;
    QString url;
    QString dest;
    int attempts = 0;
};

// Downloads all jobs with a bounded worker pool and returns an empty string on
// success or the first error message. Every payload is SHA-1 verified before
// the atomic write; a hash mismatch is never retried.
QString downloadAssetsParallel(const QList<AssetJob> &jobs,
                               const std::function<void(int done, int total)> &onProgress)
{
    if (jobs.isEmpty())
        return QString();

    QNetworkAccessManager nam;
    nam.setTransferTimeout(kAssetTimeoutMs);

    QList<AssetJob> pending = jobs;
    const int total = pending.size();
    int done = 0;
    int active = 0;
    bool failed = false;
    QString firstError;
    QSet<QNetworkReply *> replies;
    QEventLoop loop;

    const auto abortOthers = [&]() {
        const QList<QNetworkReply *> open = replies.values();
        for (QNetworkReply *r : open)
            r->abort();
        if (active == 0)
            loop.quit();
    };

    std::function<void()> pump = [&]() {
        while (!failed && active < kAssetWorkers && !pending.isEmpty()) {
            AssetJob job = pending.takeFirst();
            ++active;
            QNetworkRequest req{QUrl(job.url)};
            req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                             QNetworkRequest::NoLessSafeRedirectPolicy);
            QNetworkReply *reply = nam.get(req);
            replies.insert(reply);
            QObject::connect(reply, &QNetworkReply::finished, &loop,
                             [&, reply, job]() {
                                 replies.remove(reply);
                                 reply->deleteLater();
                                 --active;
                                 if (failed) {
                                     if (active == 0)
                                         loop.quit();
                                     return;
                                 }
                                 const QNetworkReply::NetworkError err = reply->error();
                                 const int status = reply->attribute(
                                                         QNetworkRequest::HttpStatusCodeAttribute)
                                                         .toInt();
                                 if (err != QNetworkReply::NoError || status < 200
                                     || status >= 300) {
                                     // Transport errors and server-side statuses are
                                     // transient; an HTTP 4xx is a permanent refusal.
                                     const bool transient =
                                         err != QNetworkReply::NoError
                                             ? status == 0
                                             : (status >= 500 || status == 429);
                                     if (transient && job.attempts + 1 < kDownloadRetries) {
                                         AssetJob retry = job;
                                         ++retry.attempts;
                                         pending.append(retry);
                                         pump();
                                         return;
                                     }
                                     failed = true;
                                     firstError = err != QNetworkReply::NoError
                                                      ? QStringLiteral("%1: %2")
                                                            .arg(job.name, reply->errorString())
                                                      : QStringLiteral("%1: HTTP %2")
                                                            .arg(job.name)
                                                            .arg(status);
                                     abortOthers();
                                     return;
                                 }
                                 const QByteArray payload = reply->readAll();
                                 const QString payloadHash = QString::fromLatin1(
                                     QCryptographicHash::hash(payload,
                                                              QCryptographicHash::Sha1)
                                         .toHex());
                                 if (payloadHash.compare(job.hash, Qt::CaseInsensitive) != 0) {
                                     failed = true;
                                     firstError =
                                         QStringLiteral("asset hash mismatch for %1").arg(job.name);
                                     abortOthers();
                                     return;
                                 }
                                 if (!QDir().mkpath(QFileInfo(job.dest).absolutePath())) {
                                     failed = true;
                                     firstError =
                                         QStringLiteral("could not create asset parent path");
                                     abortOthers();
                                     return;
                                 }
                                 QSaveFile out(job.dest);
                                 if (!out.open(QIODevice::WriteOnly)
                                     || out.write(payload) != payload.size()
                                     || !out.commit()) {
                                     failed = true;
                                     firstError = QStringLiteral("failed to write asset %1")
                                                      .arg(job.name);
                                     abortOthers();
                                     return;
                                 }
                                 ++done;
                                 if (onProgress)
                                     onProgress(done, total);
                                 pump();
                             });
        }
        if (!failed && active == 0 && pending.isEmpty())
            loop.quit();
    };

    pump();
    if (active > 0)
        loop.exec();
    return failed ? firstError : QString();
}

} // namespace

ResolveAssets::ResolveAssets(LaunchTask *parent, MinecraftInstance *instance)
    : LaunchStep(parent), m_instance(instance)
{
}

void ResolveAssets::executeTask()
{
    if (!m_instance) {
        emit failed(QStringLiteral("no instance for asset resolution"));
        return;
    }
    const QString assetsDir = m_instance->assetsDir();
    if (!QDir().mkpath(assetsDir)) {
        emit failed(QStringLiteral("could not create asset directory: %1").arg(assetsDir));
        return;
    }
    const QString metadataPath = m_instance->instanceRoot() + QStringLiteral("/version.json");
    QFile metadataFile(metadataPath);
    if (!metadataFile.open(QIODevice::ReadOnly)) {
        emit failed(QStringLiteral("missing asset metadata: %1").arg(metadataPath));
        return;
    }

    QJsonParseError parseErr{};
    const QJsonDocument metadataDoc = QJsonDocument::fromJson(metadataFile.readAll(), &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !metadataDoc.isObject()) {
        emit failed(QStringLiteral("invalid asset metadata JSON: %1").arg(metadataPath));
        return;
    }

    const QJsonObject assetIndexMeta = metadataDoc.object().value(QStringLiteral("asset_index")).toObject();
    const QString indexId = assetIndexMeta.value(QStringLiteral("id")).toString();
    const QString indexSha1 = assetIndexMeta.value(QStringLiteral("sha1")).toString();
    const QUrl indexUrl(assetIndexMeta.value(QStringLiteral("url")).toString());
    const QString baseUrlString =
        assetIndexMeta.value(QStringLiteral("objects_base_url"))
            .toString(QStringLiteral("https://resources.download.minecraft.net"));
    const QUrl objectsBase(baseUrlString);

    if (indexId.isEmpty() || !isSha1(indexSha1) || !indexUrl.isValid() || indexUrl.isEmpty()
        || !objectsBase.isValid() || objectsBase.isEmpty()) {
        emit failed(QStringLiteral("asset metadata missing required fields"));
        return;
    }

    const QString indexesDir = QDir(assetsDir).filePath(QStringLiteral("indexes"));
    const QString objectsDir = QDir(assetsDir).filePath(QStringLiteral("objects"));
    if (!QDir().mkpath(indexesDir) || !QDir().mkpath(objectsDir)) {
        emit failed(QStringLiteral("could not create asset subdirectories"));
        return;
    }

    emit progress(QStringLiteral("Játékfájlok ellenőrzése…"), -1);

    QNetworkAccessManager metadataNetwork;
    metadataNetwork.setTransferTimeout(kAssetTimeoutMs);

    QByteArray indexPayload;
    QString fetchError;
    if (!fetchWithRetry(metadataNetwork, indexUrl, indexPayload, fetchError)) {
        emit failed(QStringLiteral("asset index download failed: %1").arg(fetchError));
        return;
    }
    const QString downloadedIndexHash = QString::fromLatin1(
        QCryptographicHash::hash(indexPayload, QCryptographicHash::Sha1).toHex());
    if (downloadedIndexHash.compare(indexSha1, Qt::CaseInsensitive) != 0) {
        emit failed(QStringLiteral("asset index hash mismatch"));
        return;
    }

    const QString indexDst = QDir(indexesDir).filePath(indexId + QStringLiteral(".json"));
    QSaveFile outIndex(indexDst);
    if (!outIndex.open(QIODevice::WriteOnly)
        || outIndex.write(indexPayload) != indexPayload.size()
        || !outIndex.commit()) {
        emit failed(QStringLiteral("failed to write asset index: %1").arg(indexDst));
        return;
    }

    QJsonParseError indexParseErr{};
    const QJsonDocument indexDoc = QJsonDocument::fromJson(indexPayload, &indexParseErr);
    if (indexParseErr.error != QJsonParseError::NoError || !indexDoc.isObject()) {
        emit failed(QStringLiteral("asset index JSON invalid"));
        return;
    }
    const QJsonObject objects =
        indexDoc.object().value(QStringLiteral("objects")).toObject();

    int downloaded = 0;
    QList<AssetJob> jobs;
    for (auto it = objects.begin(); it != objects.end(); ++it) {
        const QJsonObject obj = it.value().toObject();
        const QString hash = obj.value(QStringLiteral("hash")).toString();
        if (!isSha1(hash)) {
            emit failed(QStringLiteral("invalid asset hash for %1").arg(it.key()));
            return;
        }

        const QString rel = QStringLiteral("%1/%2").arg(hash.left(2), hash);
        const QString dst = QDir(objectsDir).filePath(rel);
        if (QFileInfo::exists(dst) && sha1File(dst).compare(hash, Qt::CaseInsensitive) == 0)
            continue;

        const QUrl url = objectUrl(objectsBase, hash);
        if (url.isLocalFile()) {
            // Local development / tests: no network round-trip to schedule.
            if (!QDir().mkpath(QFileInfo(dst).absolutePath())) {
                emit failed(QStringLiteral("could not create asset parent path"));
                return;
            }
            QByteArray payload;
            QString assetFetchError;
            if (!fetchWithRetry(metadataNetwork, url, payload, assetFetchError)) {
                emit failed(QStringLiteral("asset download failed for %1: %2")
                                .arg(it.key(), assetFetchError));
                return;
            }
            const QString payloadHash = QString::fromLatin1(
                QCryptographicHash::hash(payload, QCryptographicHash::Sha1).toHex());
            if (payloadHash.compare(hash, Qt::CaseInsensitive) != 0) {
                emit failed(QStringLiteral("asset hash mismatch for %1").arg(it.key()));
                return;
            }
            QSaveFile out(dst);
            if (!out.open(QIODevice::WriteOnly) || out.write(payload) != payload.size()
                || !out.commit()) {
                emit failed(QStringLiteral("failed to write asset %1").arg(it.key()));
                return;
            }
            downloaded++;
            continue;
        }
        jobs.append({it.key(), hash, url.toString(), dst, 0});
    }

    if (!jobs.isEmpty()) {
        emit progress(QStringLiteral("Játékfájlok letöltése… 0/%1").arg(jobs.size()), 0);
        const QString error = downloadAssetsParallel(jobs, [this](int done, int count) {
            if (count <= 0)
                return;
            emit progress(QStringLiteral("Játékfájlok letöltése… %1/%2").arg(done).arg(count),
                          done * 100 / count);
        });
        if (!error.isEmpty()) {
            emit failed(QStringLiteral("asset download failed for %1").arg(error));
            return;
        }
    }

    emit logLine(QStringLiteral("Resolved assets in %1 (%2 downloaded)")
                     .arg(assetsDir)
                     .arg(downloaded + jobs.size()));
    emit progress(QStringLiteral("Játékfájlok készen"), 100);
    emit readyForLaunch();
}
