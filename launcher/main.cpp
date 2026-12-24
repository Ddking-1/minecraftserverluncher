// SPDX-License-Identifier: GPL-3.0-only
// Launcher entry point. The composition root: install file logging, start the
// update check, build the instance list, hand it to the main window, and keep
// the CLI behaviour (--version, --filter).
#include <cstdio>

#include <QApplication>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QStandardPaths>
#include <QStringList>
#include <QVector>

#ifdef Q_OS_WIN
#  include <windows.h>
#endif

#include "app/AppStartup.h"
#include "app/LegacyDataMigration.h"
#include "app/UpdateManagerSource.h"
#include "core/InstancePersistence.h"
#include "core/BaseInstance.h"
#include "core/InstanceList.h"
#include "core/Version.h"
#include "minecraft/MinecraftInstance.h"
#include "gui/LauncherWindow.h"

namespace {

struct CliOptions
{
    QString instancesDir;
    bool instancesDirSet = false;
    QString filter;
    bool showVersion = false;
};

CliOptions parseArgs(const QStringList &args)
{
    CliOptions options;
    options.instancesDir = QStringLiteral("instances");

    for (int i = 0; i < args.size(); ++i) {
        const QString arg = args.at(i);
        if (arg == QLatin1String("--version") || arg == QLatin1String("-v")
            || arg == QLatin1String("--help") || arg == QLatin1String("-h")) {
            options.showVersion = true;
        } else if (arg == QLatin1String("--filter") || arg == QLatin1String("-f")) {
            if (i + 1 < args.size())
                options.filter = args.at(++i);
        } else if (arg.startsWith(QLatin1String("--filter="))) {
            options.filter = arg.mid(static_cast<int>(qstrlen("--filter=")));
        } else if (!arg.startsWith(QLatin1Char('-'))) {
            options.instancesDir = arg;
            options.instancesDirSet = true;
        }
    }
    return options;
}

// An installed launcher runs from Program Files (or from System32 when a
// shortcut has no working directory), where a plain user cannot create files.
// The old default, the relative path "instances", made mkpath fail there, so
// no instance was ever created and the hub said "Nincs játék példány".
// Rule: an existing writable ./instances wins (development runs), otherwise a
// per-user directory under AppData.
QString resolveInstancesDir(const CliOptions &options)
{
    if (options.instancesDirSet)
        return options.instancesDir;

    const QString localDir = QDir::current().absoluteFilePath(QStringLiteral("instances"));
    if (QFileInfo(localDir).isDir()) {
        const QString probe = localDir + QStringLiteral("/.write-probe-")
                              + QString::number(QCoreApplication::applicationPid());
        if (QDir().mkpath(probe)) {
            QDir(probe).removeRecursively();
            return localDir;
        }
    }

    QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (base.isEmpty())
        base = QDir::homePath() + QStringLiteral("/.barelauncher");
    return base + QStringLiteral("/instances");
}

std::unique_ptr<BaseInstance> makeInstance(const InstanceMetadata &meta, const QString &rootDir)
{
    auto inst = std::make_unique<MinecraftInstance>();
    inst->setId(meta.id);
    inst->setName(meta.name);
    inst->setInstanceRoot(rootDir);
    inst->load();
    return inst;
}

// The filter is a CLI convenience for narrowing what the window shows. The
// window always receives a real InstanceList; when a filter is given, that
// list holds only the matching instances.
void applyFilter(InstanceList &list, const QString &filter)
{
    if (filter.isEmpty())
        return;
    for (int i = list.count() - 1; i >= 0; --i) {
        BaseInstance *inst = list.at(i);
        const bool matches = inst->id().contains(filter, Qt::CaseInsensitive)
                             || inst->name().contains(filter, Qt::CaseInsensitive);
        if (!matches) {
            qInfo() << " - filtered out" << inst->id() << ":" << inst->name();
            list.removeInstance(i);
        }
    }
}

} // namespace

int main(int argc, char *argv[])
{
    // The CLI check runs before QApplication exists. --version must work even
    // when Qt cannot initialise (a broken Qt install is exactly when someone
    // runs it), and it must not pay for constructing a GUI application.
    QStringList rawArgs;
    rawArgs.reserve(argc > 1 ? argc - 1 : 0);
    for (int i = 1; i < argc; ++i)
        rawArgs.append(QString::fromLocal8Bit(argv[i]));

    const CliOptions options = parseArgs(rawArgs);

    // --version must stay a pure CLI call: no log file, no network, no window.
    if (options.showVersion) {
        // Written to stdout directly instead of through qInfo. Qt's default
        // message handler does not reach the console of this Windows build, and
        // a CLI flag whose only job is to print one line must not depend on the
        // logging backend.
        const QByteArray line = QStringLiteral("%1 %2 (%3)\n")
                                    .arg(QLatin1String(LauncherVersion::kName),
                                         QLatin1String(LauncherVersion::kVersion),
                                         QLatin1String(LauncherVersion::kBuildInfo))
                                    .toUtf8();
#ifdef Q_OS_WIN
        // The binary is a GUI-subsystem executable, so starting the launcher
        // never opens a stray console window. That also means it usually has no
        // stdout of its own: it inherits one only when the caller redirected it,
        // and otherwise has to borrow the console it was started from.
        //
        // Written through the handle rather than through freopen: freopen would
        // replace an inherited redirect and print to the console instead of the
        // caller's file, which silently broke "--version > file".
        HANDLE handle = GetStdHandle(STD_OUTPUT_HANDLE);
        if (handle == nullptr || handle == INVALID_HANDLE_VALUE) {
            if (AttachConsole(ATTACH_PARENT_PROCESS))
                handle = GetStdHandle(STD_OUTPUT_HANDLE);
        }
        if (handle != nullptr && handle != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteFile(handle, line.constData(), static_cast<DWORD>(line.size()), &written, nullptr);
        } else {
            // No console and no redirect (started from Explorer): there is
            // nowhere for this line to go, and that is not an error.
            std::fwrite(line.constData(), 1, static_cast<size_t>(line.size()), stdout);
            std::fflush(stdout);
        }
#else
        std::fwrite(line.constData(), 1, static_cast<size_t>(line.size()), stdout);
        std::fflush(stdout);
#endif
        return 0;
    }

    QApplication app(argc, argv);
    // BareLauncher's multi-resolution mark: the taskbar, the window switcher
    // and the Alt+Tab icon follow the embedded PNG sizes (16..256 px).
    QIcon appIcon;
    for (int size : {16, 20, 24, 32, 40, 48, 64, 128, 256}) {
        appIcon.addFile(QStringLiteral(":/branding/nether-portal-icon-%1.png").arg(size),
                        QSize(size, size));
    }
    QApplication::setWindowIcon(appIcon);

    // Stable identity for QStandardPaths: launcher.json (AppConfigLocation) and
    // the DPAPI-protected token store (AppDataLocation) live under these.
    QCoreApplication::setOrganizationName(QStringLiteral("BareLauncher"));
    QCoreApplication::setApplicationName(QStringLiteral("BareLauncher"));
    QCoreApplication::setApplicationVersion(LauncherVersion::kVersion);

    // One-time, non-destructive move of the old MinecraftServerLauncher data
    // directories to the BareLauncher identity. Must run before the log file is
    // installed, otherwise the new directory would already exist and block the
    // directory rename.
    const QVector<LegacyDataMigration::Result> migrations =
        LegacyDataMigration::migrateLegacyAppData();

    // From here on the launcher is a GUI application, so every qInfo/qWarning
    // in every module goes to a rotating log file the player can send in a crash
    // report. Installed before the window is built so early warnings are kept.
    const QtMessageHandler previousHandler =
        AppStartup::installFileLogging(AppStartup::defaultLogPath());
    Q_UNUSED(previousHandler);
    for (const LegacyDataMigration::Result &migration : migrations) {
        if (!migration.attempted)
            continue;
        qInfo() << "legacy app data migration" << migration.oldPath << "->"
                << migration.newPath << "migrated:" << migration.migrated
                << "renamed:" << migration.renamed << "rewritten:"
                << migration.rewrittenFiles.size() << migration.error;
    }
    qInfo() << "launcher starting" << LauncherVersion::kVersion;

    // The list must outlive the window: the window only holds a pointer to it.
    // Declared first, destroyed last.
    const QString instancesDir = resolveInstancesDir(options);
    InstanceList list;
    list.setInstancesDir(instancesDir);
    list.setInstanceFactory(&makeInstance);

    LauncherWindow window;

    if (!list.loadList()) {
        // First run on a fresh machine: the instances directory does not exist
        // yet. Create it and continue with an empty list - exiting here closed
        // the launcher right after the window appeared.
        if (!QDir().mkpath(instancesDir) || !list.loadList())
            qWarning() << "Could not load instances from" << instancesDir;
    }

    applyFilter(list, options.filter);

    int shown = 0;
    for (int i = 0; i < list.count(); ++i) {
        BaseInstance *inst = list.at(i);
        qInfo() << " -" << inst->id() << ":" << inst->name();
        ++shown;
    }
    qInfo() << "Loaded" << list.count() << "instance(s) from" << instancesDir
            << "- showing" << shown;

    window.setInstanceList(&list);

    // The update check runs through UpdateManager (HMAC-verified manifest) but
    // only when a signing key was supplied by the build configuration. Without a
    // key every manifest is rejected, so checking would only be noise. The key
    // is read from the environment of the build, never hardcoded in the repo.
    {
        QString signingKey = qEnvironmentVariable("MCSERVER_UPDATE_SIGNING_KEY").trimmed();
#ifdef MCSERVER_UPDATE_SIGNING_KEY_DEFAULT
        if (signingKey.isEmpty())
            signingKey = QStringLiteral(MCSERVER_UPDATE_SIGNING_KEY_DEFAULT);
#endif
        if (signingKey.isEmpty()) {
            qInfo() << "update check skipped: no signing key configured";
        } else {
            auto *source = new UpdateManagerSource(&window);
            source->setEndpoints(window.backendUrl(), LauncherVersion::kVersion);
            source->setSigningKey(signingKey);
            const auto startCheck = [&window](const QString &signingKey) {
                auto *source = new UpdateManagerSource(&window);
                source->setEndpoints(window.backendUrl(), LauncherVersion::kVersion);
                source->setSigningKey(signingKey);
                AppStartup::startUpdateCheck(
                    source,
                    [&window](const QString &version, const QString &url, const QString &sha256,
                              bool mandatory) {
                        window.showUpdateAvailable(version, url, sha256, mandatory);
                    },
                    [&window](const QString &reason) {
                        window.showUpdateCheckFailed(reason);
                    });
            };
            startCheck(signingKey);
            window.setUpdateCheckAvailable(true);
            QObject::connect(&window, &LauncherWindow::updateCheckRequested, &window,
                             [startCheck, signingKey]() { startCheck(signingKey); });
        }
    }

    window.show();

    return app.exec();
}
