// SPDX-License-Identifier: GPL-3.0-only
#include "ResolveLibraries.h"

#include <QCryptographicHash>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUrl>

#include "launch/NativePlatform.h"
#include "launch/PathGuards.h"
#include "minecraft/MinecraftInstance.h"

namespace {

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

// Resolve one metadata entry ({path, sha1, url}) under baseDir and return its
// absolute path, or an empty string with *error set. The same guards apply to
// the client jar and to libraries: a safe relative path, a valid SHA-1, a
// usable URL, and a target that stays inside baseDir.
QString resolveEntry(QNetworkAccessManager &network, const QString &baseDir,
                     const QJsonObject &entry, const QString &label, QString *error)
{
    const QString relPath = entry.value(QStringLiteral("path")).toString();
    const QString sha1 = entry.value(QStringLiteral("sha1")).toString();
    const QUrl url(entry.value(QStringLiteral("url")).toString());

    if (!PathGuards::isSafeRelativePath(relPath)) {
        *error = QStringLiteral("unsafe %1 path: %2").arg(label, relPath);
        return QString();
    }
    if (!isSha1(sha1)) {
        *error = QStringLiteral("invalid %1 sha1 for %2").arg(label, relPath);
        return QString();
    }
    if (!url.isValid() || url.isEmpty()) {
        *error = QStringLiteral("invalid %1 url for %2").arg(label, relPath);
        return QString();
    }

    const QString dstPath = QDir(baseDir).filePath(relPath);
    if (!PathGuards::pathInside(baseDir, dstPath)) {
        *error = QStringLiteral("%1 target escapes library dir: %2").arg(label, relPath);
        return QString();
    }
    // Already present and intact: nothing to download.
    if (QFileInfo::exists(dstPath) && sha1File(dstPath).compare(sha1, Qt::CaseInsensitive) == 0)
        return dstPath;

    if (!QDir().mkpath(QFileInfo(dstPath).absolutePath())) {
        *error = QStringLiteral("could not create %1 parent path: %2").arg(label, dstPath);
        return QString();
    }

    QByteArray payload;
    QString fetchError;
    if (!fetchUrl(network, url, payload, fetchError)) {
        *error = QStringLiteral("%1 download failed for %2: %3").arg(label, relPath, fetchError);
        return QString();
    }
    const QString payloadHash =
        QString::fromLatin1(QCryptographicHash::hash(payload, QCryptographicHash::Sha1).toHex());
    if (payloadHash.compare(sha1, Qt::CaseInsensitive) != 0) {
        *error = QStringLiteral("%1 hash mismatch for %2").arg(label, relPath);
        return QString();
    }

    QSaveFile out(dstPath);
    if (!out.open(QIODevice::WriteOnly) || out.write(payload) != payload.size() || !out.commit()) {
        *error = QStringLiteral("failed to write %1: %2").arg(label, dstPath);
        return QString();
    }
    return dstPath;
}

} // namespace

ResolveLibraries::ResolveLibraries(LaunchTask *parent, MinecraftInstance *instance)
    : LaunchStep(parent), m_instance(instance)
{
}

void ResolveLibraries::executeTask()
{
    if (!m_instance) {
        emit failed(QStringLiteral("no instance for library resolution"));
        return;
    }

    const QString libDir = m_instance->libDir();
    if (!QDir().mkpath(libDir)) {
        emit failed(QStringLiteral("could not create library directory: %1").arg(libDir));
        return;
    }

    const QString metadataPath = m_instance->instanceRoot() + QStringLiteral("/version.json");
    QFile metadataFile(metadataPath);
    if (!metadataFile.open(QIODevice::ReadOnly)) {
        emit failed(QStringLiteral("missing library metadata: %1").arg(metadataPath));
        return;
    }

    QJsonParseError parseErr{};
    const QJsonDocument metadataDoc = QJsonDocument::fromJson(metadataFile.readAll(), &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !metadataDoc.isObject()) {
        emit failed(QStringLiteral("invalid library metadata JSON: %1").arg(metadataPath));
        return;
    }
    const QJsonArray libraries = metadataDoc.object().value(QStringLiteral("libraries")).toArray();

    // The client jar is optional, but when declared it is downloaded and
    // verified exactly like a library and goes first on the classpath.
    // One shared manager for every jar keeps the HTTP connections alive
    // instead of paying a new TLS handshake per file.
    QNetworkAccessManager network;
    network.setTransferTimeout(20000);

    m_resolvedJars.clear();
    m_nativeJars.clear();
    emit progress(QStringLiteral("Könyvtárak ellenőrzése…"), -1);
    const int totalEntries = libraries.size() + 1;
    int processedEntries = 0;
    const QJsonValue clientValue = metadataDoc.object().value(QStringLiteral("client_jar"));
    if (!clientValue.isUndefined() && !clientValue.isNull()) {
        if (!clientValue.isObject()) {
            emit failed(QStringLiteral("client_jar metadata must be an object"));
            return;
        }
        QString clientError;
        const QString clientPath = resolveEntry(network, libDir, clientValue.toObject(),
                                                QStringLiteral("client jar"), &clientError);
        if (clientPath.isEmpty()) {
            emit failed(clientError);
            return;
        }
        m_resolvedJars << clientPath;
        ++processedEntries;
        emit progress(QStringLiteral("Könyvtárak letöltése… %1/%2")
                          .arg(processedEntries)
                          .arg(totalEntries),
                      processedEntries * 100 / totalEntries);
    }

    if (libraries.isEmpty()) {
        emit logLine(QStringLiteral("No libraries declared in metadata."));
        emit readyForLaunch();
        return;
    }

    for (const QJsonValue &value : libraries) {
        if (!value.isObject()) {
            emit failed(QStringLiteral("library metadata entry must be an object"));
            return;
        }
        const QJsonObject lib = value.toObject();
        QString resolveError;
        const QString dstPath =
            resolveEntry(network, libDir, lib, QStringLiteral("library"), &resolveError);
        if (dstPath.isEmpty()) {
            emit failed(resolveError);
            return;
        }
        ++processedEntries;
        emit progress(QStringLiteral("Könyvtárak letöltése… %1/%2")
                          .arg(processedEntries)
                          .arg(totalEntries),
                      processedEntries * 100 / totalEntries);

        // Absent means true: only an explicit false removes an entry from the
        // classpath (natives-only artifacts are still downloaded).
        const QJsonValue classpathFlag = lib.value(QStringLiteral("classpath"));
        const bool onClasspath = classpathFlag.isUndefined() ? true : classpathFlag.toBool(true);
        if (onClasspath)
            m_resolvedJars << dstPath;

        // A natives entry is published only when it actually applies to this
        // host: the platform comes from the artefact path, and only files that
        // are really on disk are handed to the extraction step, so it never has
        // to re-download or re-verify anything.
        const bool isNatives = lib.value(QStringLiteral("natives")).toBool(false);
        if (isNatives) {
            const QString relPath = lib.value(QStringLiteral("path")).toString();
            if (classifyNativesPath(relPath) == hostNativePlatform() && QFileInfo::exists(dstPath))
                m_nativeJars << dstPath;
        }
    }

    emit logLine(QStringLiteral("Resolved libraries in %1 (%2 classpath jars, %3 native jars)")
                     .arg(libDir)
                     .arg(m_resolvedJars.size())
                     .arg(m_nativeJars.size()));
    emit readyForLaunch();
}

QStringList ResolveLibraries::resolvedJars() const
{
    return m_resolvedJars;
}

QStringList ResolveLibraries::nativeJars() const
{
    return m_nativeJars;
}
