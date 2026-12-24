// SPDX-License-Identifier: GPL-3.0-only
// Tests for the Azul Zulu backed per-instance Java runtime provisioning.
#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <QtEndian>
#include <QtTest>

#include <QtCore/private/qzipwriter_p.h>

#include <cstring>

#include "launch/java/JavaProvisioner.h"

namespace {

QByteArray sha256Hex(const QByteArray &data)
{
    return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex();
}

QByteArray metadataWith(int major, const QString &checksum, const QString &link = QString(),
                        qint64 size = 1024)
{
    QJsonObject asset;
    asset.insert(QStringLiteral("download_url"),
                 link.isEmpty()
                     ? QStringLiteral("https://example.invalid/jre-%1.zip").arg(major)
                     : link);
    asset.insert(QStringLiteral("sha256_hash"), checksum);
    asset.insert(QStringLiteral("size"), size);
    asset.insert(QStringLiteral("name"), QStringLiteral("zulu%1.0.1-ca-jre%1.0.1-win_x64.zip").arg(major));
    asset.insert(QStringLiteral("java_version"), QJsonArray{major, 0, 1, 12});

    return QJsonDocument(QJsonArray{asset}).toJson(QJsonDocument::Compact);
}

struct RawZipEntry
{
    QByteArray name;
    QByteArray data;
    qint64 declaredSize = -1;
    quint32 externalAttrs = 0;
    quint16 versionMadeBy = 20;
};

void put16(QByteArray &out, quint16 value)
{
    char bytes[2];
    qToLittleEndian(value, bytes);
    out.append(bytes, 2);
}

void put32(QByteArray &out, quint32 value)
{
    char bytes[4];
    qToLittleEndian(value, bytes);
    out.append(bytes, 4);
}

quint32 crc32(const QByteArray &data)
{
    static quint32 table[256];
    static bool ready = false;
    if (!ready) {
        for (quint32 i = 0; i < 256; ++i) {
            quint32 c = i;
            for (int k = 0; k < 8; ++k)
                c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            table[i] = c;
        }
        ready = true;
    }
    quint32 c = 0xFFFFFFFFu;
    for (const char ch : data)
        c = table[(c ^ static_cast<quint8>(ch)) & 0xFFu] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

// Stored zip builder for testing hostile names, symlinks and mismatched sizes
// that QZipWriter would otherwise normalise away.
QByteArray makeRawZip(const QList<RawZipEntry> &entries)
{
    QByteArray out;
    QByteArray central;
    for (const RawZipEntry &entry : entries) {
        const quint32 crc = crc32(entry.data);
        const quint32 size = static_cast<quint32>(
            entry.declaredSize < 0 ? entry.data.size() : entry.declaredSize);
        const quint32 offset = static_cast<quint32>(out.size());

        put32(out, 0x04034b50u);
        put16(out, 20);
        put16(out, 0);
        put16(out, 0);
        put16(out, 0);
        put16(out, 0);
        put32(out, crc);
        put32(out, static_cast<quint32>(entry.data.size()));
        put32(out, size);
        put16(out, static_cast<quint16>(entry.name.size()));
        put16(out, 0);
        out.append(entry.name);
        out.append(entry.data);

        put32(central, 0x02014b50u);
        put16(central, entry.versionMadeBy);
        put16(central, 20);
        put16(central, 0);
        put16(central, 0);
        put16(central, 0);
        put16(central, 0);
        put32(central, crc);
        put32(central, static_cast<quint32>(entry.data.size()));
        put32(central, size);
        put16(central, static_cast<quint16>(entry.name.size()));
        put16(central, 0);
        put16(central, 0);
        put16(central, 0);
        put16(central, 0);
        put32(central, entry.externalAttrs);
        put32(central, offset);
        central.append(entry.name);
    }

    const quint32 directoryOffset = static_cast<quint32>(out.size());
    out.append(central);
    put32(out, 0x06054b50u);
    put16(out, 0);
    put16(out, 0);
    put16(out, static_cast<quint16>(entries.size()));
    put16(out, static_cast<quint16>(entries.size()));
    put32(out, static_cast<quint32>(central.size()));
    put32(out, directoryOffset);
    put16(out, 0);
    return out;
}

QByteArray makeValidJreZip(const QByteArray &javaPayload)
{
    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    {
        QZipWriter writer(&buffer);
        writer.addDirectory(QStringLiteral("jdk-21.0.5+11-jre/bin"));
        const QString relExe =
            QDir(QStringLiteral("jdk-21.0.5+11-jre"))
                .relativeFilePath(JavaProvisioner::javaExecutable(QStringLiteral("jdk-21.0.5+11-jre")));
        writer.addFile(relExe, javaPayload);
        writer.addFile(QStringLiteral("jdk-21.0.5+11-jre/release"),
                       QByteArrayLiteral("JAVA_VERSION=\"21.0.5\"\n"));
        writer.close();
    }
    return buffer.data();
}

// Minimal single-thread loopback HTTP server for deterministic end-to-end tests.
class LocalHttpServer : public QObject
{
public:
    struct Route
    {
        QByteArray contentType;
        QByteArray body;
    };

    bool start()
    {
        connect(&m_server, &QTcpServer::newConnection, this, [this]() {
            while (QTcpSocket *socket = m_server.nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {
                    const QByteArray req = socket->readAll();
                    if (!req.contains("\r\n\r\n"))
                        return;
                    const QList<QByteArray> parts = req.split(' ');
                    const QByteArray path = parts.size() >= 2 ? parts.at(1) : QByteArrayLiteral("/");
                    ++requestCount;
                    if (holdOpen) {
                        heldSockets.append(socket);
                        return;
                    }
                    if (!routes.contains(path)) {
                        socket->write("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                        socket->disconnectFromHost();
                        return;
                    }
                    const Route r = routes.value(path);
                    QByteArray resp = "HTTP/1.1 200 OK\r\nContent-Type: " + r.contentType
                                      + "\r\nContent-Length: " + QByteArray::number(r.body.size())
                                      + "\r\nConnection: close\r\n\r\n";
                    resp.append(r.body);
                    socket->write(resp);
                    socket->disconnectFromHost();
                });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
        return m_server.listen(QHostAddress::LocalHost, 0);
    }

    QString urlFor(const QString &path) const
    {
        return QStringLiteral("http://127.0.0.1:%1%2").arg(m_server.serverPort()).arg(path);
    }

    ~LocalHttpServer() override
    {
        for (QTcpSocket *s : heldSockets) {
            if (s)
                s->abort();
        }
    }

    QMap<QByteArray, Route> routes;
    int requestCount = 0;
    bool holdOpen = false;
    QList<QPointer<QTcpSocket>> heldSockets;

private:
    QTcpServer m_server;
};

void seedExistingRuntime(const QString &instanceRoot, int major, const QByteArray &payload)
{
    const QString rt = JavaProvisioner::runtimeRoot(instanceRoot);
    QDir(rt).mkpath(QStringLiteral("bin"));
    QFile java(JavaProvisioner::javaExecutable(rt));
    QVERIFY(java.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(java.write(payload), payload.size());
    java.close();

    QJsonObject record;
    record.insert(QStringLiteral("javaMajor"), major);
    record.insert(QStringLiteral("javaExe"),
                  QDir(instanceRoot).relativeFilePath(JavaProvisioner::javaExecutable(rt)));
    record.insert(QStringLiteral("architecture"), JavaProvisioner::hostArchitecture());
    record.insert(QStringLiteral("imageType"), QStringLiteral("jre"));
    QFile file(QDir(instanceRoot).filePath(QStringLiteral("runtime.json")));
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(QJsonDocument(record).toJson(QJsonDocument::Compact));
    file.close();
}

// In-memory reply so the tests can serve an https package link without TLS.
class FakeNetworkReply : public QNetworkReply
{
public:
    FakeNetworkReply(const QNetworkRequest &request, const QByteArray &body,
                     QNetworkReply::NetworkError error = QNetworkReply::NoError,
                     const QString &errorString = QString(), QObject *parent = nullptr)
        : QNetworkReply(parent)
        , m_body(body)
    {
        setRequest(request);
        setUrl(request.url());
        setOperation(QNetworkAccessManager::GetOperation);
        setHeader(QNetworkRequest::ContentLengthHeader, body.size());
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute,
                     error == QNetworkReply::NoError ? 200 : 404);
        open(QIODevice::ReadOnly | QIODevice::Unbuffered);
        if (error != QNetworkReply::NoError)
            setError(error, errorString);
        QTimer::singleShot(0, this, [this]() {
            if (m_done)
                return;
            m_done = true;
            if (!m_body.isEmpty())
                emit readyRead();
            setFinished(true);
            emit finished();
        });
    }

    void abort() override
    {
        if (m_done)
            return;
        m_done = true;
        setError(QNetworkReply::OperationCanceledError, QStringLiteral("Operation canceled"));
        setFinished(true);
        emit finished();
    }

    bool isSequential() const override { return true; }

    qint64 bytesAvailable() const override
    {
        return (static_cast<qint64>(m_body.size()) - m_offset)
               + QNetworkReply::bytesAvailable();
    }

protected:
    qint64 readData(char *data, qint64 maxSize) override
    {
        if (m_offset >= m_body.size())
            return -1;
        const qint64 available = static_cast<qint64>(m_body.size()) - m_offset;
        const qint64 count = qMin(maxSize, available);
        std::memcpy(data, m_body.constData() + m_offset, static_cast<size_t>(count));
        m_offset += count;
        return count;
    }

private:
    QByteArray m_body;
    qint64 m_offset = 0;
    bool m_done = false;
};

class FakePackageNetworkManager : public QNetworkAccessManager
{
public:
    QMap<QString, QByteArray> packageRoutes;

protected:
    QNetworkReply *createRequest(Operation operation, const QNetworkRequest &request,
                                 QIODevice *outgoingData = nullptr) override
    {
        const QUrl url = request.url();
        if (url.scheme() == QLatin1String("https")
            && url.host() == QLatin1String("example.invalid")) {
            const QString path = url.path();
            if (packageRoutes.contains(path))
                return new FakeNetworkReply(request, packageRoutes.value(path),
                                            QNetworkReply::NoError, QString(), this);
            return new FakeNetworkReply(request, QByteArray(),
                                        QNetworkReply::ContentNotFoundError,
                                        QStringLiteral("no package route"), this);
        }
        return QNetworkAccessManager::createRequest(operation, request, outgoingData);
    }
};

} // namespace

class TestJavaProvisioning : public QObject
{
    Q_OBJECT

private slots:
    void metadataUrlCarriesTheRequest();
    void selectPackagePicksTheMatchingMajor();
    void selectPackageRejectsBadEntries();
    void selectPackageRejectsNonArray();
    void verifySha256MatchesContent();
    void extractArchiveRoundTrips();
    void extractArchiveMarksUnixExecutables();
    void extractArchiveNeverEscapesDestination();
    void extractArchiveRejectsSymlinkAndOversizedEntry();
    void runtimePathsAreInsideTheInstance();
    void isProvisionedNeedsASafeRecord();
    void probeRuntimeRejectsInvalidTargets();
    void provisionsRuntimeEndToEndAndIsIdempotent();
    void metadataSizeDriftStillProvisions();
    void checksumMismatchPreservesExistingRuntime();
    void failedProbePreservesExistingRuntime();
    void recordWriteFailureFailsProvisioning();
    void cancelAbortsInFlightRequestCleanly();
};

void TestJavaProvisioning::metadataUrlCarriesTheRequest()
{
    const QString url = JavaProvisioner::metadataUrl(25, QStringLiteral("x64"),
                                                     QStringLiteral("jre"));
    QVERIFY(url.contains(QStringLiteral("java_version=25")));
    QVERIFY(url.contains(QStringLiteral("arch=x64")));
    QVERIFY(url.contains(QStringLiteral("java_package_type=jre")));
    QVERIFY(url.contains(QStringLiteral("os=%1").arg(JavaProvisioner::hostOs())));
    QVERIFY(url.startsWith(QStringLiteral("https://api.azul.com/")));
    QVERIFY(url.contains(QStringLiteral("javafx_bundled=false")));
#ifdef Q_OS_WIN
    QVERIFY(url.contains(QStringLiteral("os=win")));
#elif defined(Q_OS_MACOS)
    QVERIFY(url.contains(QStringLiteral("os=macos")));
#else
    QVERIFY(url.contains(QStringLiteral("os=linux")));
#endif

    const QString injected = JavaProvisioner::metadataUrl(
        25, QStringLiteral("x64&evil=1"), QStringLiteral("jre#frag"));
    QVERIFY(!injected.contains(QStringLiteral("&evil=1")));
    QVERIFY(!injected.contains(QStringLiteral("jre#frag")));
    QVERIFY(injected.contains(QStringLiteral("arch=x64%26evil%3D1")));
    QVERIFY(injected.contains(QStringLiteral("java_package_type=jre%23frag")));
}

void TestJavaProvisioning::selectPackagePicksTheMatchingMajor()
{
    const QString checksum = QString::fromLatin1(sha256Hex("archive"));
    const QByteArray wrongMajor = metadataWith(17, checksum);
    const QByteArray rightMajor = metadataWith(21, checksum);
    QJsonArray combined;
    combined.append(QJsonDocument::fromJson(wrongMajor).array().first());
    combined.append(QJsonDocument::fromJson(rightMajor).array().first());

    const JavaProvisioner::Package package =
        JavaProvisioner::selectPackage(QJsonDocument(combined).toJson(), 21);

    QVERIFY(package.isValid());
    QCOMPARE(package.checksum, checksum);
    QCOMPARE(package.semver, QStringLiteral("21.0.1.12"));
    QCOMPARE(package.size, 1024);
    QVERIFY(package.link.endsWith(QStringLiteral("jre-21.zip")));
}

void TestJavaProvisioning::selectPackageRejectsBadEntries()
{
    const QString goodSha = QString::fromLatin1(sha256Hex("archive"));
    QVERIFY(!JavaProvisioner::selectPackage(metadataWith(21, QStringLiteral("deadbeef")), 21)
                 .isValid());
    QVERIFY(!JavaProvisioner::selectPackage(
                 metadataWith(21, goodSha, QStringLiteral("http://evil.invalid/jre.zip")), 21)
                 .isValid());
    QVERIFY(!JavaProvisioner::selectPackage(
                 metadataWith(21, goodSha, QStringLiteral("http://127.0.0.1/jre.zip")), 21)
                 .isValid());
    QVERIFY(!JavaProvisioner::selectPackage(
                 metadataWith(21, goodSha, QStringLiteral("file:///C:/jre.zip")), 21)
                 .isValid());
    QVERIFY(!JavaProvisioner::selectPackage(
                 metadataWith(21, goodSha, QStringLiteral("https://example.invalid/jre.zip"), -5),
                 21)
                 .isValid());
    QVERIFY(!JavaProvisioner::selectPackage(
                 metadataWith(21, goodSha, QStringLiteral("https://example.invalid/jre.zip"), 0),
                 21)
                 .isValid());
    QVERIFY(!JavaProvisioner::selectPackage(
                 metadataWith(21, goodSha, QStringLiteral("https://example.invalid/jre.zip"),
                              1024LL * 1024 * 1024),
                 21)
                 .isValid());
    QVERIFY(!JavaProvisioner::selectPackage(
                 QByteArrayLiteral("[{\"version\": "), 21)
                 .isValid());
}

void TestJavaProvisioning::selectPackageRejectsNonArray()
{
    const JavaProvisioner::Package package =
        JavaProvisioner::selectPackage(QByteArrayLiteral("{\"error\":\"nope\"}"), 21);
    QVERIFY(!package.isValid());
}

void TestJavaProvisioning::verifySha256MatchesContent()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("archive.zip"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("payload");
    file.close();

    QVERIFY(JavaProvisioner::verifySha256(path, QString::fromLatin1(sha256Hex("payload"))));
    QVERIFY(JavaProvisioner::verifySha256(
        path, QString::fromLatin1(sha256Hex("payload")).toUpper()));
    QVERIFY(!JavaProvisioner::verifySha256(path, QString::fromLatin1(sha256Hex("other"))));
    QVERIFY(!JavaProvisioner::verifySha256(path, QString()));
    QVERIFY(!JavaProvisioner::verifySha256(dir.filePath(QStringLiteral("missing")),
                                           QString::fromLatin1(sha256Hex("payload"))));
}

void TestJavaProvisioning::extractArchiveRoundTrips()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString archivePath = dir.filePath(QStringLiteral("runtime.zip"));

    {
        QZipWriter writer(archivePath);
        QVERIFY(writer.isWritable());
        writer.addDirectory(QStringLiteral("jdk-21/bin"));
        writer.addFile(QStringLiteral("jdk-21/bin/java.exe"), QByteArrayLiteral("binary"));
        writer.addFile(QStringLiteral("jdk-21/release"), QByteArrayLiteral("JAVA_VERSION=21"));
        writer.close();
    }

    const QString destination = dir.filePath(QStringLiteral("out"));
    QString error;
    QVERIFY2(JavaProvisioner::extractArchive(archivePath, destination, &error),
             qPrintable(error));

    QFile java(QDir(destination).filePath(QStringLiteral("jdk-21/bin/java.exe")));
    QVERIFY(java.open(QIODevice::ReadOnly));
    QCOMPARE(java.readAll(), QByteArrayLiteral("binary"));
}

void TestJavaProvisioning::extractArchiveMarksUnixExecutables()
{
#ifdef Q_OS_WIN
    QSKIP("POSIX executable bits are not meaningful on Windows");
#else
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString archivePath = dir.filePath(QStringLiteral("runtime.zip"));

    {
        QZipWriter writer(archivePath);
        QVERIFY(writer.isWritable());
        writer.addDirectory(QStringLiteral("jdk-21/bin"));
        writer.addFile(QStringLiteral("jdk-21/bin/java"), QByteArrayLiteral("binary"));
        writer.close();
    }

    const QString destination = dir.filePath(QStringLiteral("out"));
    QString error;
    QVERIFY2(JavaProvisioner::extractArchive(archivePath, destination, &error),
             qPrintable(error));

    const QFileInfo extracted(QDir(destination).filePath(QStringLiteral("jdk-21/bin/java")));
    QVERIFY(extracted.exists());
    QVERIFY(extracted.isExecutable());
    QVERIFY(extracted.permissions().testFlag(QFileDevice::ExeOwner));
#endif
}

void TestJavaProvisioning::extractArchiveNeverEscapesDestination()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QList<QByteArray> hostileNames = {
        QByteArrayLiteral("a/../../escaped.txt"),
        QByteArrayLiteral("a\\..\\..\\escaped2.txt"),
        QByteArrayLiteral("C:/abs.txt"),
        QByteArrayLiteral("/etc/passwd"),
    };

    for (const QByteArray &name : hostileNames) {
        const QString archivePath = dir.filePath(QStringLiteral("evil.zip"));
        QFile f(archivePath);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(makeRawZip({{name, QByteArrayLiteral("pwned")}}));
        f.close();

        const QString destination = dir.filePath(QStringLiteral("out"));
        QDir(destination).removeRecursively();
        QString error;
        QVERIFY2(!JavaProvisioner::extractArchive(archivePath, destination, &error),
                 name.constData());
        QVERIFY(!error.isEmpty());
        QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("escaped.txt"))));
        QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("escaped2.txt"))));
        QVERIFY(!QFileInfo::exists(QDir(destination).filePath(QStringLiteral("escaped.txt"))));
    }
}

void TestJavaProvisioning::extractArchiveRejectsSymlinkAndOversizedEntry()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    // POSIX S_IFLNK (0120777 << 16) with UNIX creator (3 << 8).
    {
        const QString archivePath = dir.filePath(QStringLiteral("symlink.zip"));
        QFile f(archivePath);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(makeRawZip({{QByteArrayLiteral("jdk-21/bin/java"),
                             QByteArrayLiteral("/etc/passwd"),
                             -1,
                             static_cast<quint32>(0120777u) << 16,
                             static_cast<quint16>(3u << 8)}}));
        f.close();

        QString error;
        QVERIFY(!JavaProvisioner::extractArchive(archivePath, dir.filePath(QStringLiteral("symout")),
                                                 &error));
        QVERIFY(error.contains(QStringLiteral("symbolic link"), Qt::CaseInsensitive));
    }

    // Oversized declared uncompressed size (> 256 MiB entry cap).
    {
        const QString archivePath = dir.filePath(QStringLiteral("bomb.zip"));
        QFile f(archivePath);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(makeRawZip({{QByteArrayLiteral("jdk-21/lib/huge"),
                             QByteArrayLiteral("x"),
                             300LL * 1024 * 1024}}));
        f.close();

        QString error;
        QVERIFY(!JavaProvisioner::extractArchive(archivePath, dir.filePath(QStringLiteral("bombout")),
                                                 &error));
        QVERIFY(error.contains(QStringLiteral("large"), Qt::CaseInsensitive));
    }

    // Truncated / mismatched declared size.
    {
        const QString archivePath = dir.filePath(QStringLiteral("trunc.zip"));
        QFile f(archivePath);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(makeRawZip({{QByteArrayLiteral("jdk-21/release"),
                             QByteArrayLiteral("ab"),
                             100}}));
        f.close();

        QString error;
        QVERIFY(!JavaProvisioner::extractArchive(archivePath, dir.filePath(QStringLiteral("truncout")),
                                                 &error));
        QVERIFY(!error.isEmpty());
    }
}

void TestJavaProvisioning::runtimePathsAreInsideTheInstance()
{
    const QString root = QStringLiteral("C:/instances/server-a");
    const QString runtime = JavaProvisioner::runtimeRoot(root);
    QCOMPARE(runtime, QStringLiteral("C:/instances/server-a/runtime"));

    const QString javaExe = JavaProvisioner::javaExecutable(runtime);
#ifdef Q_OS_WIN
    QCOMPARE(javaExe, QStringLiteral("C:/instances/server-a/runtime/bin/java.exe"));
#else
    QCOMPARE(javaExe, QStringLiteral("C:/instances/server-a/runtime/bin/java"));
#endif
}

void TestJavaProvisioning::isProvisionedNeedsASafeRecord()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QVERIFY(!JavaProvisioner::isProvisioned(dir.path(), 21));

    const QString rt = JavaProvisioner::runtimeRoot(dir.path());
    QDir(rt).mkpath(QStringLiteral("bin"));
    const QString exe = JavaProvisioner::javaExecutable(rt);
    QFile java(exe);
    QVERIFY(java.open(QIODevice::WriteOnly));
    java.close();

    const QString recordPath = dir.filePath(QStringLiteral("runtime.json"));
    const auto writeRecord = [&recordPath](int major, const QString &javaExe,
                                           const QString &architecture,
                                           const QString &imageType) {
        QJsonObject record;
        record.insert(QStringLiteral("javaMajor"), major);
        record.insert(QStringLiteral("javaExe"), javaExe);
        record.insert(QStringLiteral("architecture"), architecture);
        record.insert(QStringLiteral("imageType"), imageType);
        QFile file(recordPath);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(QJsonDocument(record).toJson(QJsonDocument::Compact));
        file.close();
    };

    const QString relExe = QDir(dir.path()).relativeFilePath(exe);
    const QString hostArch = JavaProvisioner::hostArchitecture();
    const QString jre = QStringLiteral("jre");
    writeRecord(21, relExe, hostArch, jre);
    QVERIFY(JavaProvisioner::isProvisioned(dir.path(), 21));
    QVERIFY(!JavaProvisioner::isProvisioned(dir.path(), 17));

    writeRecord(21, relExe, QStringLiteral("mismatched-arch"), jre);
    QVERIFY(!JavaProvisioner::isProvisioned(dir.path(), 21));
    writeRecord(21, relExe, hostArch, QStringLiteral("jdk"));
    QVERIFY(!JavaProvisioner::isProvisioned(dir.path(), 21));

    // Unsafe or escaping paths in runtime.json must never be accepted.
    writeRecord(21, QStringLiteral("../outside.exe"), hostArch, jre);
    QVERIFY(!JavaProvisioner::isProvisioned(dir.path(), 21));

    writeRecord(21, exe, hostArch, jre); // absolute path
    QVERIFY(!JavaProvisioner::isProvisioned(dir.path(), 21));

    writeRecord(21, QStringLiteral("runtime/bin"), hostArch, jre); // directory, not file
    QVERIFY(!JavaProvisioner::isProvisioned(dir.path(), 21));
}

void TestJavaProvisioning::probeRuntimeRejectsInvalidTargets()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    JavaVersion ver;
    QVERIFY(!JavaProvisioner::probeRuntime(dir.filePath(QStringLiteral("missing")), &ver));
    QVERIFY(!JavaProvisioner::probeRuntime(dir.path(), &ver));

    const QString textFile = dir.filePath(QStringLiteral("not-java.txt"));
    QFile f(textFile);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("openjdk version \"21.0.5\"");
    f.close();
    QVERIFY(!JavaProvisioner::probeRuntime(textFile, &ver));

#ifdef Q_OS_WIN
    const QString failingExe = QStringLiteral("C:/Windows/System32/where.exe");
    if (QFileInfo::exists(failingExe))
        QVERIFY(!JavaProvisioner::probeRuntime(failingExe, &ver));
#else
    QVERIFY(!JavaProvisioner::probeRuntime(QStringLiteral("/bin/false"), &ver));
#endif
}

void TestJavaProvisioning::provisionsRuntimeEndToEndAndIsIdempotent()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString instanceRoot = dir.filePath(QStringLiteral("survival"));

    const QByteArray zipBytes = makeValidJreZip(QByteArrayLiteral("fake-jre-21"));
    const QString checksum = QString::fromLatin1(sha256Hex(zipBytes));

    LocalHttpServer server;
    QVERIFY(server.start());
    server.routes.insert(QByteArrayLiteral("/assets"),
                         {QByteArrayLiteral("application/json"),
                          metadataWith(21, checksum, QString(), zipBytes.size())});

    FakePackageNetworkManager nam;
    nam.packageRoutes.insert(QStringLiteral("/jre-21.zip"), zipBytes);
    JavaProvisioner provisioner(&nam);
    int probeCalls = 0;
    provisioner.setProbeForTesting([&probeCalls](const QString &exe, JavaVersion *version) {
        ++probeCalls;
        if (!QFileInfo(exe).isFile())
            return false;
        if (version) {
            version->major = 21;
            version->minor = 0;
            version->patch = 5;
        }
        return true;
    });

    QSignalSpy finishedSpy(&provisioner, &JavaProvisioner::finished);
    QSignalSpy failedSpy(&provisioner, &JavaProvisioner::failed);

    JavaProvisioner::Request req;
    req.instanceRoot = instanceRoot;
    req.javaMajor = 21;
    req.metadataUrl = server.urlFor(QStringLiteral("/assets"));
    provisioner.start(req);

    QTRY_VERIFY_WITH_TIMEOUT(finishedSpy.count() == 1 || failedSpy.count() == 1, 5000);
    QVERIFY2(failedSpy.isEmpty(),
             failedSpy.isEmpty() ? "" : qPrintable(failedSpy.first().at(1).toString()));
    QCOMPARE(finishedSpy.count(), 1);
    QCOMPARE(probeCalls, 1);
    QVERIFY(!provisioner.isRunning());
    QVERIFY(JavaProvisioner::isProvisioned(instanceRoot, 21));
    QVERIFY(!QFileInfo::exists(QDir(instanceRoot).filePath(QStringLiteral("runtime-download.zip"))));
    QVERIFY(!QFileInfo::exists(QDir(instanceRoot).filePath(QStringLiteral("runtime-staging"))));

    const QString expectedExe =
        JavaProvisioner::javaExecutable(JavaProvisioner::runtimeRoot(instanceRoot));
    QCOMPARE(QDir::cleanPath(finishedSpy.first().at(1).toString()),
             QDir::cleanPath(expectedExe));

    // Second start must be a synchronous no-op with zero HTTP traffic.
    const int countBefore = server.requestCount;
    provisioner.start(req);
    QCOMPARE(finishedSpy.count(), 2);
    QCOMPARE(server.requestCount, countBefore);
}

void TestJavaProvisioning::metadataSizeDriftStillProvisions()
{
    // Azul's metadata "size" is not byte-exact: for zulu25.38.201-ca-jre25
    // win x64 it declared 58634200 while the CDN served 58634229 bytes (the
    // older 25.0.3 was 31 bytes shorter than declared); the SHA-256 matched
    // both times. The download must trust the checksum, not the declared size.
    const QByteArray zipBytes = makeValidJreZip(QByteArrayLiteral("fake-jre-25"));
    const QString checksum = QString::fromLatin1(sha256Hex(zipBytes));
    const QList<qint64> declaredSizes = { zipBytes.size() + 29, zipBytes.size() - 31 };

    for (const qint64 declared : declaredSizes) {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString instanceRoot = dir.filePath(QStringLiteral("survival"));

        LocalHttpServer server;
        QVERIFY(server.start());
        server.routes.insert(QByteArrayLiteral("/assets"),
                             {QByteArrayLiteral("application/json"),
                              metadataWith(25, checksum, QString(), declared)});

        FakePackageNetworkManager nam;
        nam.packageRoutes.insert(QStringLiteral("/jre-25.zip"), zipBytes);
        JavaProvisioner provisioner(&nam);
        provisioner.setProbeForTesting([](const QString &exe, JavaVersion *version) {
            if (!QFileInfo(exe).isFile())
                return false;
            if (version)
                version->major = 25;
            return true;
        });

        QSignalSpy finishedSpy(&provisioner, &JavaProvisioner::finished);
        QSignalSpy failedSpy(&provisioner, &JavaProvisioner::failed);

        JavaProvisioner::Request req;
        req.instanceRoot = instanceRoot;
        req.javaMajor = 25;
        req.metadataUrl = server.urlFor(QStringLiteral("/assets"));
        provisioner.start(req);

        QTRY_VERIFY_WITH_TIMEOUT(finishedSpy.count() == 1 || failedSpy.count() == 1, 5000);
        QVERIFY2(failedSpy.isEmpty(),
                 failedSpy.isEmpty() ? "" : qPrintable(failedSpy.first().at(1).toString()));
        QCOMPARE(finishedSpy.count(), 1);
        QVERIFY(JavaProvisioner::isProvisioned(instanceRoot, 25));
    }
}

void TestJavaProvisioning::checksumMismatchPreservesExistingRuntime()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString instanceRoot = dir.filePath(QStringLiteral("survival"));
    seedExistingRuntime(instanceRoot, 17, QByteArrayLiteral("old-jre-17"));

    const QByteArray zipBytes = makeValidJreZip(QByteArrayLiteral("new-jre-21"));
    const QString wrongChecksum = QString::fromLatin1(sha256Hex("different-bytes"));

    LocalHttpServer server;
    QVERIFY(server.start());
    server.routes.insert(QByteArrayLiteral("/assets"),
                         {QByteArrayLiteral("application/json"),
                          metadataWith(21, wrongChecksum, QString(), zipBytes.size())});

    FakePackageNetworkManager nam;
    nam.packageRoutes.insert(QStringLiteral("/jre-21.zip"), zipBytes);
    JavaProvisioner provisioner(&nam);
    QSignalSpy finishedSpy(&provisioner, &JavaProvisioner::finished);
    QSignalSpy failedSpy(&provisioner, &JavaProvisioner::failed);

    JavaProvisioner::Request req;
    req.instanceRoot = instanceRoot;
    req.javaMajor = 21;
    req.metadataUrl = server.urlFor(QStringLiteral("/assets"));
    provisioner.start(req);

    QTRY_VERIFY_WITH_TIMEOUT(failedSpy.count() == 1 || finishedSpy.count() == 1, 5000);
    QCOMPARE(finishedSpy.count(), 0);
    QCOMPARE(failedSpy.count(), 1);
    QVERIFY(failedSpy.first().at(1).toString().contains(QStringLiteral("checksum")));
    QVERIFY(!provisioner.isRunning());

    // Existing runtime and record must stay intact.
    QVERIFY(JavaProvisioner::isProvisioned(instanceRoot, 17));
    QFile oldExe(JavaProvisioner::javaExecutable(JavaProvisioner::runtimeRoot(instanceRoot)));
    QVERIFY(oldExe.open(QIODevice::ReadOnly));
    QCOMPARE(oldExe.readAll(), QByteArrayLiteral("old-jre-17"));
}

void TestJavaProvisioning::failedProbePreservesExistingRuntime()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString instanceRoot = dir.filePath(QStringLiteral("survival"));
    seedExistingRuntime(instanceRoot, 17, QByteArrayLiteral("old-jre-17"));

    const QByteArray zipBytes = makeValidJreZip(QByteArrayLiteral("broken-jre-21"));
    const QString checksum = QString::fromLatin1(sha256Hex(zipBytes));

    LocalHttpServer server;
    QVERIFY(server.start());
    server.routes.insert(QByteArrayLiteral("/assets"),
                         {QByteArrayLiteral("application/json"),
                          metadataWith(21, checksum, QString(), zipBytes.size())});

    FakePackageNetworkManager nam;
    nam.packageRoutes.insert(QStringLiteral("/jre-21.zip"), zipBytes);
    JavaProvisioner provisioner(&nam);
    provisioner.setProbeForTesting([](const QString &, JavaVersion *version) {
        if (version)
            version->major = 17; // wrong major version reported by probe
        return true;
    });

    QSignalSpy finishedSpy(&provisioner, &JavaProvisioner::finished);
    QSignalSpy failedSpy(&provisioner, &JavaProvisioner::failed);

    JavaProvisioner::Request req;
    req.instanceRoot = instanceRoot;
    req.javaMajor = 21;
    req.metadataUrl = server.urlFor(QStringLiteral("/assets"));
    provisioner.start(req);

    QTRY_VERIFY_WITH_TIMEOUT(failedSpy.count() == 1 || finishedSpy.count() == 1, 5000);
    QCOMPARE(finishedSpy.count(), 0);
    QCOMPARE(failedSpy.count(), 1);
    QVERIFY(failedSpy.first().at(1).toString().contains(QStringLiteral("expected 21")));
    QVERIFY(!QFileInfo::exists(QDir(instanceRoot).filePath(QStringLiteral("runtime-staging"))));

    // Existing runtime and record must stay intact.
    QVERIFY(JavaProvisioner::isProvisioned(instanceRoot, 17));
    QFile oldExe(JavaProvisioner::javaExecutable(JavaProvisioner::runtimeRoot(instanceRoot)));
    QVERIFY(oldExe.open(QIODevice::ReadOnly));
    QCOMPARE(oldExe.readAll(), QByteArrayLiteral("old-jre-17"));
}

void TestJavaProvisioning::recordWriteFailureFailsProvisioning()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString instanceRoot = dir.filePath(QStringLiteral("survival"));
    QVERIFY(QDir().mkpath(instanceRoot));

    // A directory in place of runtime.json makes the atomic record write fail.
    QVERIFY(QDir().mkpath(QDir(instanceRoot).filePath(QStringLiteral("runtime.json"))));

    const QByteArray zipBytes = makeValidJreZip(QByteArrayLiteral("fake-jre-21"));
    const QString checksum = QString::fromLatin1(sha256Hex(zipBytes));

    LocalHttpServer server;
    QVERIFY(server.start());
    server.routes.insert(QByteArrayLiteral("/assets"),
                         {QByteArrayLiteral("application/json"),
                          metadataWith(21, checksum, QString(), zipBytes.size())});

    FakePackageNetworkManager nam;
    nam.packageRoutes.insert(QStringLiteral("/jre-21.zip"), zipBytes);
    JavaProvisioner provisioner(&nam);
    provisioner.setProbeForTesting([](const QString &, JavaVersion *version) {
        if (version)
            version->major = 21;
        return true;
    });

    QSignalSpy finishedSpy(&provisioner, &JavaProvisioner::finished);
    QSignalSpy failedSpy(&provisioner, &JavaProvisioner::failed);

    JavaProvisioner::Request req;
    req.instanceRoot = instanceRoot;
    req.javaMajor = 21;
    req.metadataUrl = server.urlFor(QStringLiteral("/assets"));
    provisioner.start(req);

    QTRY_VERIFY_WITH_TIMEOUT(failedSpy.count() == 1 || finishedSpy.count() == 1, 5000);
    QCOMPARE(finishedSpy.count(), 0);
    QCOMPARE(failedSpy.count(), 1);
    QVERIFY(failedSpy.first().at(1).toString().contains(QStringLiteral("record")));
    QVERIFY(!QFileInfo::exists(JavaProvisioner::runtimeRoot(instanceRoot)));
    QVERIFY(!provisioner.isRunning());
}

void TestJavaProvisioning::cancelAbortsInFlightRequestCleanly()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString instanceRoot = dir.filePath(QStringLiteral("survival"));

    LocalHttpServer server;
    server.holdOpen = true;
    QVERIFY(server.start());

    QNetworkAccessManager nam;
    JavaProvisioner provisioner(&nam);
    QSignalSpy finishedSpy(&provisioner, &JavaProvisioner::finished);
    QSignalSpy failedSpy(&provisioner, &JavaProvisioner::failed);

    JavaProvisioner::Request req;
    req.instanceRoot = instanceRoot;
    req.javaMajor = 21;
    req.metadataUrl = server.urlFor(QStringLiteral("/assets"));
    provisioner.start(req);

    QVERIFY(provisioner.isRunning());
    QTRY_VERIFY_WITH_TIMEOUT(server.requestCount == 1, 5000);

    provisioner.cancel();
    QVERIFY(!provisioner.isRunning());
    QTest::qWait(50);
    QCOMPARE(finishedSpy.count(), 0);
    QCOMPARE(failedSpy.count(), 0);
}

QTEST_MAIN(TestJavaProvisioning)
#include "test_java_provisioning.moc"
