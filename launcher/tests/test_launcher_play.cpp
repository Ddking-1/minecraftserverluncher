// SPDX-License-Identifier: GPL-3.0-only
// Qt Test for the launch wiring of MainWindow: the instance selector, the Play
// button, the launch log and the readable failure panel. No real JVM is started:
// the instances used here have no version.json, so the pipeline fails inside its
// second step (ResolveLibraries) before any process exists.
#include <QtTest>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QModelIndex>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>

#include "auth/TokenStorage.h"
#include "core/InstanceList.h"
#include "core/InstancePersistence.h"
#include "core/SettingsStore.h"
#include "gui/MainWindow.h"
#include "launch/LaunchTask.h"
#include "minecraft/MinecraftInstance.h"

namespace {

// Instance factory for the test list: a real MinecraftInstance rooted in a
// temporary directory that has no version.json (so the launch fails early).
std::unique_ptr<BaseInstance> makeTestInstance(const InstanceMetadata &meta, const QString &rootDir)
{
    auto instance = std::make_unique<MinecraftInstance>();
    instance->setId(meta.id);
    instance->setName(meta.name);
    instance->setInstanceRoot(rootDir);
    instance->load();
    return instance;
}

void writeInstanceMetadata(const QString &rootDir, const QString &id, const QString &name)
{
    QDir().mkpath(rootDir);
    QFile file(rootDir + QStringLiteral("/instance.json"));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;
    file.write(QStringLiteral("{\"id\":\"%1\",\"name\":\"%2\",\"type\":\"MinecraftInstance\"}")
                   .arg(id, name)
                   .toUtf8());
}

} // namespace

class TestLauncherPlay : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void windowExposesInstanceListAndPlayControls();
    void playIsDisabledWithoutSession();
    void playIsDisabledWithoutJava();
    void playIsDisabledInOfflineMode();
    void playIsEnabledWhenEverythingIsReady();
    void failedLaunchShowsReadableErrorAndReenablesPlay();

private:
    // Persist a valid (non-expired) token for `username` in the same location
    // MainWindow reads, so its normal session restore path produces a session.
    void seedSession(const QString &username);
    // One instance in a temp dir with no version.json: the pipeline fails at
    // ResolveLibraries with "missing library metadata".
    void makeSingleInstanceList(QTemporaryDir &dir, InstanceList *list);

    static const char *const kFakeJava;
};

const char *const TestLauncherPlay::kFakeJava = "C:/fake-jdk/bin/java.exe";

void TestLauncherPlay::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
}

void TestLauncherPlay::init()
{
    QFile::remove(MainWindow::defaultSettingsPath());
    TokenStorage storage(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
    storage.remove(QStringLiteral("alice"));
}

void TestLauncherPlay::cleanup()
{
    QFile::remove(MainWindow::defaultSettingsPath());
    TokenStorage storage(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
    storage.remove(QStringLiteral("alice"));
}

void TestLauncherPlay::seedSession(const QString &username)
{
    TokenStorage storage(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
    AuthSession session;
    session.username = username;
    session.access_token = QStringLiteral("token-abc");
    session.refresh_token = QStringLiteral("refresh-abc");
    session.expires_at = QDateTime::currentMSecsSinceEpoch() + 3600 * 1000;
    session.is_online = true;
    QVERIFY(storage.save(session));

    SettingsStore::Settings settings = SettingsStore::defaults();
    settings.backendUrl = QStringLiteral("https://api.example.com");
    settings.username = username;
    settings.offlineMode = false;
    QVERIFY(SettingsStore::save(MainWindow::defaultSettingsPath(), settings));
}

void TestLauncherPlay::makeSingleInstanceList(QTemporaryDir &dir, InstanceList *list)
{
    QVERIFY(dir.isValid());
    writeInstanceMetadata(dir.path() + QStringLiteral("/alpha"), QStringLiteral("alpha"),
                          QStringLiteral("Alpha"));
    list->setInstancesDir(dir.path());
    list->setInstanceFactory(&makeTestInstance);
    QVERIFY(list->loadList());
    QCOMPARE(list->count(), 1);
}

void TestLauncherPlay::windowExposesInstanceListAndPlayControls()
{
    MainWindow window;
    QVERIFY2(window.findChild<QListView *>(QStringLiteral("instanceListView")) != nullptr,
             "the window must show the instance list");
    QVERIFY2(window.findChild<QPushButton *>(QStringLiteral("playButton")) != nullptr,
             "the window must have a Play button");
    QVERIFY2(window.findChild<QPlainTextEdit *>(QStringLiteral("launchLogView")) != nullptr,
             "the window must show the launch log");
    QVERIFY2(window.findChild<QLabel *>(QStringLiteral("launchStatusLabel")) != nullptr,
             "the window must explain launch state and failures");
    QVERIFY2(window.findChild<QLabel *>(QStringLiteral("javaStatusLabel")) != nullptr,
             "the window must say whether a Java runtime was found");
    // The stylesheet ships as a resource, so it exists in the test binary too.
    QVERIFY2(!window.styleSheet().isEmpty(), "the window must apply the stylesheet resource");
}

void TestLauncherPlay::playIsDisabledWithoutSession()
{
    QTemporaryDir instances;
    MainWindow window;
    window.setJavaResolver([] { return QString(kFakeJava); });
    InstanceList list;
    makeSingleInstanceList(instances, &list);
    window.setInstanceList(&list);

    auto *play = window.findChild<QPushButton *>(QStringLiteral("playButton"));
    auto *status = window.findChild<QLabel *>(QStringLiteral("launchStatusLabel"));
    QVERIFY(play != nullptr && status != nullptr);
    QVERIFY(!window.isLoggedIn());
    QVERIFY2(!play->isEnabled(), "Play must be disabled without a session");
    QVERIFY2(status->text().contains(QString::fromUtf8("Jelentkezz be")), qPrintable(status->text()));

    // Playing anyway must be refused with an explanation, not a crash.
    QVERIFY(QMetaObject::invokeMethod(&window, "onPlayClicked", Qt::DirectConnection));
    QVERIFY2(!window.isLaunching(), "no launch may start without a session");
    QVERIFY2(status->text().contains(QString::fromUtf8("Nincs bejelentkezve")),
             qPrintable(status->text()));
}

void TestLauncherPlay::playIsDisabledWithoutJava()
{
    QTemporaryDir instances;
    seedSession(QStringLiteral("alice"));
    MainWindow window;
    // The detector seam returns an empty path: no Java 21+ on this machine.
    window.setJavaResolver([] { return QString(); });
    InstanceList list;
    makeSingleInstanceList(instances, &list);
    window.setInstanceList(&list);

    auto *play = window.findChild<QPushButton *>(QStringLiteral("playButton"));
    auto *javaStatus = window.findChild<QLabel *>(QStringLiteral("javaStatusLabel"));
    QVERIFY(play != nullptr && javaStatus != nullptr);
    QVERIFY2(window.isLoggedIn(), "the session must be restored for this case");
    QVERIFY2(!play->isEnabled(), "Play must be disabled when no Java runtime is found");
    // The panel names Java and tells the player what to do.
    QVERIFY2(javaStatus->text().contains(QStringLiteral("Java")), qPrintable(javaStatus->text()));
    QVERIFY2(javaStatus->text().contains(QString::fromUtf8("Telepíts")),
             qPrintable(javaStatus->text()));
}

void TestLauncherPlay::playIsDisabledInOfflineMode()
{
    QTemporaryDir instances;
    seedSession(QStringLiteral("alice"));

    // Offline mode in the persisted settings: the window loads it on startup.
    SettingsStore::Settings settings;
    QVERIFY(SettingsStore::load(MainWindow::defaultSettingsPath(), settings));
    settings.offlineMode = true;
    QVERIFY(SettingsStore::save(MainWindow::defaultSettingsPath(), settings));

    MainWindow window;
    window.setJavaResolver([] { return QString(kFakeJava); });
    InstanceList list;
    makeSingleInstanceList(instances, &list);
    window.setInstanceList(&list);

    auto *play = window.findChild<QPushButton *>(QStringLiteral("playButton"));
    auto *status = window.findChild<QLabel *>(QStringLiteral("launchStatusLabel"));
    QVERIFY(play != nullptr && status != nullptr);
    QVERIFY2(!play->isEnabled(), "Play must be disabled in offline mode");
    QVERIFY2(status->text().contains(QString::fromUtf8("Offline")), qPrintable(status->text()));
}

void TestLauncherPlay::playIsEnabledWhenEverythingIsReady()
{
    QTemporaryDir instances;
    seedSession(QStringLiteral("alice"));

    MainWindow window;
    window.setJavaResolver([] { return QString(kFakeJava); });
    InstanceList list;
    makeSingleInstanceList(instances, &list);
    window.setInstanceList(&list);

    QVERIFY(window.isLoggedIn());
    QCOMPARE(window.instanceList(), &list);

    auto *play = window.findChild<QPushButton *>(QStringLiteral("playButton"));
    auto *view = window.findChild<QListView *>(QStringLiteral("instanceListView"));
    auto *detail = window.findChild<QLabel *>(QStringLiteral("instanceDetailLabel"));
    auto *status = window.findChild<QLabel *>(QStringLiteral("launchStatusLabel"));
    QVERIFY(play != nullptr && view != nullptr && detail != nullptr && status != nullptr);
    QCOMPARE(view->model(), &list);
    QCOMPARE(view->model()->rowCount(), 1);

    // Selecting an instance is what enables Play (one Play button + a selector,
    // not a button per row: the launch is a single global action and the panel
    // has to explain one state, not N).
    view->setCurrentIndex(view->model()->index(0, 0));
    // Simulate the click the user makes on the row.
    QVERIFY(QMetaObject::invokeMethod(view, "clicked", Qt::DirectConnection,
                                      Q_ARG(QModelIndex, view->model()->index(0, 0))));
    QVERIFY2(play->isEnabled(), qPrintable(status->text()));
    QVERIFY2(detail->text().contains(QStringLiteral("Alpha")), qPrintable(detail->text()));
    QVERIFY2(status->text().contains(QString::fromUtf8("Kész az indításra")),
             qPrintable(status->text()));
}

void TestLauncherPlay::failedLaunchShowsReadableErrorAndReenablesPlay()
{
    QTemporaryDir instances;
    seedSession(QStringLiteral("alice"));

    MainWindow window;
    // VerifyJava is never reached: the pipeline fails before it, inside
    // ResolveLibraries, because the test instance has no version.json.
    window.setJavaResolver([] { return QString(kFakeJava); });
    InstanceList list;
    makeSingleInstanceList(instances, &list);
    window.setInstanceList(&list);

    auto *view = window.findChild<QListView *>(QStringLiteral("instanceListView"));
    auto *play = window.findChild<QPushButton *>(QStringLiteral("playButton"));
    auto *status = window.findChild<QLabel *>(QStringLiteral("launchStatusLabel"));
    auto *logView = window.findChild<QPlainTextEdit *>(QStringLiteral("launchLogView"));
    QVERIFY(view != nullptr && play != nullptr && status != nullptr && logView != nullptr);

    view->setCurrentIndex(view->model()->index(0, 0));
    QVERIFY(QMetaObject::invokeMethod(view, "clicked", Qt::DirectConnection,
                                      Q_ARG(QModelIndex, view->model()->index(0, 0))));
    QVERIFY(play->isEnabled());

    QVERIFY(QMetaObject::invokeMethod(&window, "onPlayClicked", Qt::DirectConnection));

    // The raw technical reason reaches the log view ...
    QVERIFY2(logView->toPlainText().contains(QStringLiteral("missing library metadata")),
             qPrintable(logView->toPlainText()));
    // ... while the player-facing labels never echo that English path.
    QVERIFY2(!status->text().contains(QStringLiteral("version.json")), qPrintable(status->text()));
    QVERIFY2(status->text().contains(QString::fromUtf8("Az indítás nem sikerült")),
             qPrintable(status->text()));
    // Play comes back once the launch is over.
    QVERIFY2(!window.isLaunching(), "the launch must not stay in progress after a failure");
    QVERIFY2(play->isEnabled(), "Play must be enabled again after a failure");

    // A second attempt is possible, i.e. the panel is not wedged.
    QVERIFY(QMetaObject::invokeMethod(&window, "onPlayClicked", Qt::DirectConnection));
    QVERIFY2(!window.isLaunching(), "a retry must also settle");
}

QTEST_MAIN(TestLauncherPlay)
#include "test_launcher_play.moc"
