// SPDX-License-Identifier: GPL-3.0-only
// Launcher entry point. Builds the instance list, hands it to the main window,
// and keeps the CLI behaviour (--version, --filter) intact.
#include <QApplication>
#include <QDebug>
#include <QDir>
#include <QStringList>

#include "core/InstancePersistence.h"
#include "core/BaseInstance.h"
#include "core/InstanceList.h"
#include "core/Version.h"
#include "minecraft/MinecraftInstance.h"
#include "game/MinecraftLauncher.h"
#include "gui/MainWindow.h"

namespace {

struct CliOptions
{
    QString instancesDir;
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
        }
    }
    return options;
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
    QApplication app(argc, argv);
    // Stable identity for QStandardPaths: launcher.json (AppConfigLocation) and
    // the DPAPI-protected token store (AppDataLocation) live under these.
    QCoreApplication::setOrganizationName(QStringLiteral("MinecraftServerLauncher"));
    QCoreApplication::setApplicationName(QStringLiteral("MinecraftLauncher"));
    QCoreApplication::setApplicationVersion(LauncherVersion::kVersion);

    const CliOptions options = parseArgs(app.arguments().mid(1));

    if (options.showVersion) {
        qInfo().noquote() << LauncherVersion::kName << LauncherVersion::kVersion
                          << "(" << LauncherVersion::kBuildInfo << ")";
        return 0;
    }

    // The list must outlive the window: the window only holds a pointer to it.
    // Declared first, destroyed last.
    InstanceList list;
    list.setInstancesDir(options.instancesDir);
    list.setInstanceFactory(&makeInstance);

    MainWindow window;

    if (!list.loadList()) {
        // First run on a fresh machine: the instances directory does not exist
        // yet. Create it and continue with an empty list - exiting here closed
        // the launcher right after the window appeared.
        if (!QDir().mkpath(options.instancesDir) || !list.loadList())
            qWarning() << "Could not load instances from" << options.instancesDir;
    }

    applyFilter(list, options.filter);

    int shown = 0;
    for (int i = 0; i < list.count(); ++i) {
        BaseInstance *inst = list.at(i);
        qInfo() << " -" << inst->id() << ":" << inst->name();
        ++shown;
    }
    qInfo() << "Loaded" << list.count() << "instance(s) from" << options.instancesDir
            << "- showing" << shown;

    window.setInstanceList(&list);
    window.show();

    return app.exec();
}
