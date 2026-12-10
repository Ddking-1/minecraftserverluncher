// SPDX-License-Identifier: GPL-3.0-only
// Tests for the per-server instance provisioning core: manifest composition,
// jar content fingerprints, integrity snapshots and instance directory
// creation. No network is used; the fixtures are the same JSON shapes Mojang
// and Fabric publish.
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

#include <algorithm>

#include "core/InstancePersistence.h"
#include "core/ServerInstance.h"
#include "minecraft/InstanceProvisioner.h"
#include "minecraft/IntegritySnapshot.h"
#include "minecraft/JarFingerprint.h"
#include "minecraft/VersionManifestBuilder.h"

#include "instance_provisioning_fixtures.h"

using namespace InstanceProvisioningFixtures;

class TestInstanceProvisioning : public QObject
{
    Q_OBJECT
private slots:
    void mavenPaths();
    void resolvesMojangVersionUrl();
    void composesFabricManifest();
    void sanitizesLoaderJvmArgs();
    void fingerprintsJarContent();
    void createsServerInstanceIdempotently();
    void rejectsUnsafeServerId();
    void snapshotsModsAndSettings();
    void detectsPreparedInstance();
};

void TestInstanceProvisioning::mavenPaths()
{
    using VersionManifestBuilder::mavenPath;
    QCOMPARE(mavenPath(QStringLiteral("net.fabricmc:fabric-loader:0.19.2")),
             QStringLiteral("net/fabricmc/fabric-loader/0.19.2/fabric-loader-0.19.2.jar"));
    QCOMPARE(mavenPath(QStringLiteral("org.lwjgl:lwjgl:3.3.3:natives-windows")),
             QStringLiteral("org/lwjgl/lwjgl/3.3.3/lwjgl-3.3.3-natives-windows.jar"));
    // "@ext" sets the file extension, not a classifier.
    QCOMPARE(mavenPath(QStringLiteral("a:b:1@zip")), QStringLiteral("a/b/1/b-1.zip"));
    QCOMPARE(mavenPath(QStringLiteral("a.b:c:2:linux")), QStringLiteral("a/b/c/2/c-2-linux.jar"));
    QVERIFY(mavenPath(QStringLiteral("broken")).isEmpty());
}

void TestInstanceProvisioning::resolvesMojangVersionUrl()
{
    const QByteArray manifest = R"JSON({"versions":[
        {"id":"1.21.10","url":"https://example/old.json","sha1":"0123456789abcdef0123456789abcdef01234567"},
        {"id":"1.21.11","url":"https://example/1.21.11.json","sha1":"89abcdef0123456789abcdef0123456789abcdef"}
    ]})JSON";
    QString url;
    QString sha1;
    QString error;
    QVERIFY(VersionManifestBuilder::resolveVersionUrl(manifest, QStringLiteral("1.21.11"),
                                                      &url, &sha1, &error));
    QCOMPARE(url, QStringLiteral("https://example/1.21.11.json"));
    QCOMPARE(sha1, kSha1B);
    QVERIFY(!VersionManifestBuilder::resolveVersionUrl(manifest, QStringLiteral("1.21.12"),
                                                       &url, &sha1, &error));
    QVERIFY(error.contains(QStringLiteral("1.21.12")));
}

void TestInstanceProvisioning::composesFabricManifest()
{
    VersionManifestBuilder::Host host;
    host.osName = QStringLiteral("windows");
    host.arch = QStringLiteral("x64");
    const VersionManifestBuilder::Result result =
        VersionManifestBuilder::build(mojangFixture(), fabricFixture(), host);
    QVERIFY2(result.ok, qPrintable(result.error));
    const QJsonObject manifest = result.manifest;

    QCOMPARE(manifest.value(QStringLiteral("main_class")).toString(),
             QStringLiteral("net.fabricmc.loader.impl.launch.knot.KnotClient"));
    QCOMPARE(manifest.value(QStringLiteral("asset_index")).toObject()
                 .value(QStringLiteral("id")).toString(),
             QStringLiteral("29"));
    QVERIFY(!manifest.value(QStringLiteral("client_jar")).toObject()
                 .value(QStringLiteral("sha1")).toString().isEmpty());

    const QJsonArray libraries = manifest.value(QStringLiteral("libraries")).toArray();
    const QJsonObject plain =
        libraryByPath(libraries, QStringLiteral("com/example/plain/1.0/plain-1.0.jar"));
    QCOMPARE(plain.value(QStringLiteral("classpath")).toBool(), true);
    QVERIFY(libraryByPath(libraries, QStringLiteral(
                                       "com/example/maconly/1.0/maconly-1.0.jar")).isEmpty());

    const QJsonObject natives = libraryByPath(
        libraries,
        QStringLiteral("org/lwjgl/lwjgl/3.3.3/lwjgl-3.3.3-natives-windows.jar"));
    QCOMPARE(natives.value(QStringLiteral("natives")).toBool(), true);
    QCOMPARE(natives.value(QStringLiteral("classpath")).toBool(), false);
    QVERIFY(libraryByPath(libraries, QStringLiteral(
                                       "org/lwjgl/lwjgl/3.3.3/lwjgl-3.3.3-natives-windows-arm64.jar"))
                .isEmpty());

    const QJsonObject loader = libraryByPath(
        libraries, QStringLiteral("net/fabricmc/fabric-loader/0.19.2/fabric-loader-0.19.2.jar"));
    QCOMPARE(loader.value(QStringLiteral("url")).toString(),
             QStringLiteral("https://maven.fabricmc.net/net/fabricmc/fabric-loader/0.19.2/fabric-loader-0.19.2.jar"));
    QCOMPARE(loader.value(QStringLiteral("sha1")).toString(), kSha1B);

    // The intermediary entry has no published hash in the fixture: it must stay
    // empty so the provisioner resolves it instead of inventing one.
    const QJsonObject intermediary = libraryByPath(
        libraries, QStringLiteral("net/fabricmc/intermediary/1.21.11/intermediary-1.21.11.jar"));
    QVERIFY(intermediary.value(QStringLiteral("sha1")).toString().isEmpty());
    QCOMPARE(manifest.value(QStringLiteral("jvm_args")).toArray().size(), 2);
}

void TestInstanceProvisioning::sanitizesLoaderJvmArgs()
{
    const QStringList safe = VersionManifestBuilder::sanitizeJvmArgs(
        {QStringLiteral("-Dfabric.side=client"), QStringLiteral("-javaagent:x.jar"),
         QStringLiteral("-Xbootclasspath/a:x.jar"), QStringLiteral("-XX:OnError=calc"),
         QStringLiteral("-XX:+UseG1GC"), QStringLiteral("-Xms1G"),
         QStringLiteral("--add-opens=java.base/java.lang=ALL-UNNAMED")});
    QCOMPARE(safe, QStringList({QStringLiteral("-Dfabric.side=client"),
                                QStringLiteral("-XX:+UseG1GC"), QStringLiteral("-Xms1G")}));
}

void TestInstanceProvisioning::fingerprintsJarContent()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QVector<ZipItem> items = {
        {QByteArray("a.class"), QByteArray("hello world")},
        {QByteArray("b.json"), QByteArray("{\"x\":1}")},
    };
    const QString path = dir.filePath(QStringLiteral("mod.jar"));
    QVERIFY(writeFile(path, makeZip(items)));

    const JarFingerprint::Result first = JarFingerprint::compute(path);
    QVERIFY2(first.valid, qPrintable(first.error));
    QCOMPARE(first.entries.size(), 2);
    QCOMPARE(first.sha256.size(), 64);
    QCOMPARE(first.contentDigest.size(), 64);

    // Same content, different ZIP metadata (DOS timestamp): the file hash
    // changes but the content digest must not.
    QVector<ZipItem> retimed = items;
    retimed[0].dosTime = 0x1234;
    retimed[1].dosDate = 0x4321;
    QVERIFY(writeFile(path, makeZip(retimed)));
    const JarFingerprint::Result second = JarFingerprint::compute(path);
    QVERIFY(second.valid);
    QCOMPARE(second.contentDigest, first.contentDigest);
    QVERIFY(second.sha256 != first.sha256);

    // Modified content under the same entry name and size: the content digest
    // must change. This is the case a name/size/mtime check would miss.
    QVector<ZipItem> modified = items;
    modified[0].data = QByteArray("HELLO WORLD");
    QVERIFY(writeFile(path, makeZip(modified)));
    const JarFingerprint::Result third = JarFingerprint::compute(path);
    QVERIFY(third.valid);
    QVERIFY(third.contentDigest != first.contentDigest);

    // An added entry is an added entry, not an invisible one.
    QVector<ZipItem> extra = items;
    extra.append({QByteArray("cheat.class"), QByteArray("payload")});
    QVERIFY(writeFile(path, makeZip(extra)));
    const JarFingerprint::Result fourth = JarFingerprint::compute(path);
    QVERIFY(fourth.valid);
    QVERIFY(fourth.contentDigest != first.contentDigest);

    QVERIFY(writeFile(path, QByteArray("not a zip")));
    QVERIFY(!JarFingerprint::compute(path).valid);
}

void TestInstanceProvisioning::createsServerInstanceIdempotently()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    ServerInstance::Spec spec;
    spec.serverId = QStringLiteral("survival");
    spec.displayName = QStringLiteral("Survival");
    spec.minecraftVersion = QStringLiteral("1.21.11");
    spec.fabricLoaderVersion = QStringLiteral("0.19.2");

    const ServerInstance::CreateResult created = ServerInstance::ensure(dir.path(), spec);
    QVERIFY2(created.ok, qPrintable(created.error));
    QVERIFY(created.created);
    QVERIFY(QDir(created.root + QStringLiteral("/.minecraft/mods")).exists());
    QVERIFY(QFile::exists(created.root + QStringLiteral("/instance.json")));
    QVERIFY(QFile::exists(created.root + QStringLiteral("/launcher.json")));

    QJsonObject metaObject;
    QVERIFY(InstancePersistence::readJsonFile(created.root + QStringLiteral("/instance.json"),
                                              metaObject));
    QCOMPARE(metaObject.value(QStringLiteral("id")).toString(), QStringLiteral("survival"));

    // A player rename is preserved; the second ensure is not a recreate.
    metaObject.insert(QStringLiteral("name"), QStringLiteral("SajĂˇt nĂ©v"));
    QVERIFY(InstancePersistence::writeJsonFile(created.root + QStringLiteral("/instance.json"),
                                               metaObject));
    const ServerInstance::CreateResult again = ServerInstance::ensure(dir.path(), spec);
    QVERIFY(again.ok);
    QVERIFY(!again.created);
    QVERIFY(InstancePersistence::readJsonFile(created.root + QStringLiteral("/instance.json"),
                                              metaObject));
    QCOMPARE(metaObject.value(QStringLiteral("name")).toString(), QStringLiteral("SajĂˇt nĂ©v"));
}

void TestInstanceProvisioning::rejectsUnsafeServerId()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    ServerInstance::Spec spec;
    spec.serverId = QStringLiteral("../escape");
    spec.displayName = QStringLiteral("Escape");
    const ServerInstance::CreateResult result = ServerInstance::ensure(dir.path(), spec);
    QVERIFY(!result.ok);
    QVERIFY(!QDir(dir.filePath(QStringLiteral("..")) + QStringLiteral("/escape")).exists());

    QVERIFY(!ServerInstance::isValidId(QStringLiteral("Upper")));
    QVERIFY(!ServerInstance::isValidId(QString()));
    QCOMPARE(ServerInstance::sanitizeId(QStringLiteral("My Server!")),
             QStringLiteral("my-server"));
}

void TestInstanceProvisioning::snapshotsModsAndSettings()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString mods = dir.filePath(QStringLiteral("mods"));
    QVERIFY(QDir().mkpath(mods));

    const QString modA = mods + QStringLiteral("/a.jar");
    const QString modB = mods + QStringLiteral("/b.jar");
    QVERIFY(writeFile(modA, makeZip({{QByteArray("a.class"), QByteArray("a")}})));
    QVERIFY(writeFile(modB, makeZip({{QByteArray("b.class"), QByteArray("b")}})));

    const JarFingerprint::Result fingerprintA = JarFingerprint::compute(modA);
    QVERIFY(fingerprintA.valid);

    QVector<IntegritySnapshot::ModExpectation> expected;
    expected.append({QStringLiteral("a.jar"), fingerprintA.sha256, fingerprintA.contentDigest,
                     10, false});
    expected.append({QStringLiteral("missing.jar"), kSha1A, QString(), 1, false});

    const QString options = dir.filePath(QStringLiteral("options.txt"));
    QVERIFY(writeFile(options, QByteArray("renderDistance:64\n"
                                         "simulationDistance:12\n"
                                         "fov:90\n"
                                         "gamma:5.0\n"
                                         "unrelated:1\n")));

    IntegritySnapshot::PermissionPolicy policy;
    policy.tunable = {QStringLiteral("fov")};
    policy.locked = {QStringLiteral("gamma")};
    policy.expected.insert(QStringLiteral("gamma"), QStringLiteral("0.5"));
    policy.bounds.insert(QStringLiteral("render_distance"),
                         IntegritySnapshot::Bounds{2, 32});
    policy.bounds.insert(QStringLiteral("simulation_distance"),
                         IntegritySnapshot::Bounds{2, 32});
    policy.tunable.append(QStringLiteral("render_distance"));
    policy.tunable.append(QStringLiteral("simulation_distance"));

    // options.txt uses camelCase keys; the policy above uses the descriptor
    // spelling. The collector compares the literal key, so accept both here.
    policy.bounds.insert(QStringLiteral("renderDistance"),
                         IntegritySnapshot::Bounds{2, 32});
    policy.bounds.insert(QStringLiteral("simulationDistance"),
                         IntegritySnapshot::Bounds{2, 32});

    const IntegritySnapshot::Snapshot snapshot = IntegritySnapshot::collect(
        QStringLiteral("survival"), 7, expected, mods, options, policy);

    QCOMPARE(snapshot.revision, 7);
    QCOMPARE(snapshot.snapshotDigest.size(), 64);

    bool extraFound = false;
    bool missingFound = false;
    bool rangeFound = false;
    bool lockedFound = false;
    for (const IntegritySnapshot::Finding &finding : snapshot.findings) {
        if (finding.kind == QStringLiteral("extra_mod")
            && finding.detail == QStringLiteral("b.jar"))
            extraFound = true;
        if (finding.kind == QStringLiteral("missing_mod")
            && finding.detail == QStringLiteral("missing.jar"))
            missingFound = true;
        if (finding.kind == QStringLiteral("setting_out_of_range"))
            rangeFound = true;
        if (finding.kind == QStringLiteral("locked_setting")
            && finding.detail.startsWith(QStringLiteral("gamma=5.0")))
            lockedFound = true;
    }
    QVERIFY(extraFound);
    QVERIFY(missingFound);
    QVERIFY(rangeFound);
    QVERIFY(lockedFound);

    // The JSON payload matches the documented protocol shape and stays bounded.
    const QJsonObject payload = snapshot.toJson();
    QCOMPARE(payload.value(QStringLiteral("instance_id")).toString(),
             QStringLiteral("survival"));
    QCOMPARE(payload.value(QStringLiteral("revision")).toInt(), 7);
    QVERIFY(payload.value(QStringLiteral("mods")).toArray().size() <= 256);

    // The same disk state produces the same digest; the digest is independent
    // of the vector order by construction.
    QVector<IntegritySnapshot::ModState> reversed = snapshot.mods;
    std::reverse(reversed.begin(), reversed.end());
    QCOMPARE(IntegritySnapshot::digestFor(reversed, snapshot.findings),
             snapshot.snapshotDigest);
}

void TestInstanceProvisioning::detectsPreparedInstance()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QVERIFY(!InstanceProvisioner::isPrepared(dir.path()));

    const QByteArray manifest = R"JSON({
      "components": [{"uid":"net.minecraft","version":"1.21.11"}],
      "main_class": "net.fabricmc.loader.impl.launch.knot.KnotClient",
      "asset_index": {"id":"29"},
      "libraries": [{"path":"a.jar","url":"https://example/a.jar","sha1":"0123456789abcdef0123456789abcdef01234567"}]
    })JSON";
    QVERIFY(writeFile(dir.filePath(QStringLiteral("version.json")), manifest));
    QVERIFY(InstanceProvisioner::isPrepared(dir.path()));

    const QByteArray noLibraries = R"JSON({
      "components": [{"uid":"net.minecraft","version":"1.21.11"}],
      "main_class": "x",
      "asset_index": {"id":"29"},
      "libraries": []
    })JSON";
    QVERIFY(writeFile(dir.filePath(QStringLiteral("version.json")), noLibraries));
    QVERIFY(!InstanceProvisioner::isPrepared(dir.path()));
}

QTEST_GUILESS_MAIN(TestInstanceProvisioning)
#include "test_instance_provisioning.moc"
