// SPDX-License-Identifier: GPL-3.0-only
// Native extraction: the native jars ResolveLibraries resolved must land in the
// natives dir, and a hostile archive must not be able to write outside it.
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QBuffer>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QUrl>
#include <QtEndian>
#include <QtCore/private/qzipwriter_p.h>

#include "launch/LaunchTask.h"
#include "launch/NativePlatform.h"
#include "launch/steps/ExtractNatives.h"
#include "launch/steps/ResolveLibraries.h"
#include "minecraft/MinecraftInstance.h"

#include <cstdio>

static int failures = 0;
static void check(bool cond, const char *msg)
{
    if (!cond) {
        std::fprintf(stderr, "FAIL: %s\n", msg);
        ++failures;
    }
}

namespace {

constexpr qint64 kSizeCapBytes = 64 * 1024 * 1024;

bool writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    const bool ok = f.write(data) == data.size();
    f.close();
    return ok;
}

QString sha1Of(const QByteArray &data)
{
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha1).toHex());
}

// A jar built with Qt's own writer. QZipWriter normalises entry names, so this
// is only usable for well-formed archives (see rawZipBytes below).
QByteArray zipBytes(const QList<QPair<QString, QByteArray>> &entries)
{
    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    {
        QZipWriter writer(&buffer);
        writer.setCompressionPolicy(QZipWriter::NeverCompress);
        for (const auto &entry : entries)
            writer.addFile(entry.first, entry.second);
        writer.close();
    }
    return buffer.data();
}

struct RawEntry
{
    QByteArray name;
    QByteArray data;
    // -1 means "declare data.size()". Anything else lets a test lie about the
    // uncompressed size, which is what the extraction cap must check.
    qint64 declaredSize = -1;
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

// A stored (uncompressed) zip written byte by byte. This is the only way to get
// a hostile entry name into a jar: QZipWriter strips it, and QZipReader
// normalises "../../evil.dll" down to "evil.dll". A name like
// "a/../../evil.dll" survives both, so the traversal guard is what must stop it.
QByteArray rawZipBytes(const QList<RawEntry> &entries)
{
    QByteArray out;
    QByteArray central;
    for (const RawEntry &entry : entries) {
        const quint32 crc = crc32(entry.data);
        const quint32 size = static_cast<quint32>(entry.declaredSize < 0 ? entry.data.size()
                                                                       : entry.declaredSize);
        const quint32 offset = static_cast<quint32>(out.size());

        put32(out, 0x04034b50u);
        put16(out, 20);            // version needed
        put16(out, 0);             // flags
        put16(out, 0);             // method: stored
        put16(out, 0);             // time
        put16(out, 0);             // date
        put32(out, crc);
        put32(out, size);          // compressed size
        put32(out, size);          // uncompressed size
        put16(out, static_cast<quint16>(entry.name.size()));
        put16(out, 0);             // extra length
        out.append(entry.name);
        out.append(entry.data);

        put32(central, 0x02014b50u);
        put16(central, 20);        // version made by
        put16(central, 20);        // version needed
        put16(central, 0);         // flags
        put16(central, 0);         // method
        put16(central, 0);         // time
        put16(central, 0);         // date
        put32(central, crc);
        put32(central, size);
        put32(central, size);
        put16(central, static_cast<quint16>(entry.name.size()));
        put16(central, 0);         // extra length
        put16(central, 0);         // comment length
        put16(central, 0);         // disk number
        put16(central, 0);         // internal attrs
        put32(central, 0);         // external attrs
        put32(central, offset);
        central.append(entry.name);
    }

    const quint32 directoryOffset = static_cast<quint32>(out.size());
    out.append(central);
    put32(out, 0x06054b50u);
    put16(out, 0);                                         // this disk
    put16(out, 0);                                         // disk with directory
    put16(out, static_cast<quint16>(entries.size()));      // entries on this disk
    put16(out, static_cast<quint16>(entries.size()));      // total entries
    put32(out, static_cast<quint32>(central.size()));
    put32(out, directoryOffset);
    put16(out, 0);                                         // comment length
    return out;
}

struct LibSpec
{
    QString relPath;
    QByteArray jarBytes;
    bool natives = true;
};

struct PipelineResult
{
    bool resolveOk = false;
    QString resolveFailure;
    bool extractOk = false;
    QString extractFailure;
    QStringList nativeJars;
    QStringList logs;
};

// Runs the two steps in pipeline order for one instance, the way
// createLaunchTask() does: ResolveLibraries publishes, ExtractNatives consumes.
PipelineResult runPipeline(MinecraftInstance &instance, const QString &srcRoot,
                           const QList<LibSpec> &libs)
{
    PipelineResult result;

    QJsonArray libraries;
    for (const LibSpec &lib : libs) {
        const QString srcPath = QDir(srcRoot).filePath(lib.relPath);
        if (!writeFile(srcPath, lib.jarBytes)) {
            result.resolveFailure = QStringLiteral("test could not write %1").arg(srcPath);
            return result;
        }
        QJsonObject entry;
        entry.insert(QStringLiteral("path"), lib.relPath);
        entry.insert(QStringLiteral("sha1"), sha1Of(lib.jarBytes));
        entry.insert(QStringLiteral("url"), QUrl::fromLocalFile(srcPath).toString());
        entry.insert(QStringLiteral("classpath"), false);
        if (lib.natives)
            entry.insert(QStringLiteral("natives"), true);
        libraries.append(entry);
    }

    QJsonObject version;
    version.insert(QStringLiteral("libraries"), libraries);
    if (!writeFile(instance.instanceRoot() + QStringLiteral("/version.json"),
                   QJsonDocument(version).toJson(QJsonDocument::Compact))) {
        result.resolveFailure = QStringLiteral("test could not write version.json");
        return result;
    }

    ResolveLibraries resolver(nullptr, &instance);
    QObject::connect(&resolver, &ResolveLibraries::readyForLaunch,
                     [&result]() { result.resolveOk = true; });
    QObject::connect(&resolver, &ResolveLibraries::failed,
                     [&result](const QString &reason) { result.resolveFailure = reason; });
    resolver.executeTask();
    result.nativeJars = resolver.nativeJars();

    ExtractNatives extractor(nullptr, &instance, &resolver);
    QObject::connect(&extractor, &ExtractNatives::readyForLaunch,
                     [&result]() { result.extractOk = true; });
    QObject::connect(&extractor, &ExtractNatives::failed,
                     [&result](const QString &reason) { result.extractFailure = reason; });
    QObject::connect(&extractor, &ExtractNatives::logLine,
                     [&result](const QString &line) { result.logs << line; });
    extractor.executeTask();
    return result;
}

QStringList filesUnder(const QString &root)
{
    QStringList paths;
    QDirIterator it(root, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext())
        paths << QDir::fromNativeSeparators(it.next());
    return paths;
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);

    const QString windowsJar = QStringLiteral("org/lwjgl/lwjgl-natives-windows.jar");
    const QString linuxJar = QStringLiteral("org/lwjgl/lwjgl-natives-linux.jar");

    // --- 6. the path classifier is host independent -------------------------
    check(classifyNativesPath(QStringLiteral("a/lwjgl-natives-windows.jar"))
              == NativePlatform::Windows,
          "classify -natives-windows");
    check(classifyNativesPath(QStringLiteral("a/lwjgl-natives-windows-arm64.jar"))
              == NativePlatform::WindowsArm64,
          "classify -natives-windows-arm64");
    check(classifyNativesPath(QStringLiteral("a/lwjgl-natives-linux.jar"))
              == NativePlatform::Linux,
          "classify -natives-linux");
    check(classifyNativesPath(QStringLiteral("a/lwjgl-natives-macos.jar"))
              == NativePlatform::MacOS,
          "classify -natives-macos");
    check(classifyNativesPath(QStringLiteral("a/lwjgl.jar")) == NativePlatform::Other,
          "classify a plain library as Other");
    // An arm64 artefact also contains "-natives-windows": the longer suffix must
    // win, or an arm64 jar would be handed to an x64 host.
    check(classifyNativesPath(QStringLiteral("a/lwjgl-natives-windows-arm64-3.3.3.jar"))
              == NativePlatform::WindowsArm64,
          "arm64 suffix wins over the x64 prefix");
    check(classifyNativesPath(QStringLiteral("a/lwjgl-natives-windows-x86.jar"))
              == NativePlatform::Windows,
          "x86 windows artefact still classifies as Windows");
    // The classifier must read the FILE NAME, not the whole path. A directory
    // segment that happens to contain the classifier token would otherwise make
    // an ordinary host-independent library look like a host native jar, and it
    // would then be unpacked into natives/ on a machine that never needed it.
    check(classifyNativesPath(
              QStringLiteral("junk-natives-windows/repack/lwjgl.jar"))
              == NativePlatform::Other,
          "a directory segment must not classify the file");
    check(classifyNativesPath(
              QStringLiteral("x-natives-linux/lwjgl-natives-windows.jar"))
              == NativePlatform::Windows,
          "the file name wins over a misleading directory segment");

    std::fprintf(stderr, "host native platform = %d\n", static_cast<int>(hostNativePlatform()));

    // --- 1. a matching natives jar is extracted byte for byte ---------------
    {
        QTemporaryDir dir;
        check(dir.isValid(), "temp dir for extraction");
        if (!dir.isValid())
            return 1;

        MinecraftInstance instance;
        instance.setInstanceRoot(dir.filePath(QStringLiteral("instance")));

        const QByteArray dll("MZ-native-payload-\x00\x01\x02\xff", 23);
        const QByteArray jar = zipBytes({{QStringLiteral("lwjgl.dll"), dll}});
        const PipelineResult result = runPipeline(
            instance, dir.filePath(QStringLiteral("src")), {{windowsJar, jar, true}});

        check(result.resolveOk, "resolve: natives library resolved");
        if (!result.resolveFailure.isEmpty())
            std::fprintf(stderr, "resolve failure: %s\n", qPrintable(result.resolveFailure));
        check(result.nativeJars.size() == 1, "resolve publishes exactly one native jar");
        check(result.extractOk, "extract: matching natives jar succeeds");
        if (!result.extractFailure.isEmpty())
            std::fprintf(stderr, "extract failure: %s\n", qPrintable(result.extractFailure));

        const QString nativesDir = instance.nativesDir();
        const QString extracted = QDir(nativesDir).filePath(QStringLiteral("lwjgl.dll"));
        check(QFileInfo::exists(extracted), "lwjgl.dll extracted into the natives dir");
        QFile f(extracted);
        check(f.open(QIODevice::ReadOnly), "extracted file is readable");
        const QByteArray roundTrip = f.readAll();
        check(roundTrip == dll, "extracted bytes match the jar entry exactly");
        check(!result.logs.isEmpty(), "extraction reports a log line");
    }

    // --- 2. a foreign-platform natives jar is not extracted -----------------
    {
        QTemporaryDir dir;
        check(dir.isValid(), "temp dir for foreign platform");
        if (!dir.isValid())
            return 1;

        MinecraftInstance instance;
        instance.setInstanceRoot(dir.filePath(QStringLiteral("instance")));

        // Same .dll name on purpose: only the classification may exclude it, not
        // the extension filter. Otherwise the test would not prove anything.
        const QByteArray dll("MZ-wrong-platform");
        const QByteArray jar = zipBytes({{QStringLiteral("lwjgl.dll"), dll}});
        const PipelineResult result = runPipeline(
            instance, dir.filePath(QStringLiteral("src")), {{linuxJar, jar, true}});

        check(result.resolveOk, "resolve: foreign-platform natives jar still resolves");
        const bool hostIsLinux = classifyNativesPath(linuxJar) == hostNativePlatform();
        const QString extracted =
            QDir(instance.nativesDir()).filePath(QStringLiteral("lwjgl.dll"));
        if (hostIsLinux) {
            check(result.nativeJars.size() == 1, "linux host keeps the linux native jar");
            check(QFileInfo::exists(extracted), "linux native extracted on a linux host");
        } else {
            check(result.nativeJars.isEmpty(),
                  "foreign-platform native jar is not published as a native jar");
            check(!QFileInfo::exists(extracted),
                  "foreign-platform native is not extracted");
        }
        check(result.extractOk, "extract: a foreign-platform jar is not an error");
    }

    // --- 3. a traversal entry fails the step and writes nothing outside -----
    {
        QTemporaryDir dir;
        check(dir.isValid(), "temp dir for traversal");
        if (!dir.isValid())
            return 1;

        MinecraftInstance instance;
        instance.setInstanceRoot(dir.filePath(QStringLiteral("instance")));

        // "a/../../evil.dll" is the shortest name that survives QZipReader
        // intact: its leading "a/" stops Qt from collapsing the ".." segments.
        const QByteArray jar = rawZipBytes({{QByteArray("a/../../evil.dll"), QByteArray("MZ"), -1}});
        const PipelineResult result = runPipeline(
            instance, dir.filePath(QStringLiteral("src")), {{windowsJar, jar, true}});

        check(result.resolveOk, "resolve: hostile jar still resolves (it is a valid zip)");
        check(!result.extractOk, "extract: traversal entry fails the step");
        check(result.extractFailure.contains(QStringLiteral("evil.dll")),
              "traversal failure names the offending entry");
        check(result.extractFailure.contains(QStringLiteral("unsafe entry")),
              "traversal entry is rejected by the path guard");

        const QString gameRoot = instance.gameRoot();
        const QString instanceRoot = instance.instanceRoot();
        check(!QFileInfo::exists(QDir(gameRoot).filePath(QStringLiteral("evil.dll"))),
              "no file written one level above the natives dir");
        check(!QFileInfo::exists(QDir(instanceRoot).filePath(QStringLiteral("evil.dll"))),
              "no file written at the instance root");
        check(!QFileInfo::exists(dir.filePath(QStringLiteral("evil.dll"))),
              "no file written outside the instance");
        check(!QFileInfo::exists(QDir(instance.nativesDir()).filePath(QStringLiteral("evil.dll"))),
              "the rejected entry was not written under a cleaned name either");
    }

    // --- 4. a disallowed extension is skipped, the rest still extracts ------
    {
        QTemporaryDir dir;
        check(dir.isValid(), "temp dir for extension filter");
        if (!dir.isValid())
            return 1;

        MinecraftInstance instance;
        instance.setInstanceRoot(dir.filePath(QStringLiteral("instance")));

        const QByteArray dll("MZ-kept");
        const QByteArray jar = zipBytes({{QStringLiteral("readme.txt"), QByteArray("hello")},
                                         {QStringLiteral("lwjgl.dll"), dll}});
        const PipelineResult result = runPipeline(
            instance, dir.filePath(QStringLiteral("src")), {{windowsJar, jar, true}});

        check(result.extractOk, "extract: a stray .txt does not fail the launch");
        const QString nativesDir = instance.nativesDir();
        check(!QFileInfo::exists(QDir(nativesDir).filePath(QStringLiteral("readme.txt"))),
              "the .txt entry is not written");
        check(QFileInfo::exists(QDir(nativesDir).filePath(QStringLiteral("lwjgl.dll"))),
              "the real native is still extracted");
        bool mentioned = false;
        for (const QString &line : result.logs) {
            if (line.contains(QStringLiteral("readme.txt")))
                mentioned = true;
        }
        check(mentioned, "the skipped entry is logged");
    }

    // --- 5. stale files from an earlier run are cleaned, foreign ones are not
    {
        QTemporaryDir dir;
        check(dir.isValid(), "temp dir for stale cleanup");
        if (!dir.isValid())
            return 1;

        MinecraftInstance instance;
        instance.setInstanceRoot(dir.filePath(QStringLiteral("instance")));

        const QString nativesDir = instance.nativesDir();
        const QString stale = QDir(nativesDir).filePath(QStringLiteral("stale.dll"));
        const QString staleNested =
            QDir(nativesDir).filePath(QStringLiteral("old/liblwjgl") + hostNativeFileSuffix());
        const QString foreign = QDir(nativesDir).filePath(QStringLiteral("notes.txt"));
        check(writeFile(stale, QByteArray("old")), "seed a stale native");
        check(writeFile(staleNested, QByteArray("old")), "seed a stale nested native");
        check(writeFile(foreign, QByteArray("keep me")), "seed a file the step does not own");

        const QByteArray dll("MZ-fresh");
        const QByteArray jar = zipBytes({{QStringLiteral("lwjgl.dll"), dll}});
        const PipelineResult result = runPipeline(
            instance, dir.filePath(QStringLiteral("src")), {{windowsJar, jar, true}});

        check(result.extractOk, "extract: runs with a pre-populated natives dir");
        check(!QFileInfo::exists(stale), "stale native removed before extraction");
        check(!QFileInfo::exists(staleNested), "stale nested native removed");
        check(QFileInfo::exists(foreign), "a file the step does not own survives cleanup");
        check(QFileInfo::exists(QDir(nativesDir).filePath(QStringLiteral("lwjgl.dll"))),
              "the fresh native is in place afterwards");
        const QStringList remaining = filesUnder(nativesDir);
        for (const QString &path : remaining) {
            check(path.endsWith(QStringLiteral("lwjgl.dll"))
                      || path.endsWith(QStringLiteral("notes.txt")),
                  "nothing unexpected left in the natives dir");
        }
    }

    // --- 7. an entry that claims to be huge is refused before it is read ----
    {
        QTemporaryDir dir;
        check(dir.isValid(), "temp dir for size cap");
        if (!dir.isValid())
            return 1;

        MinecraftInstance instance;
        instance.setInstanceRoot(dir.filePath(QStringLiteral("instance")));

        const QByteArray jar = rawZipBytes(
            {{QByteArray("huge.dll"), QByteArray("MZ"), kSizeCapBytes + 1}});
        const PipelineResult result = runPipeline(
            instance, dir.filePath(QStringLiteral("src")), {{windowsJar, jar, true}});

        check(result.resolveOk, "resolve: oversize-entry jar resolves");
        check(!result.extractOk, "extract: an oversize entry fails the step");
        check(result.extractFailure.contains(QStringLiteral("huge.dll")),
              "size failure names the offending entry");
        check(result.extractFailure.contains(QStringLiteral("too large")),
              "oversize entry is refused by the size cap");
        check(!QFileInfo::exists(QDir(instance.nativesDir()).filePath(QStringLiteral("huge.dll"))),
              "the oversize entry is not written");
    }

    if (failures == 0)
        std::printf("extract_natives: all checks passed\n");
    return failures == 0 ? 0 : 1;
}
