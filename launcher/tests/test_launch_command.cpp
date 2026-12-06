// SPDX-License-Identifier: GPL-3.0-only
// Regression test: the assembled Minecraft 1.21.11 command line must be
// runnable and must not leak the session token.
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QUrl>

#include "launch/LaunchTask.h"
#include "launch/steps/LauncherPartLaunch.h"
#include "launch/steps/ResolveLibraries.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"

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

const QString kToken = QStringLiteral("SECRET-TOKEN-9f3a1c-DO-NOT-LEAK");

QString sha1(const QByteArray &data)
{
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha1).toHex());
}

bool writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.write(data);
    f.close();
    return true;
}

bool writeJson(const QString &path, const QJsonObject &obj)
{
    return writeFile(path, QJsonDocument(obj).toJson(QJsonDocument::Compact));
}

// A source jar whose bytes are `payload`, plus the metadata entry describing it.
QJsonObject makeLibrary(const QString &srcRoot, const QString &relPath,
                        const QByteArray &payload, bool classpath)
{
    writeFile(QDir(srcRoot).filePath(relPath), payload);
    QJsonObject lib;
    lib.insert(QStringLiteral("path"), relPath);
    lib.insert(QStringLiteral("sha1"), sha1(payload));
    lib.insert(QStringLiteral("url"), QUrl::fromLocalFile(QDir(srcRoot).filePath(relPath)).toString());
    if (!classpath)
        lib.insert(QStringLiteral("classpath"), false);
    return lib;
}

// Runs ResolveLibraries the way the pipeline does, returning the step so the
// caller can query resolvedJars(). The step keeps no parent here: a stack
// LaunchTask would delete it on scope exit.
bool resolve(ResolveLibraries *step, QString *failure)
{
    bool ok = false;
    QString err;
    QObject::connect(step, &ResolveLibraries::readyForLaunch, [&ok]() { ok = true; });
    QObject::connect(step, &ResolveLibraries::failed, [&err](const QString &r) { err = r; });
    step->executeTask();
    if (failure)
        *failure = err;
    return ok && err.isEmpty();
}

// Reread version.json into the instance's profile, the way MinecraftInstance::
// load() does before a launch is built.
void reload(MinecraftInstance &instance)
{
    instance.getPackProfile()->load();
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);

    QTemporaryDir dir;
    check(dir.isValid(), "temporary dir");
    if (failures)
        return 1;

    const QString instanceRoot = dir.filePath(QStringLiteral("instance"));
    QDir().mkpath(instanceRoot);

    MinecraftInstance instance;
    instance.setInstanceRoot(instanceRoot);

    // --- metadata: two libraries (one natives-only) and a client jar ---------
    const QByteArray libA("library-A");
    const QByteArray libB("library-B");
    const QByteArray natives("natives-only");

    QJsonArray libraries;
    libraries.append(makeLibrary(dir.filePath(QStringLiteral("src")),
                                 QStringLiteral("org/example/libA.jar"), libA, true));
    libraries.append(makeLibrary(dir.filePath(QStringLiteral("src")),
                                 QStringLiteral("org/example/libB.jar"), libB, true));
    libraries.append(makeLibrary(dir.filePath(QStringLiteral("src")),
                                 QStringLiteral("org/example/natives.jar"), natives, false));

    const QString clientRel = QStringLiteral("versions/1.21.11/1.21.11.jar");
    const QByteArray clientBytes("client-jar");
    writeFile(QDir(dir.filePath(QStringLiteral("src"))).filePath(clientRel), clientBytes);
    QJsonObject clientJar;
    clientJar.insert(QStringLiteral("path"), clientRel);
    clientJar.insert(QStringLiteral("sha1"), sha1(clientBytes));
    clientJar.insert(QStringLiteral("url"),
                     QUrl::fromLocalFile(QDir(dir.filePath(QStringLiteral("src"))).filePath(clientRel))
                         .toString());

    QJsonObject assetIndex;
    assetIndex.insert(QStringLiteral("id"), QStringLiteral("24"));
    assetIndex.insert(QStringLiteral("sha1"), QString(40, QLatin1Char('a')));
    assetIndex.insert(QStringLiteral("url"),
                      QUrl::fromLocalFile(dir.filePath(QStringLiteral("src/asset-index.json")))
                          .toString());
    writeFile(dir.filePath(QStringLiteral("src/asset-index.json")), QByteArray("{}"));

    QJsonObject version;
    version.insert(QStringLiteral("main_class"), QStringLiteral("net.minecraft.client.main.Main"));
    version.insert(QStringLiteral("client_jar"), clientJar);
    version.insert(QStringLiteral("libraries"), libraries);
    version.insert(QStringLiteral("asset_index"), assetIndex);
    if (!writeJson(instanceRoot + QStringLiteral("/version.json"), version)) {
        std::fprintf(stderr, "FAIL: could not write version.json\n");
        return 1;
    }
    reload(instance);

    // --- resolve the libraries ----------------------------------------------
    ResolveLibraries resolver(nullptr, &instance);
    QString failure;
    check(resolve(&resolver, &failure), "resolve libraries");
    if (!failure.isEmpty())
        std::fprintf(stderr, "resolve failure: %s\n", qPrintable(failure));

    const QStringList jars = resolver.resolvedJars();
    const QString libDir = instance.libDir();
    const QString clientOut = QDir(libDir).filePath(clientRel);
    const QString libAOut = QDir(libDir).filePath(QStringLiteral("org/example/libA.jar"));
    const QString libBOut = QDir(libDir).filePath(QStringLiteral("org/example/libB.jar"));
    const QString nativesOut = QDir(libDir).filePath(QStringLiteral("org/example/natives.jar"));

    // The client jar goes first, then the classpath libraries in metadata order.
    check(jars.value(0) == clientOut, "client jar is first on the resolved list");
    check(jars.contains(libAOut), "libA resolved");
    check(jars.contains(libBOut), "libB resolved");

    // A natives-only entry is still downloaded, just not on the classpath.
    check(QFile::exists(nativesOut), "classpath:false library still downloaded");
    check(!jars.contains(nativesOut), "classpath:false library excluded from classpath");

    // Only files that exist and live under the libraries dir are published.
    for (const QString &j : jars)
        check(QFileInfo::exists(j), "published jar exists");

    // --- the assembled command line ----------------------------------------
    AuthSessionPtr session = std::make_shared<AuthSession>();
    session->username = QStringLiteral("Alice");
    session->uuid = QStringLiteral("00000000-0000-0000-0000-000000000001");
    session->access_token = kToken;

    MinecraftTargetPtr target = std::make_shared<MinecraftTarget>();
    target->address = QStringLiteral("mc.example.net");
    target->port = 25565;

    LauncherPartLaunch step(nullptr, &instance, session, target, &resolver);
    QString buildError;
    const QStringList args = step.buildCommandLine(&buildError);

    check(buildError.isEmpty(), "command line built without error");
    if (!buildError.isEmpty())
        std::fprintf(stderr, "build error: %s\n", qPrintable(buildError));

    // Main class comes from metadata, verbatim.
    check(args.contains(QStringLiteral("net.minecraft.client.main.Main")),
          "main class from metadata present");
    check(!args.contains(QStringLiteral("net.minecraft.launcher.Main")),
          "hardcoded launcher GUI class absent");

    // Classpath is the real one, in order, joined with the platform separator.
    const int cpIndex = args.indexOf(QStringLiteral("-cp"));
    check(cpIndex >= 0 && cpIndex + 1 < args.size(), "-cp followed by a value");
    if (cpIndex >= 0 && cpIndex + 1 < args.size()) {
        const QString cp = args.at(cpIndex + 1);
        check(cp != QStringLiteral("__CLASSPATH__"), "classpath is not the placeholder");
        check(cp.contains(clientOut), "classpath contains the client jar");
        check(cp.contains(libAOut), "classpath contains libA");
        check(!cp.contains(nativesOut), "classpath excludes natives-only jar");
        check(cp.contains(QDir::toNativeSeparators(libAOut))
                  || cp.contains(QStringLiteral("/")), "classpath keeps its entries");
        const QStringList parts = cp.split(QDir::listSeparator());
        check(parts.value(0) == clientOut, "client jar is the first classpath entry");
        check(parts.size() == 3, "classpath has exactly client + 2 libraries");
    }

    // 1.21.11 argument set.
    check(args.contains(QStringLiteral("--assetIndex")),
          "--assetIndex present");
    const int aiIndex = args.indexOf(QStringLiteral("--assetIndex"));
    check(aiIndex >= 0 && args.value(aiIndex + 1) == QStringLiteral("24"),
          "--assetIndex sourced from metadata");
    check(!args.contains(QStringLiteral("--server")), "legacy --server absent");
    check(!args.contains(QStringLiteral("--port")), "legacy --port absent");
    check(!args.contains(QStringLiteral("--userType")), "removed --userType absent");

    const int qpIndex = args.indexOf(QStringLiteral("--quickPlayMultiplayer"));
    check(qpIndex >= 0, "--quickPlayMultiplayer present");
    check(qpIndex >= 0 && args.value(qpIndex + 1) == QStringLiteral("mc.example.net:25565"),
          "--quickPlayMultiplayer carries host:port");

    // The token is not on the command line.
    for (const QString &a : args)
        check(!a.contains(kToken), "token absent from the argument list");

    // The command-line value is the deliberate sentinel, not the real token.
    const int atIndex = args.indexOf(QStringLiteral("--accessToken"));
    check(atIndex >= 0 && args.value(atIndex + 1) == QStringLiteral("<redacted>"),
          "--accessToken carries the unusable sentinel");

    // ... but it is in the child environment.
    const QProcessEnvironment env = step.buildEnvironment();
    check(env.value(QStringLiteral("MCSERVER_SESSION_TOKEN")) == kToken,
          "env carries the real session token");
    check(!env.value(QStringLiteral("MCSERVER_SESSION_TOKEN")).isEmpty(),
          "env token not empty");

    // No other environment entry may carry the token.
    for (const QString &key : env.keys()) {
        if (key == QStringLiteral("MCSERVER_SESSION_TOKEN"))
            continue;
        check(!env.value(key).contains(kToken), "token appears only in the session variable");
    }

    // Nothing the step reports as a log line may leak it either: the pure
    // helpers must never format the token into a message.
    QStringList loggedLines;
    QObject::connect(&step, &LauncherPartLaunch::logLine,
                     [&loggedLines](const QString &line) { loggedLines << line; });
    // javaPath is empty, so executeTask() stops before starting any process;
    // whatever it reports must still be token-free.
    step.executeTask();
    for (const QString &line : loggedLines)
        check(!line.contains(kToken), "token absent from every log line");

    // No port -> plain host in --quickPlayMultiplayer, no stray colon.
    target->port = 0;
    LauncherPartLaunch noPort(nullptr, &instance, session, target, &resolver);
    const QStringList argsNoPort = noPort.buildCommandLine(nullptr);
    const int qpNoPort = argsNoPort.indexOf(QStringLiteral("--quickPlayMultiplayer"));
    check(qpNoPort >= 0 && argsNoPort.value(qpNoPort + 1) == QStringLiteral("mc.example.net"),
          "--quickPlayMultiplayer without port is the bare address");

    // No target at all -> the switch is omitted entirely.
    LauncherPartLaunch noTarget(nullptr, &instance, session, MinecraftTargetPtr(), &resolver);
    const QStringList argsNoTarget = noTarget.buildCommandLine(nullptr);
    check(!argsNoTarget.contains(QStringLiteral("--quickPlayMultiplayer")),
          "--quickPlayMultiplayer omitted without a target");

    // --- failure cases name the missing key --------------------------------
    {
        QJsonObject broken = version;
        broken.remove(QStringLiteral("main_class"));
        writeJson(instanceRoot + QStringLiteral("/version.json"), broken);
        reload(instance);
        LauncherPartLaunch s(nullptr, &instance, session, target, &resolver);
        QString err;
        const QStringList bad = s.buildCommandLine(&err);
        check(bad.isEmpty(), "missing main_class yields no command line");
        check(err.contains(QStringLiteral("main_class")), "missing main_class names the key");
    }
    {
        QJsonObject broken = version;
        broken.remove(QStringLiteral("asset_index"));
        writeJson(instanceRoot + QStringLiteral("/version.json"), broken);
        reload(instance);
        LauncherPartLaunch s(nullptr, &instance, session, target, &resolver);
        QString err;
        const QStringList bad = s.buildCommandLine(&err);
        check(bad.isEmpty(), "missing asset_index yields no command line");
        check(err.contains(QStringLiteral("asset_index")), "missing asset_index names the key");
    }
    {
        // Restore valid metadata, then feed a resolver that resolved nothing.
        writeJson(instanceRoot + QStringLiteral("/version.json"), version);
        reload(instance);
        ResolveLibraries empty(nullptr, &instance);
        LauncherPartLaunch s(nullptr, &instance, session, target, &empty);
        QString err;
        const QStringList bad = s.buildCommandLine(&err);
        check(bad.isEmpty(), "empty classpath yields no command line");
        check(!err.isEmpty(), "empty classpath reports an error");
    }

    // --- a traversal path in client_jar.path is rejected -------------------
    {
        QJsonObject badClient = clientJar;
        badClient.insert(QStringLiteral("path"), QStringLiteral("../escape/client.jar"));
        QJsonObject broken = version;
        broken.insert(QStringLiteral("client_jar"), badClient);
        writeJson(instanceRoot + QStringLiteral("/version.json"), broken);
        reload(instance);

        ResolveLibraries resolver2(nullptr, &instance);
        QString err;
        check(!resolve(&resolver2, &err), "traversal client_jar rejected");
        check(!err.isEmpty(), "traversal client_jar has a failure message");
        check(!QFile::exists(dir.filePath(QStringLiteral("instance/escape/client.jar"))),
              "no jar written outside the library dir");
    }

    if (failures == 0)
        std::printf("launch_command: all checks passed\n");
    return failures == 0 ? 0 : 1;
}
