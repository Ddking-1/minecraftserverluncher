// SPDX-License-Identifier: GPL-3.0-only
// Project-owned launcher core. Provisions a per-instance Java runtime from the
// official Azul Zulu release metadata.
#pragma once

#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>

#include "launch/java/JavaVersion.h"

class QFile;
class QNetworkAccessManager;
class QNetworkReply;

// Downloads one JRE archive for an instance, verifies it against the checksum
// published in the same metadata document, extracts it under the instance root
// and probes the result with `java -version`. Nothing is trusted from the
// archive name or size: only a file whose SHA-256 matches the metadata is
// extracted, and every archive entry name goes through PathGuards.
//
// The runtime lives inside the instance, so two servers that need different
// Java majors never share a runtime and a failed provisioning leaves the
// previous runtime untouched until the new one has been probed.
class JavaProvisioner : public QObject
{
    Q_OBJECT
public:
    using ProbeFn = std::function<bool(const QString &javaExe, JavaVersion *version)>;

    struct Request
    {
        QString instanceRoot;
        int javaMajor = 21;
        QString architecture = hostArchitecture();
        QString imageType = QStringLiteral("jre");
        // Optional override (must be https or loopback http). Empty uses the
        // official Azul Zulu endpoint built by metadataUrl().
        QString metadataUrl;
    };

    // One downloadable archive as described by the Azul Zulu metadata.
    struct Package
    {
        QString link;
        QString checksum; // lowercase sha256 hex
        // Declared in the metadata, informational only: Azul's "size" is not
        // byte-exact, so it is never enforced against the downloaded bytes.
        qint64 size = 0;
        QString releaseName;
        QString semver;

        bool isValid() const { return !link.isEmpty() && checksum.size() == 64; }
    };

    explicit JavaProvisioner(QNetworkAccessManager *network, QObject *parent = nullptr);
    ~JavaProvisioner() override;

    // The caller connects to finished/failed before calling start: an already
    // provisioned runtime emits finished synchronously.
    void start(const Request &request);
    void cancel();

    bool isRunning() const;
    QString instanceRoot() const;

    // Overrides the `java -version` probe in tests that use synthetic archives.
    void setProbeForTesting(ProbeFn probe);

    static QString hostOs();
    static QString hostArchitecture();

    // Azul Zulu package endpoint for one feature release.
    static QString metadataUrl(int javaMajor, const QString &architecture,
                               const QString &imageType);

    // Picks the first archive in the metadata array whose declared major matches
    // and whose checksum is a full sha256. Returns an invalid Package otherwise.
    static Package selectPackage(const QByteArray &metadata, int javaMajor);

    // <instanceRoot>/runtime
    static QString runtimeRoot(const QString &instanceRoot);
    // <runtimeRoot>/bin/java.exe on Windows, <runtimeRoot>/bin/java elsewhere.
    static QString javaExecutable(const QString &runtimeRoot);

    // Streams the file through SHA-256 and compares case-insensitively.
    static bool verifySha256(const QString &filePath, const QString &expectedHex);

    // Extracts a ZIP archive into destination. Entries that are absolute, carry
    // a drive or stream colon, contain "..", use backslashes, are symlinks,
    // exceed entry/total caps, or resolve outside destination are rejected and
    // reported through error. Directory entries are created.
    static bool extractArchive(const QString &archivePath, const QString &destination,
                               QString *error);

    // True when runtime.json records this major and the recorded java binary is
    // inside runtime/ and still present on disk.
    static bool isProvisioned(const QString &instanceRoot, int javaMajor);

    // Runs `<javaExe> -version` and parses the reported version.
    static bool probeRuntime(const QString &javaExe, JavaVersion *version);

signals:
    void finished(const QString &instanceRoot, const QString &javaExe);
    void failed(const QString &instanceRoot, const QString &reason);
    void progress(const QString &instanceRoot, const QString &message);

private:
    void fetchMetadata();
    void onMetadata(bool ok, const QByteArray &body, const QString &error);
    void downloadArchive();
    void onDownloadReadyRead(QNetworkReply *reply, quint64 generation);
    void onDownloadFinished(QNetworkReply *reply, quint64 generation);
    void installArchive();
    void finishWithError(const QString &reason);
    bool writeRecord(const Package &package);
    void cleanup();

    QNetworkAccessManager *m_network;
    QPointer<QNetworkReply> m_reply;
    Request m_request;
    Package m_package;
    QString m_archivePath;
    QFile *m_archiveFile = nullptr;
    qint64 m_downloadedBytes = 0;
    quint64 m_generation = 0;
    ProbeFn m_probe;
    bool m_running = false;
};
