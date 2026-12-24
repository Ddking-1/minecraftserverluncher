// SPDX-License-Identifier: GPL-3.0-only
#include "LauncherPartLaunch.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QtGlobal>

#include "core/JoinTicketHandoff.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"
#include "minecraft/VersionManifestBuilder.h"
#include "core/SystemMemory.h"
#include "core/GamePaths.h"
#include "core/GameExitDiagnostics.h"
#include "launch/steps/ResolveLibraries.h"

namespace {

// The session token never goes on the command line: any local process can read
// another process's arguments. The client is given this fixed, unusable
// sentinel instead. The real credential is never handed to the game at all:
// the launcher writes a single-use join ticket to the handoff file (see
// DECISION-010) and the Fabric client mod answers the proxy's login query with
// it. Environment blocks, JVM crash dumps and mods can all read variables, so
// no reusable token is placed there either.
const char *const kRedactedAccessToken = "<redacted>";
// The client mod (client-mod/) reads this path during login, answers the
// proxy's query with the ticket, and deletes the file. The path is passed
// instead of the ticket so the credential never sits in an environment block.
const char *const kJoinTicketEnv = "MCSERVER_JOIN_TICKET_FILE";

// Offline-mode servers derive the player UUID from "OfflinePlayer:<name>" with
// MD5 (version 3, IETF variant). The launcher's own account has no Mojang UUID,
// so this is what the server expects for the username.
QString offlineUuidFor(const QString &username)
{
    QByteArray raw = QCryptographicHash::hash(QByteArrayLiteral("OfflinePlayer:") + username.toUtf8(),
                                              QCryptographicHash::Md5);
    if (raw.size() != 16)
        return QString();
    raw[6] = static_cast<char>((static_cast<quint8>(raw[6]) & 0x0F) | 0x30);
    raw[8] = static_cast<char>((static_cast<quint8>(raw[8]) & 0x3F) | 0x80);
    const QString hex = QString::fromLatin1(raw.toHex());
    return hex.mid(0, 8) + QLatin1Char('-') + hex.mid(8, 4) + QLatin1Char('-')
           + hex.mid(12, 4) + QLatin1Char('-') + hex.mid(16, 4) + QLatin1Char('-')
           + hex.mid(20);
}

} // namespace

LauncherPartLaunch::LauncherPartLaunch(LaunchTask *parent, MinecraftInstance *instance,
                                       AuthSessionPtr session, MinecraftTargetPtr target,
                                       ResolveLibraries *libraries)
    : LaunchStep(parent), m_instance(instance), m_session(std::move(session)),
      m_target(std::move(target)), m_libraries(libraries)
{
}

void LauncherPartLaunch::executeTask()
{
    if (!m_instance) {
        emit failed(QStringLiteral("no instance to launch"));
        return;
    }
    const QString javaPath = m_instance->javaPath();
    if (javaPath.isEmpty()) {
        emit failed(QStringLiteral("no Java runtime configured"));
        return;
    }

    // Refuse an impossible heap up front: the JVM would either fail with an
    // opaque error or push the machine into swapping. The numbers are part of
    // the message so the user sees *why* the setting is rejected.
    const int totalMb = SystemMemory::totalPhysicalMb();
    const int allowedMb = SystemMemory::allowedMaxMb(totalMb);
    const int requestedMb =
        SystemMemory::clampToAllowed(m_instance->maxMemoryMb(), SystemMemory::kAbsoluteMaxMb);
    const QString memoryHint = totalMb > 0
        ? QStringLiteral("%1 MB installed, at most %2 MB allowed (%3 MB kept for the system)")
              .arg(totalMb)
              .arg(allowedMb)
              .arg(SystemMemory::kReservedMb)
        : QStringLiteral("at most %1 MB allowed").arg(allowedMb);

    if (requestedMb > allowedMb) {
        emit failed(QStringLiteral("Nincs elég memória: ez a példány %1 MB-ra van állítva, de %2. "
                                   "Csökkentsd a RAM csúszkát, majd próbáld újra.")
                        .arg(requestedMb)
                        .arg(memoryHint));
        return;
    }

    // The command line must be complete before a process exists: an empty
    // classpath or a missing metadata key is a named failure, not a JVM crash.
    QString buildError;
    const QStringList args = buildCommandLine(&buildError);
    if (args.isEmpty()) {
        emit failed(buildError.isEmpty() ? QStringLiteral("incomplete launch command") : buildError);
        return;
    }

    // Remember the numbers now: the settings can change while the game runs.
    m_requestedMb = requestedMb;
    m_totalMb = totalMb;
    m_allowedMb = allowedMb;
    m_exitReported = false;

    m_process = new QProcess(this);
    m_process->setWorkingDirectory(m_instance->gameRoot());
    m_process->setProcessEnvironment(buildEnvironment());
    // The JVM explains its own death on stderr; we need those words to tell
    // "out of memory" apart from an ordinary crash.
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_process, &QProcess::readyRead, this, [this]() { drainProcessOutput(); });
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this](int exitCode, QProcess::ExitStatus status) {
                reportProcessExit(exitCode, status);
            });
    emit progress(QStringLiteral("Játék indítása…"), -1);
    m_process->start(javaPath, args);

    if (!m_process->waitForStarted(10000)) {
        emit failed(QStringLiteral("A játék nem indult el %1 MB memóriával (%2). "
                                   "Csökkentsd a RAM beállítást, vagy zárj be más programokat, majd próbáld újra.")
                        .arg(requestedMb)
                        .arg(memoryHint));
        return;
    }
    emit logLine(QStringLiteral("Launched game process (pid %1)").arg(m_process->processId()));
    emit gameProcessStarted(static_cast<qint64>(m_process->processId()));
    emit readyForLaunch();
}

void LauncherPartLaunch::abort()
{
    if (m_detached)
        return;
    if (m_process) {
        // A user-initiated stop is not a crash: no diagnosis for it.
        m_exitReported = true;
        m_process->kill();
    }
}

void LauncherPartLaunch::detach()
{
    // Quitting the launcher must not take the game down with it (design 8.4:
    // "Bezárhatod a launchert"). A running QProcess kills its child in its
    // destructor, so the object is deliberately handed over to no owner: it
    // lives until the operating system reclaims it when this process exits.
    // Its signals point at this step, and Qt drops those connections when the
    // step is destroyed, so the orphan has nothing left to call.
    if (m_detached || m_process == nullptr)
        return;
    m_detached = true;
    m_exitReported = true; // no diagnosis after the launcher is gone
    m_process->disconnect(this);
    m_process->setParent(nullptr);
    m_process = nullptr;
}

void LauncherPartLaunch::drainProcessOutput()
{
    if (!m_process)
        return;
    constexpr int kMaxOutputTail = 16 * 1024;
    m_outputTail += QString::fromLocal8Bit(m_process->readAll());
    if (m_outputTail.size() > kMaxOutputTail)
        m_outputTail = m_outputTail.right(kMaxOutputTail);
}

void LauncherPartLaunch::reportProcessExit(int exitCode, QProcess::ExitStatus status)
{
    if (m_exitReported)
        return;
    m_exitReported = true;

    // Pick up anything the process wrote just before it died.
    drainProcessOutput();

    if (status == QProcess::NormalExit && exitCode == 0) {
        // The player quit the game: back to the idle button.
        emit gameStopped();
        return;
    }

    const QString memoryMessage = GameExitDiagnostics::diagnoseExit(
        exitCode, m_outputTail, m_requestedMb, m_totalMb, m_allowedMb);
    if (!memoryMessage.isEmpty()) {
        // Already in Hungarian with the RAM panel's numbers; passes through.
        emit failed(memoryMessage);
        return;
    }

    // Raw technical reason; LaunchTask translates it to a friendly message.
    emit failed(QStringLiteral("game process exited (code %1)").arg(exitCode));
}

QStringList LauncherPartLaunch::buildJvmArgs() const
{
    // Defensive clamping: the JVM refuses to start when -Xms is larger than
    // -Xmx or when a heap value is zero/negative, so never pass raw values.
    int maxMb = m_instance->maxMemoryMb();
    int minMb = m_instance->minMemoryMb();
    maxMb = qBound(512, maxMb, 65536);
    minMb = qBound(256, minMb, maxMb);

    QStringList args;
    args << QStringLiteral("-Xmx%1M").arg(maxMb);
    args << QStringLiteral("-Xms%1M").arg(minMb);
    args << QStringLiteral("-XX:+UseG1GC");
    args << QStringLiteral("-Djava.library.path=%1").arg(QDir::toNativeSeparators(m_instance->nativesDir()));

    // Loader JVM arguments from the generated manifest (for example Fabric's
    // -DFabricMcEmu). They are data from a version file, so the same allow-list
    // is applied here as at manifest build time: no agent, no boot classpath.
    QFile metadata(m_instance->instanceRoot() + QStringLiteral("/version.json"));
    if (metadata.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(metadata.read(1024 * 1024));
        if (doc.isObject()) {
            QStringList loaderArgs;
            for (const QJsonValue &value :
                 doc.object().value(QStringLiteral("jvm_args")).toArray()) {
                if (value.isString())
                    loaderArgs.append(value.toString());
            }
            args << VersionManifestBuilder::sanitizeJvmArgs(loaderArgs);
        }
    }
    return args;
}

QStringList LauncherPartLaunch::buildCommandLine(QString *error) const
{
    if (error)
        error->clear();
    if (!m_instance)
        return {};

    // Main class and asset index are metadata contracts: a missing key is a
    // named failure, never a guessed default.
    QString mainClass;
    QString assetIndexId;
    if (PackProfile *profile = m_instance->getPackProfile()) {
        mainClass = profile->mainClass();
        assetIndexId = profile->assetIndexId();
    }
    if (mainClass.isEmpty()) {
        if (error)
            *error = QStringLiteral("version.json is missing the required key: main_class");
        return {};
    }
    if (assetIndexId.isEmpty()) {
        if (error)
            *error = QStringLiteral("version.json is missing the required key: asset_index");
        return {};
    }

    // Classpath from the jars that already passed the path guards and exist on
    // disk. GamePaths::buildClasspath rejects anything outside the library dir.
    QStringList jarPaths;
    if (m_libraries)
        jarPaths = m_libraries->resolvedJars();
    const QString classpath = GamePaths::buildClasspath(m_instance->libDir(), jarPaths);
    if (classpath.isEmpty()) {
        if (error)
            *error = QStringLiteral("empty classpath: no resolved game jars to launch");
        return {};
    }

    QStringList args = buildJvmArgs();
    args << QStringLiteral("-cp") << classpath;
    args << mainClass;
    args << buildGameArgs();
    return args;
}

QProcessEnvironment LauncherPartLaunch::buildEnvironment() const
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    // The handoff file is written by the launcher right before the launch and
    // consumed by the mod during login. Point the game at it only when it
    // exists: a game started without the launcher must not be told to read a
    // ticket that is not there.
    const QString handoff = JoinTicketHandoff::handoffPath();
    if (QFileInfo::exists(handoff))
        env.insert(QLatin1String(kJoinTicketEnv), QDir::toNativeSeparators(handoff));
    return env;
}

QStringList LauncherPartLaunch::buildGameArgs() const
{
    QStringList args;
    const QString username = m_session ? m_session->username : QStringLiteral("Player");
    args << QStringLiteral("--username") << username;
    // A backend account has no Mojang UUID; the offline-mode server derives it
    // from the username, so pass that same value.
    QString uuid = m_session ? m_session->uuid : QString();
    if (uuid.isEmpty())
        uuid = offlineUuidFor(username);
    args << QStringLiteral("--uuid") << uuid;
    // Unusable on purpose; the join ticket travels through the handoff file.
    args << QStringLiteral("--accessToken") << QLatin1String(kRedactedAccessToken);
    QString gameVersion = QStringLiteral("1.20.1");
    if (PackProfile *profile = m_instance->getPackProfile()) {
        const QString declared = profile->getComponentVersion(QStringLiteral("net.minecraft"));
        if (!declared.isEmpty())
            gameVersion = declared;
    }
    args << QStringLiteral("--version") << gameVersion;
    // --versionType is optional and defaults to release; left out on purpose.
    args << QStringLiteral("--gameDir") << QDir::toNativeSeparators(m_instance->gameRoot());
    args << QStringLiteral("--assetsDir") << QDir::toNativeSeparators(m_instance->assetsDir());
    if (PackProfile *profile = m_instance->getPackProfile()) {
        const QString assetIndex = profile->assetIndexId();
        if (!assetIndex.isEmpty())
            args << QStringLiteral("--assetIndex") << assetIndex;
    }
    // --server/--port were removed in 1.20; --quickPlayMultiplayer is the
    // current "join this server" switch and takes address:port.
    if (m_target && !m_target->address.isEmpty()) {
        QString address = m_target->address;
        if (m_target->port != 0)
            address += QStringLiteral(":") + QString::number(m_target->port);
        args << QStringLiteral("--quickPlayMultiplayer") << address;
    }
    return args;
}
