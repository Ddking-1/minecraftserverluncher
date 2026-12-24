// SPDX-License-Identifier: GPL-3.0-only
#include "InstanceContentSync.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTimer>
#include <QUrl>

#include "core/DownloadQueue.h"
#include "core/FileIntegrity.h"
#include "core/ServerInstance.h"
#include "launch/PathGuards.h"

namespace {

constexpr int kManifestLimit = 8 * 1024 * 1024;
constexpr int kMaxFiles = 5000;
constexpr int kTransferTimeoutMs = 20000;
constexpr int kDownloadWorkers = 4;
constexpr int kDownloadRetries = 2;

bool isHttps(const QUrl &url)
{
    return url.isValid() && !url.isRelative() && url.scheme() == QLatin1String("https")
           && !url.host().isEmpty();
}

bool isLoopbackHttp(const QUrl &url)
{
    if (!url.isValid() || url.isRelative() || url.scheme() != QLatin1String("http"))
        return false;
    const QString host = url.host();
    return host == QLatin1String("127.0.0.1") || host == QLatin1String("localhost")
           || host == QLatin1String("::1");
}

bool isSafeHttpsUrl(const QUrl &url)
{
    return isHttps(url) || isLoopbackHttp(url);
}

bool safeContentPath(const QString &path)
{
    if (path.isEmpty() || path.size() > 512)
        return false;
    if (path.contains(QLatin1Char('\\')))
        return false;
    if (!PathGuards::isSafeRelativePath(path))
        return false;
    // Never let the manifest manage hidden bookkeeping files.
    const QStringList parts = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (parts.isEmpty())
        return false;
    for (const QString &part : parts) {
        if (part.isEmpty() || part == QLatin1String(".") || part.startsWith(QLatin1Char('.')))
            return false;
    }
    return true;
}

bool isSha256Hex(const QString &value)
{
    static const QRegularExpression re(QStringLiteral("^[0-9a-f]{64}$"));
    return re.match(value).hasMatch();
}

QString gameRootOf(const QString &instanceRoot)
{
    return QDir(instanceRoot).filePath(QStringLiteral(".minecraft"));
}

} // namespace

InstanceContentSync::InstanceContentSync(QNetworkAccessManager *network, QObject *parent)
    : QObject(parent), m_network(network)
{
}

InstanceContentSync::~InstanceContentSync() = default;

bool InstanceContentSync::isRunning() const
{
    return m_running;
}

QString InstanceContentSync::serverId() const
{
    return m_request.serverId;
}

QString InstanceContentSync::recordPath(const QString &instanceRoot)
{
    return QDir(instanceRoot).filePath(QStringLiteral(".instance-files.json"));
}

bool InstanceContentSync::writeDefaultOptionsIfMissing(const QString &gameRoot)
{
    const QString path = QDir(gameRoot).filePath(QStringLiteral("options.txt"));
    if (QFileInfo::exists(path))
        return true;
    if (!QDir().mkpath(gameRoot))
        return false;
    // options.txt stores the field of view as a normalised float where
    // degrees = 40 * value + 70, so 95 degrees is 0.625. guiScale is the plain
    // integer GUI scale (3 = large). 3465 is the 1.20.1 options data version.
    const QByteArray defaults =
        QByteArrayLiteral("version:3465\nfov:0.625\nguiScale:3\n");
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly))
        return false;
    if (out.write(defaults) != defaults.size()) {
        out.cancelWriting();
        return false;
    }
    return out.commit();
}

QJsonObject InstanceContentSync::parseManifest(const QByteArray &payload,
                                               const QString &backendUrl, QString *error)
{
    const auto fail = [error](const QString &reason) {
        if (error)
            *error = reason;
        return QJsonObject();
    };

    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(payload, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject())
        return fail(QStringLiteral("invalid instance manifest"));
    const QJsonArray files = doc.object().value(QStringLiteral("files")).toArray();
    if (files.size() > kMaxFiles)
        return fail(QStringLiteral("the instance manifest has too many files"));

    QJsonObject out;
    for (const QJsonValue &value : files) {
        if (!value.isObject())
            return fail(QStringLiteral("invalid file entry in the instance manifest"));
        const QJsonObject entry = value.toObject();
        const QString path = entry.value(QStringLiteral("path")).toString();
        if (!safeContentPath(path))
            return fail(QStringLiteral("unsafe path in the instance manifest: %1").arg(path));
        const QString sha = entry.value(QStringLiteral("sha256")).toString().toLower();
        if (!isSha256Hex(sha))
            return fail(QStringLiteral("invalid hash for %1").arg(path));

        QUrl url(entry.value(QStringLiteral("url")).toString());
        if (url.isRelative() && !url.path().isEmpty()) {
            const QUrl base(backendUrl);
            url = base.resolved(url);
        }
        if (!isSafeHttpsUrl(url))
            return fail(QStringLiteral("unsafe download URL for %1").arg(path));
        if (out.contains(path))
            return fail(QStringLiteral("duplicate path in the instance manifest: %1").arg(path));

        QJsonObject clean;
        clean.insert(QStringLiteral("sha256"), sha);
        clean.insert(QStringLiteral("url"), url.toString());
        out.insert(path, clean);
    }
    return out;
}

void InstanceContentSync::start(const Request &request)
{
    ++m_generation;
    m_request = request;
    m_previous = QJsonObject();
    m_target = QJsonObject();
    m_pending.clear();
    m_firstError.clear();
    m_running = false;

    if (m_network == nullptr) {
        emit failed(request.serverId, QStringLiteral("no network manager"));
        return;
    }
    if (!ServerInstance::isValidId(m_request.serverId)) {
        emit failed(request.serverId, QStringLiteral("invalid server id"));
        return;
    }
    if (m_request.instanceRoot.isEmpty() || !QFileInfo(m_request.instanceRoot).isDir()) {
        emit failed(request.serverId, QStringLiteral("the instance directory is missing"));
        return;
    }
    const QUrl base(m_request.backendUrl);
    if (!isSafeHttpsUrl(base) || base.path().size() > 1) {
        emit failed(request.serverId, QStringLiteral("unsafe backend URL"));
        return;
    }

    if (QFile::exists(recordPath(m_request.instanceRoot))) {
        QFile previousFile(recordPath(m_request.instanceRoot));
        if (previousFile.open(QIODevice::ReadOnly)) {
            const QJsonDocument previousDoc =
                QJsonDocument::fromJson(previousFile.read(kManifestLimit));
            if (previousDoc.isObject())
                m_previous = previousDoc.object().value(QStringLiteral("files")).toObject();
        }
    }

    m_running = true;
    emit progress(m_request.serverId, QStringLiteral("Példány lista lekérése…"));

    QString origin = m_request.backendUrl;
    while (origin.endsWith(QLatin1Char('/')))
        origin.chop(1);
    const QUrl manifestUrl(origin + QStringLiteral("/api/v1/launcher/servers/")
                           + m_request.serverId + QStringLiteral("/instance"));
    QNetworkRequest netRequest(manifestUrl);
    netRequest.setTransferTimeout(kTransferTimeoutMs);
    netRequest.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                            QNetworkRequest::NoLessSafeRedirectPolicy);
    netRequest.setHeader(QNetworkRequest::UserAgentHeader,
                         QStringLiteral("BareLauncher"));

    const quint64 generation = m_generation;
    const QString originCopy = origin;
    QNetworkReply *reply = m_network->get(netRequest);
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation, originCopy]() {
        reply->deleteLater();
        if (generation != m_generation)
            return;
        if (reply->error() != QNetworkReply::NoError) {
            finishWithError(QStringLiteral("a példány lista nem érhető el: %1")
                                .arg(reply->errorString()));
            return;
        }
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status < 200 || status >= 300) {
            finishWithError(QStringLiteral("a példány lista lekérése sikertelen (HTTP %1)")
                                .arg(status));
            return;
        }
        const QByteArray payload = reply->read(kManifestLimit + 1);
        if (payload.size() > kManifestLimit) {
            finishWithError(QStringLiteral("a példány lista túl nagy"));
            return;
        }
        QString error;
        m_target = parseManifest(payload, originCopy, &error);
        if (!error.isEmpty()) {
            finishWithError(error);
            return;
        }

        const QString root = gameRootOf(m_request.instanceRoot);
        const QStringList paths = m_target.keys();
        for (const QString &path : paths) {
            const QJsonObject entry = m_target.value(path).toObject();
            const QString expected = entry.value(QStringLiteral("sha256")).toString();
            const QString local = QDir(root).filePath(path);
            if (FileIntegrity::sha256File(local) != expected) {
                m_pending.append({path, entry});
                m_pending.last().second.insert(QStringLiteral("sha256"), expected);
            }
        }
        if (m_pending.isEmpty()) {
            applyDeletionsAndFinish();
            return;
        }
        emit progress(m_request.serverId,
                      QStringLiteral("Példány fájlok frissítése (%1)…").arg(m_pending.size()));
        downloadMissing(m_pending);
    });
}

void InstanceContentSync::downloadMissing(const QList<QPair<QString, QJsonObject>> &pending)
{
    const QString root = gameRootOf(m_request.instanceRoot);
    if (!QDir().mkpath(root)) {
        finishWithError(QStringLiteral("a .minecraft mappa nem hozható létre"));
        return;
    }

    auto *queue = new DownloadQueue(kDownloadWorkers, this);
    QList<DownloadQueue::Item> items;
    for (const auto &pair : pending) {
        const QString dest = QDir(root).filePath(pair.first);
        const QString parent = QFileInfo(dest).absolutePath();
        if (!PathGuards::pathInside(root, dest) || !QDir().mkpath(parent)) {
            finishWithError(QStringLiteral("nem írható célmappa: %1").arg(pair.first));
            return;
        }
        DownloadQueue::Item item;
        item.url = QUrl(pair.second.value(QStringLiteral("url")).toString());
        item.dest = QFileInfo(dest).absoluteFilePath();
        item.sha256 = pair.second.value(QStringLiteral("sha256")).toString();
        items.append(item);
    }

    const quint64 generation = m_generation;
    connect(queue, &DownloadQueue::itemFailed, this, [this, generation](const QString &dest,
                                                                       const QString &reason) {
        if (generation != m_generation)
            return;
        if (m_firstError.isEmpty())
            m_firstError = QStringLiteral("%1: %2").arg(QFileInfo(dest).fileName(), reason);
    });
    connect(queue, &DownloadQueue::finished, this, [this, queue, generation]() {
        queue->deleteLater();
        if (generation != m_generation)
            return;
        if (!m_firstError.isEmpty()) {
            finishWithError(QStringLiteral("példány fájl letöltése sikertelen: %1")
                                .arg(m_firstError));
            return;
        }
        applyDeletionsAndFinish();
    });
    queue->enqueue(items);
}

void InstanceContentSync::applyDeletionsAndFinish()
{
    const QString root = gameRootOf(m_request.instanceRoot);
    // Only files the previous manifest listed are removed: local files the
    // player or the game created (saves, options, screenshots) are never
    // touched, even if a manifest forgot a path.
    const QStringList previousPaths = m_previous.keys();
    for (const QString &path : previousPaths) {
        if (m_target.contains(path) || !safeContentPath(path))
            continue;
        const QString dest = QDir::cleanPath(QDir(root).filePath(path));
        if (!PathGuards::pathInside(root, dest))
            continue;
        if (QFileInfo::exists(dest))
            QFile::remove(dest);
    }

    // A missing .minecraft directory (first sync with an empty manifest) still
    // gets the launcher's default options; an existing options.txt is kept.
    if (!QDir().mkpath(root) || !writeDefaultOptionsIfMissing(root))
        qWarning() << "default options.txt could not be written under" << root;

    if (!writeRecord()) {
        finishWithError(QStringLiteral("a példány nyilvántartása nem írható"));
        return;
    }
    m_running = false;
    emit finished(m_request.serverId);
}

bool InstanceContentSync::writeRecord()
{
    QJsonObject record;
    record.insert(QStringLiteral("server_id"), m_request.serverId);
    record.insert(QStringLiteral("files"), m_target);
    QSaveFile out(recordPath(m_request.instanceRoot));
    if (!out.open(QIODevice::WriteOnly))
        return false;
    const QByteArray payload = QJsonDocument(record).toJson(QJsonDocument::Indented);
    if (out.write(payload) != payload.size()) {
        out.cancelWriting();
        return false;
    }
    return out.commit();
}

void InstanceContentSync::cancel()
{
    ++m_generation;
    m_running = false;
}

void InstanceContentSync::finishWithError(const QString &reason)
{
    if (!m_running)
        return;
    ++m_generation;
    m_running = false;
    emit failed(m_request.serverId, reason);
}
