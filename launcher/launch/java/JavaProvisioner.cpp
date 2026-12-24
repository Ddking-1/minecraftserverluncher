// SPDX-License-Identifier: GPL-3.0-only
// Project-owned launcher core. Azul Zulu backed per-instance Java runtime.
#include "JavaProvisioner.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QSaveFile>
#include <QUrl>
#include <QUrlQuery>
#include <QtGlobal>

#include <cmath>

// Qt 6.6 exposes no public zip reader and the project must not grow a zip
// dependency for this. The include stays in this .cpp so no other translation
// unit depends on Qt private headers.
#include <QtCore/private/qzipreader_p.h>

#include "launch/PathGuards.h"

namespace {

constexpr int kMetadataLimit = 512 * 1024;
constexpr int kRecordLimit = 64 * 1024;
constexpr qint64 kArchiveLimit = 512LL * 1024 * 1024;
constexpr qint64 kMaxEntrySize = 256LL * 1024 * 1024;
constexpr qint64 kMaxExtractedSize = 768LL * 1024 * 1024;
constexpr int kMetadataTimeoutMs = 15000;
constexpr int kDownloadTimeoutMs = 60000;
constexpr int kProbeTimeoutMs = 20000;

QString normalizedHex(const QString &value)
{
    return value.trimmed().toLower();
}

bool isHexSha256(const QString &value)
{
    if (value.size() != 64)
        return false;
    for (const QChar c : value) {
        if (!((c >= QLatin1Char('0') && c <= QLatin1Char('9'))
              || (c >= QLatin1Char('a') && c <= QLatin1Char('f'))))
            return false;
    }
    return true;
}

bool isHttpsUrl(const QUrl &url)
{
    return url.isValid() && !url.isRelative()
           && url.scheme() == QLatin1String("https") && !url.host().isEmpty();
}

bool isSafeUrl(const QUrl &url)
{
    if (isHttpsUrl(url))
        return true;
    if (!url.isValid() || url.isRelative())
        return false;
    const QString host = url.host();
    const bool loopback = host == QLatin1String("127.0.0.1")
                          || host == QLatin1String("localhost")
                          || host == QLatin1String("::1");
    return url.scheme() == QLatin1String("http") && loopback;
}

// The archive holds one top level directory (jdk-21.0.x+y-jre, or .../Contents/Home
// on macOS). Accept either that layout or a flat one, and never look deeper.
QString locateJavaHome(const QString &stagingDir)
{
    const QString direct = JavaProvisioner::javaExecutable(stagingDir);
    if (QFileInfo(direct).isFile())
        return stagingDir;

    const QDir staging(stagingDir);
    const QStringList children =
        staging.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &child : children) {
        const QString candidate = staging.filePath(child);
        if (QFileInfo(JavaProvisioner::javaExecutable(candidate)).isFile())
            return candidate;
#ifdef Q_OS_MACOS
        const QString macHome = QDir(candidate).filePath(QStringLiteral("Contents/Home"));
        if (QFileInfo(JavaProvisioner::javaExecutable(macHome)).isFile())
            return macHome;
#endif
    }
    return QString();
}

QString readProvisionedExecutable(const QString &instanceRoot, int javaMajor,
                                  const QString &architecture, const QString &imageType)
{
    if (instanceRoot.isEmpty() || javaMajor <= 0 || architecture.isEmpty()
        || imageType.isEmpty())
        return QString();

    const QString root = QDir::cleanPath(instanceRoot);
    QFile record(QDir(root).filePath(QStringLiteral("runtime.json")));
    if (!record.open(QIODevice::ReadOnly))
        return QString();
    const QByteArray raw = record.read(kRecordLimit + 1);
    if (raw.size() > kRecordLimit)
        return QString();

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject())
        return QString();
    const QJsonObject object = doc.object();
    if (object.value(QStringLiteral("javaMajor")).toInt() != javaMajor)
        return QString();
    if (object.value(QStringLiteral("architecture")).toString() != architecture
        || object.value(QStringLiteral("imageType")).toString() != imageType)
        return QString();

    const QString javaExe = object.value(QStringLiteral("javaExe")).toString();
    if (!PathGuards::isSafeRelativePath(javaExe))
        return QString();

    const QString resolved = QDir::cleanPath(QDir(root).filePath(javaExe));
    if (!PathGuards::pathInside(root, resolved))
        return QString();
    const QString runtimeDir = QDir::cleanPath(JavaProvisioner::runtimeRoot(root));
    if (!PathGuards::pathInside(runtimeDir, resolved))
        return QString();
    const QString expected = QDir::cleanPath(JavaProvisioner::javaExecutable(runtimeDir));
#ifdef Q_OS_WIN
    if (resolved.compare(expected, Qt::CaseInsensitive) != 0)
        return QString();
#else
    if (resolved != expected)
        return QString();
#endif
    if (!QFileInfo(resolved).isFile())
        return QString();
    return resolved;
}

} // namespace

JavaProvisioner::JavaProvisioner(QNetworkAccessManager *network, QObject *parent)
    : QObject(parent)
    , m_network(network)
{
}

JavaProvisioner::~JavaProvisioner()
{
    ++m_generation;
    m_running = false;
    if (m_reply) {
        QNetworkReply *reply = m_reply;
        m_reply = nullptr;
        reply->abort();
        reply->deleteLater();
    }
    cleanup();
}

bool JavaProvisioner::isRunning() const
{
    return m_running;
}

QString JavaProvisioner::instanceRoot() const
{
    return m_request.instanceRoot;
}

void JavaProvisioner::setProbeForTesting(ProbeFn probe)
{
    m_probe = std::move(probe);
}

QString JavaProvisioner::hostOs()
{
#if defined(Q_OS_WIN)
    return QStringLiteral("win");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("macos");
#else
    return QStringLiteral("linux");
#endif
}

QString JavaProvisioner::hostArchitecture()
{
#if defined(Q_PROCESSOR_ARM_64)
    return QStringLiteral("aarch64");
#else
    return QStringLiteral("x64");
#endif
}

QString JavaProvisioner::metadataUrl(int javaMajor, const QString &architecture,
                                     const QString &imageType)
{
    const QString arch = architecture.isEmpty() ? hostArchitecture() : architecture;
    const QString image = imageType.isEmpty() ? QStringLiteral("jre") : imageType;
    // Azul metadata API. The plain JRE (no JavaFX) is requested so the
    // smallest official Zulu archive is selected.
    QUrl url(QStringLiteral("https://api.azul.com/metadata/v1/zulu/packages/"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("java_version"), QString::number(javaMajor));
    query.addQueryItem(QStringLiteral("os"), hostOs());
    query.addQueryItem(QStringLiteral("arch"), arch);
    query.addQueryItem(QStringLiteral("archive_type"), QStringLiteral("zip"));
    query.addQueryItem(QStringLiteral("java_package_type"), image);
    query.addQueryItem(QStringLiteral("javafx_bundled"), QStringLiteral("false"));
    query.addQueryItem(QStringLiteral("latest"), QStringLiteral("true"));
    query.addQueryItem(QStringLiteral("release_status"), QStringLiteral("ga"));
    query.addQueryItem(QStringLiteral("availability_types"), QStringLiteral("CA"));
    query.addQueryItem(QStringLiteral("include_fields"),
                       QStringLiteral("download_url,sha256_hash,size,name,java_version"));
    url.setQuery(query);
    return url.toString();
}

JavaProvisioner::Package JavaProvisioner::selectPackage(const QByteArray &metadata, int javaMajor)
{
    Package result;
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(metadata, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isArray())
        return result;

    const QJsonArray assets = document.array();
    for (const QJsonValue &value : assets) {
        if (!value.isObject())
            continue;
        const QJsonObject asset = value.toObject();
        // Azul returns "java_version" as an array such as [25, 0, 5, 1].
        const QJsonArray versionParts = asset.value(QStringLiteral("java_version")).toArray();
        if (versionParts.isEmpty() || versionParts.at(0).toInt() != javaMajor)
            continue;

        const QString checksum =
            normalizedHex(asset.value(QStringLiteral("sha256_hash")).toString());
        const QString link = asset.value(QStringLiteral("download_url")).toString();
        const QJsonValue sizeValue = asset.value(QStringLiteral("size"));
        if (link.isEmpty() || !isHttpsUrl(QUrl(link)) || !isHexSha256(checksum))
            continue;
        if (!sizeValue.isDouble())
            continue;
        const double rawSize = sizeValue.toDouble();
        if (!std::isfinite(rawSize) || rawSize <= 0.0
            || rawSize > static_cast<double>(kArchiveLimit)
            || rawSize != std::floor(rawSize))
            continue;
        const qint64 size = static_cast<qint64>(rawSize);

        result.link = link;
        result.checksum = checksum;
        result.size = size;
        result.releaseName = asset.value(QStringLiteral("name")).toString();
        QStringList parts;
        for (const QJsonValue &part : versionParts)
            parts.append(QString::number(part.toInt()));
        result.semver = parts.join(QLatin1Char('.'));
        return result;
    }
    return result;
}

QString JavaProvisioner::runtimeRoot(const QString &instanceRoot)
{
    return QDir(instanceRoot).filePath(QStringLiteral("runtime"));
}

QString JavaProvisioner::javaExecutable(const QString &runtimeRoot)
{
#ifdef Q_OS_WIN
    return QDir(runtimeRoot).filePath(QStringLiteral("bin/java.exe"));
#else
    return QDir(runtimeRoot).filePath(QStringLiteral("bin/java"));
#endif
}

bool JavaProvisioner::verifySha256(const QString &filePath, const QString &expectedHex)
{
    const QString expected = normalizedHex(expectedHex);
    if (!isHexSha256(expected))
        return false;

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly))
        return false;

    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&file))
        return false;
    return normalizedHex(QString::fromLatin1(hash.result().toHex())) == expected;
}

bool JavaProvisioner::extractArchive(const QString &archivePath, const QString &destination,
                                     QString *error)
{
    const auto fail = [error](const QString &reason) {
        if (error)
            *error = reason;
        return false;
    };

    if (archivePath.isEmpty() || destination.isEmpty())
        return fail(QStringLiteral("archive path or destination is empty"));

    QZipReader reader(archivePath);
    if (!reader.exists() || !reader.isReadable() || reader.status() != QZipReader::NoError)
        return fail(QStringLiteral("archive is not a readable zip"));

    QDir destinationDir(destination);
    if (!destinationDir.exists() && !destinationDir.mkpath(QStringLiteral(".")))
        return fail(QStringLiteral("cannot create the destination directory"));

    const QString base = QDir::cleanPath(destinationDir.absolutePath());
    const auto entries = reader.fileInfoList();
    if (reader.status() != QZipReader::NoError)
        return fail(QStringLiteral("cannot read the archive directory"));
    if (entries.isEmpty())
        return fail(QStringLiteral("archive has no entries"));

    qint64 totalExtractedBytes = 0;
    for (const QZipReader::FileInfo &info : entries) {
        const QString name = info.filePath;
        if (!info.isValid())
            return fail(QStringLiteral("unsupported archive entry: %1").arg(name));
        if (info.isSymLink)
            return fail(QStringLiteral("symbolic links are not allowed in archive: %1").arg(name));
        if (!info.isDir && !info.isFile)
            return fail(QStringLiteral("unsupported archive entry: %1").arg(name));
        if (!PathGuards::isSafeRelativePath(name))
            return fail(QStringLiteral("unsafe archive entry: %1").arg(name));
        if (name.contains(QLatin1Char('\\')))
            return fail(QStringLiteral("unexpected path separator in archive entry: %1").arg(name));

        const QString target = QDir::cleanPath(destinationDir.filePath(name));
        if (!PathGuards::pathInside(base, target))
            return fail(QStringLiteral("archive entry escapes the destination: %1").arg(name));

        if (info.isDir) {
            if (!destinationDir.mkpath(name))
                return fail(QStringLiteral("cannot create %1").arg(name));
            continue;
        }

        if (target == base)
            return fail(QStringLiteral("unsafe archive entry: %1").arg(name));
        if (info.size < 0 || info.size > kMaxEntrySize)
            return fail(QStringLiteral("archive entry too large: %1").arg(name));
        if (totalExtractedBytes > kMaxExtractedSize - info.size)
            return fail(QStringLiteral("archive expanded size exceeds limit"));
        totalExtractedBytes += info.size;

        const QString parent = QFileInfo(target).absolutePath();
        if (!QDir().mkpath(parent))
            return fail(QStringLiteral("cannot create %1").arg(parent));

        const QByteArray data = reader.fileData(name);
        if (reader.status() != QZipReader::NoError || data.size() != info.size)
            return fail(QStringLiteral("corrupt or truncated archive entry: %1").arg(name));

        QFile out(target);
        if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return fail(QStringLiteral("cannot write %1").arg(name));
        if (out.write(data) != data.size() || !out.flush() || out.error() != QFileDevice::NoError) {
            out.close();
            return fail(QStringLiteral("short write for %1").arg(name));
        }

        QFileDevice::Permissions permissions = info.permissions;
        if (permissions != QFileDevice::Permissions())
            permissions |= QFileDevice::ReadOwner | QFileDevice::WriteOwner;
#ifndef Q_OS_WIN
        const bool underBin = name.startsWith(QLatin1String("bin/"))
                              || name.contains(QLatin1String("/bin/"));
        if (underBin
            || (permissions & (QFileDevice::ExeOwner | QFileDevice::ExeGroup
                               | QFileDevice::ExeOther))) {
            permissions |= QFileDevice::ReadOwner | QFileDevice::WriteOwner
                           | QFileDevice::ExeOwner;
        }
#endif
        if (permissions != QFileDevice::Permissions()
            && !out.setPermissions(permissions)) {
            out.close();
            return fail(QStringLiteral("cannot set permissions for %1").arg(name));
        }
        out.close();
    }
    return true;
}

bool JavaProvisioner::isProvisioned(const QString &instanceRoot, int javaMajor)
{
    return !readProvisionedExecutable(instanceRoot, javaMajor, hostArchitecture(),
                                      QStringLiteral("jre"))
                .isEmpty();
}

bool JavaProvisioner::probeRuntime(const QString &javaExe, JavaVersion *version)
{
    if (version)
        *version = JavaVersion();
    const QFileInfo exeInfo(javaExe);
    if (!exeInfo.exists() || !exeInfo.isFile())
        return false;
#ifndef Q_OS_WIN
    if (!exeInfo.isExecutable())
        return false;
#endif

    QProcess process;
    process.setProgram(javaExe);
    process.setArguments({QStringLiteral("-version")});
    process.setStandardInputFile(QProcess::nullDevice());
    process.start();
    if (!process.waitForFinished(kProbeTimeoutMs)) {
        process.kill();
        return false;
    }
    if (process.error() == QProcess::FailedToStart)
        return false;
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
        return false;

    // `java -version` writes to stderr on every supported release.
    const QString output = QString::fromLocal8Bit(process.readAllStandardError())
                           + QString::fromLocal8Bit(process.readAllStandardOutput());
    const JavaVersion parsed = JavaVersionParser::parseFromJavaVersionOutput(output);
    if (!parsed.isValid())
        return false;
    if (version)
        *version = parsed;
    return true;
}

void JavaProvisioner::start(const Request &request)
{
    if (m_running)
        return;

    ++m_generation;
    m_request = request;
    if (m_request.architecture.isEmpty())
        m_request.architecture = hostArchitecture();
    if (m_request.imageType.isEmpty())
        m_request.imageType = QStringLiteral("jre");
    m_package = Package();
    cleanup();

    if (m_request.instanceRoot.isEmpty()) {
        emit failed(m_request.instanceRoot, QStringLiteral("no instance root"));
        return;
    }
    if (m_request.javaMajor <= 0) {
        emit failed(m_request.instanceRoot, QStringLiteral("no java major version"));
        return;
    }

    const QString existingExe = readProvisionedExecutable(
        m_request.instanceRoot, m_request.javaMajor, m_request.architecture,
        m_request.imageType);
    if (!existingExe.isEmpty()) {
        emit finished(m_request.instanceRoot, existingExe);
        return;
    }

    if (!m_network) {
        emit failed(m_request.instanceRoot, QStringLiteral("no network access manager"));
        return;
    }

    m_running = true;
    fetchMetadata();
}

void JavaProvisioner::cancel()
{
    ++m_generation;
    m_running = false;
    if (m_reply) {
        QNetworkReply *reply = m_reply;
        m_reply = nullptr;
        reply->abort();
        reply->deleteLater();
    }
    cleanup();
}

void JavaProvisioner::fetchMetadata()
{
    emit progress(m_request.instanceRoot,
                  QStringLiteral("resolving Java %1").arg(m_request.javaMajor));

    const QString urlString = m_request.metadataUrl.isEmpty()
                                  ? metadataUrl(m_request.javaMajor, m_request.architecture,
                                                m_request.imageType)
                                  : m_request.metadataUrl;
    const QUrl url(urlString);
    if (!isSafeUrl(url)) {
        finishWithError(QStringLiteral("unsafe java metadata url: %1").arg(urlString));
        return;
    }

    QNetworkRequest request(url);
    request.setTransferTimeout(kMetadataTimeoutMs);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("BareLauncher"));

    const quint64 generation = m_generation;
    QNetworkReply *reply = m_network->get(request);
    m_reply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation]() {
        if (m_reply == reply)
            m_reply = nullptr;
        reply->deleteLater();
        if (generation != m_generation)
            return;
        if (reply->error() != QNetworkReply::NoError) {
            finishWithError(QStringLiteral("java metadata request failed: %1")
                                .arg(reply->errorString()));
            return;
        }
        const QByteArray body = reply->read(kMetadataLimit + 1);
        if (body.size() > kMetadataLimit) {
            finishWithError(QStringLiteral("java metadata response is too large"));
            return;
        }
        onMetadata(true, body, QString());
    });
}

void JavaProvisioner::onMetadata(bool ok, const QByteArray &body, const QString &error)
{
    if (!ok) {
        finishWithError(error);
        return;
    }

    m_package = selectPackage(body, m_request.javaMajor);
    if (!m_package.isValid()) {
        finishWithError(QStringLiteral("no Java %1 archive in the Zulu metadata")
                            .arg(m_request.javaMajor));
        return;
    }
    downloadArchive();
}

void JavaProvisioner::downloadArchive()
{
    const QUrl url(m_package.link);
    if (!isHttpsUrl(url) || !isHexSha256(m_package.checksum)) {
        finishWithError(QStringLiteral("unsafe java archive url"));
        return;
    }
    if (m_package.size < 0 || m_package.size > kArchiveLimit) {
        finishWithError(QStringLiteral("java archive is larger than the limit"));
        return;
    }

    const QString root = m_request.instanceRoot;
    if (!QDir().mkpath(root)) {
        finishWithError(QStringLiteral("cannot create the instance directory"));
        return;
    }

    m_archivePath = QDir(root).filePath(QStringLiteral("runtime-download.zip"));
    QFile::remove(m_archivePath);
    m_archiveFile = new QFile(m_archivePath, this);
    if (!m_archiveFile->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        finishWithError(QStringLiteral("cannot write the java archive"));
        return;
    }
    m_downloadedBytes = 0;

    emit progress(root, QStringLiteral("downloading Java %1").arg(m_request.javaMajor));

    QNetworkRequest request(url);
    request.setTransferTimeout(kDownloadTimeoutMs);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("BareLauncher"));

    const quint64 generation = m_generation;
    QNetworkReply *reply = m_network->get(request);
    m_reply = reply;
    connect(reply, &QNetworkReply::readyRead, this,
            [this, reply, generation]() { onDownloadReadyRead(reply, generation); });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, generation]() { onDownloadFinished(reply, generation); });
}

void JavaProvisioner::onDownloadReadyRead(QNetworkReply *reply, quint64 generation)
{
    if (generation != m_generation || !m_archiveFile)
        return;

    const QByteArray chunk = reply->readAll();
    if (chunk.isEmpty())
        return;

    // The metadata "size" field is NOT byte-exact on Azul (observed
    // 58634200 declared vs 58634229 served for zulu25.38.201-ca-jre25 win
    // x64; the SHA-256 matched exactly). The download is therefore bounded by
    // kArchiveLimit only and authenticated by the metadata SHA-256 below; a
    // strict compare against the declared size would reject a valid archive.
    if (m_downloadedBytes > kArchiveLimit - chunk.size()) {
        ++m_generation;
        m_reply = nullptr;
        reply->abort();
        reply->deleteLater();
        finishWithError(QStringLiteral("java archive is larger than the limit"));
        return;
    }

    if (m_archiveFile->write(chunk) != chunk.size()) {
        ++m_generation;
        m_reply = nullptr;
        reply->abort();
        reply->deleteLater();
        finishWithError(QStringLiteral("short write for the java archive"));
        return;
    }
    m_downloadedBytes += chunk.size();
}

void JavaProvisioner::onDownloadFinished(QNetworkReply *reply, quint64 generation)
{
    if (m_reply == reply)
        m_reply = nullptr;
    reply->deleteLater();
    if (generation != m_generation)
        return;

    if (reply->error() != QNetworkReply::NoError) {
        finishWithError(QStringLiteral("java archive download failed: %1")
                            .arg(reply->errorString()));
        return;
    }

    if (!m_archiveFile) {
        finishWithError(QStringLiteral("java archive file is not open"));
        return;
    }

    const QByteArray tail = reply->readAll();
    if (!tail.isEmpty()) {
        if (m_downloadedBytes > kArchiveLimit - tail.size()) {
            finishWithError(QStringLiteral("java archive is larger than the limit"));
            return;
        }
        if (m_archiveFile->write(tail) != tail.size()) {
            finishWithError(QStringLiteral("short write for the java archive"));
            return;
        }
        m_downloadedBytes += tail.size();
    }

    const bool flushed = m_archiveFile->flush();
    const QFileDevice::FileError fileError = m_archiveFile->error();
    m_archiveFile->close();
    delete m_archiveFile;
    m_archiveFile = nullptr;

    if (!flushed || fileError != QFileDevice::NoError) {
        finishWithError(QStringLiteral("short write for the java archive"));
        return;
    }
    if (m_downloadedBytes <= 0) {
        finishWithError(QStringLiteral("java archive download is empty"));
        return;
    }
    // No compare against m_package.size here: the Azul metadata size is
    // approximate (see onDownloadReadyRead). SHA-256 is the integrity check.

    if (!verifySha256(m_archivePath, m_package.checksum)) {
        finishWithError(QStringLiteral("java archive checksum mismatch"));
        return;
    }

    installArchive();
}

void JavaProvisioner::installArchive()
{
    const QString root = m_request.instanceRoot;
    emit progress(root, QStringLiteral("installing Java %1").arg(m_request.javaMajor));

    const QString staging = QDir(root).filePath(QStringLiteral("runtime-staging"));
    QDir(staging).removeRecursively();

    QString error;
    if (!extractArchive(m_archivePath, staging, &error)) {
        QDir(staging).removeRecursively();
        finishWithError(error);
        return;
    }

    const QString javaHome = locateJavaHome(staging);
    if (javaHome.isEmpty()) {
        QDir(staging).removeRecursively();
        finishWithError(QStringLiteral("the java archive has no bin/java entry"));
        return;
    }

    // Probe inside staging so a bad archive never destroys a working runtime.
    const QString stagedExe = javaExecutable(javaHome);
    JavaVersion version;
    const bool probeOk = m_probe ? m_probe(stagedExe, &version) : probeRuntime(stagedExe, &version);
    if (!probeOk || !version.isValid()) {
        QDir(staging).removeRecursively();
        finishWithError(QStringLiteral("the provisioned java runtime does not run"));
        return;
    }
    if (version.major != m_request.javaMajor) {
        QDir(staging).removeRecursively();
        finishWithError(QStringLiteral("the provisioned java reports %1, expected %2")
                            .arg(version.major)
                            .arg(m_request.javaMajor));
        return;
    }

    const QString target = runtimeRoot(root);
    const QString backup = QDir(root).filePath(QStringLiteral("runtime-backup"));
    QDir(backup).removeRecursively();

    const bool hadExisting = QFileInfo::exists(target);
    if (hadExisting && !QDir().rename(target, backup)) {
        QDir(staging).removeRecursively();
        finishWithError(QStringLiteral("cannot replace the previous java runtime"));
        return;
    }

    if (!QDir().rename(javaHome, target)) {
        if (hadExisting)
            QDir().rename(backup, target);
        QDir(staging).removeRecursively();
        finishWithError(QStringLiteral("cannot move the java runtime into place"));
        return;
    }

    if (javaHome != staging)
        QDir(staging).removeRecursively();

    if (!writeRecord(m_package)) {
        QDir(target).removeRecursively();
        if (hadExisting)
            QDir().rename(backup, target);
        finishWithError(QStringLiteral("cannot write the java runtime record"));
        return;
    }

    if (hadExisting)
        QDir(backup).removeRecursively();

    cleanup();
    m_running = false;
    emit finished(root, javaExecutable(target));
}

bool JavaProvisioner::writeRecord(const Package &package)
{
    const QString root = m_request.instanceRoot;
    const QString javaExe = javaExecutable(runtimeRoot(root));

    QJsonObject record;
    record.insert(QStringLiteral("javaMajor"), m_request.javaMajor);
    record.insert(QStringLiteral("javaExe"),
                  QDir(root).relativeFilePath(javaExe));
    record.insert(QStringLiteral("architecture"), m_request.architecture);
    record.insert(QStringLiteral("imageType"), m_request.imageType);
    record.insert(QStringLiteral("releaseName"), package.releaseName);
    record.insert(QStringLiteral("semver"), package.semver);
    record.insert(QStringLiteral("checksum"), package.checksum);
    record.insert(QStringLiteral("provisionedAt"),
                  QDateTime::currentDateTimeUtc().toString(Qt::ISODate));

    QSaveFile file(QDir(root).filePath(QStringLiteral("runtime.json")));
    if (!file.open(QIODevice::WriteOnly))
        return false;
    const QByteArray json = QJsonDocument(record).toJson(QJsonDocument::Indented);
    if (file.write(json) != json.size()) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

void JavaProvisioner::finishWithError(const QString &reason)
{
    cleanup();
    m_running = false;
    emit failed(m_request.instanceRoot, reason);
}

void JavaProvisioner::cleanup()
{
    if (m_archiveFile) {
        if (m_archiveFile->isOpen())
            m_archiveFile->close();
        delete m_archiveFile;
        m_archiveFile = nullptr;
    }
    m_downloadedBytes = 0;
    if (!m_archivePath.isEmpty()) {
        QFile::remove(m_archivePath);
        m_archivePath.clear();
    }
}
