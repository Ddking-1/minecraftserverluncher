// SPDX-License-Identifier: GPL-3.0-only
// Offscreen tests for the redesigned shell: the auth entry screen, the hub
// composition, the settings overlay, the theme choice and the rule that the
// admin card does not exist without permission.
#include <QtTest>

#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSlider>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTemporaryDir>

#include "core/SettingsStore.h"
#include "gui/LauncherWindow.h"

class TestLauncherWindow : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }
    void init() { QFile::remove(LauncherWindow::defaultSettingsPath()); }
    void cleanup() { QFile::remove(LauncherWindow::defaultSettingsPath()); }

    void startsOnTheWelcomeScreen();
    void oldSidebarIsGone();
    void settingsOpenAsOverlayAndCloseWithEscape();
    void themeChoiceIsAppliedAndPersisted();
    void adminCardDoesNotExistWithoutPermission();
    void hubTierFollowsWidth();
    void playIsDisabledWithoutSession();
    void titleBarHasTheThreeWindowButtons();
};

void TestLauncherWindow::startsOnTheWelcomeScreen()
{
    LauncherWindow window;
    QCOMPARE(window.currentScreen(), LauncherWindow::Screen::Auth);

    auto *stack = window.findChild<QStackedWidget *>(QStringLiteral("launcherScreens"));
    QVERIFY(stack != nullptr);
    QCOMPARE(stack->currentIndex(), 0);

    auto *auth = window.findChild<QWidget *>(QStringLiteral("authView"));
    QVERIFY(auth != nullptr);
    QVERIFY(auth->isVisibleTo(&window));
    QVERIFY(window.findChild<QLineEdit *>(QStringLiteral("loginUsernameEdit")) != nullptr);
    QVERIFY(window.findChild<QPushButton *>(QStringLiteral("loginButton")) != nullptr);
}

void TestLauncherWindow::oldSidebarIsGone()
{
    LauncherWindow window;
    // The page shell was replaced by the hub; these must not exist any more.
    for (const char *name : {"navPlayButton", "navAccountButton", "navSettingsButton",
                             "navToolsButton", "sidebar"}) {
        QVERIFY2(window.findChild<QWidget *>(QString::fromLatin1(name)) == nullptr, name);
    }
    QVERIFY(window.findChild<QWidget *>(QStringLiteral("hub")) != nullptr);
    QVERIFY(window.findChild<QPushButton *>(QStringLiteral("playButton")) != nullptr);
    QVERIFY(window.findChild<QPushButton *>(QStringLiteral("settingsButton")) != nullptr);
}

void TestLauncherWindow::settingsOpenAsOverlayAndCloseWithEscape()
{
    LauncherWindow window;
    window.resize(1024, 576);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *settings = window.findChild<QPushButton *>(QStringLiteral("settingsButton"));
    QVERIFY(settings != nullptr);
    QVERIFY(!window.isSettingsOpen());

    settings->click();
    QVERIFY(window.isSettingsOpen());
    QVERIFY(window.findChild<QWidget *>(QStringLiteral("settingsOverlay"))->isVisible());
    QVERIFY(window.findChild<QPushButton *>(QStringLiteral("logoutButton")) != nullptr);
    QVERIFY(window.findChild<QSlider *>(QStringLiteral("ramSlider")) != nullptr);
    QVERIFY(window.findChild<QLineEdit *>(QStringLiteral("backendUrlEdit")) != nullptr);

    // Esc closes the overlay and leaves the hub in place.
    QTest::keyClick(&window, Qt::Key_Escape);
    QVERIFY(!window.isSettingsOpen());

    window.findChild<QPushButton *>(QStringLiteral("settingsCloseButton"))->click();
    QVERIFY(!window.isSettingsOpen());
}

void TestLauncherWindow::themeChoiceIsAppliedAndPersisted()
{
    LauncherWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QCOMPARE(window.themeMode(), Theme::Mode::Dark);

    window.findChild<QPushButton *>(QStringLiteral("settingsButton"))->click();
    auto *light = window.findChild<QPushButton *>(QStringLiteral("themeLightButton"));
    QVERIFY(light != nullptr);
    light->click();
    QCOMPARE(window.themeMode(), Theme::Mode::Light);

    SettingsStore::Settings stored;
    QVERIFY(SettingsStore::load(window.settingsPath(), stored));
    QCOMPARE(stored.theme, QStringLiteral("light"));

    // A new window restores the saved choice.
    LauncherWindow reloaded;
    QCOMPARE(reloaded.themeMode(), Theme::Mode::Light);
}

void TestLauncherWindow::adminCardDoesNotExistWithoutPermission()
{
    LauncherWindow window;
    QVERIFY(!window.adminCardExists());
    QVERIFY(window.findChild<QWidget *>(QStringLiteral("adminCard")) == nullptr);

    window.setAdminForTesting(true);
    QVERIFY(window.adminCardExists());
    QVERIFY(window.findChild<QWidget *>(QStringLiteral("adminCard")) != nullptr);
    QVERIFY(window.findChild<QPushButton *>(QStringLiteral("adminButton")) != nullptr);

    window.setAdminForTesting(false);
    QVERIFY(!window.adminCardExists());
}

void TestLauncherWindow::hubTierFollowsWidth()
{
    LauncherWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.resize(1600, 900);
    QCoreApplication::processEvents();
    QCOMPARE(window.hubTier(), LauncherWindow::Tier::Wide);
    window.resize(1000, 900);
    QCoreApplication::processEvents();
    QCOMPARE(window.hubTier(), LauncherWindow::Tier::Regular);
    window.resize(640, 400);
    QCoreApplication::processEvents();
    QCOMPARE(window.hubTier(), LauncherWindow::Tier::Compact);

    // The right rail disappears on the compact tier and the skin survives.
    window.resize(640, 500);
    QCoreApplication::processEvents();
    QVERIFY(!window.findChild<QWidget *>(QStringLiteral("hubRail"))->isVisibleTo(&window));
    // The hub is not the current page, so visibility is checked per widget.
    QVERIFY(!window.findChild<QWidget *>(QStringLiteral("skinStage"))->isHidden());

    // Below 420 lp height the skin gives way to the play button.
    window.resize(1200, 380);
    QCoreApplication::processEvents();
    QVERIFY(window.findChild<QWidget *>(QStringLiteral("skinStage"))->isHidden());
    QVERIFY(!window.findChild<QPushButton *>(QStringLiteral("playButton"))->isHidden());
}

void TestLauncherWindow::playIsDisabledWithoutSession()
{
    LauncherWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(!window.isLoggedIn());
    auto *play = window.findChild<QPushButton *>(QStringLiteral("playButton"));
    QVERIFY(play != nullptr);
    QVERIFY(!play->isEnabled());

    // The sign-in form is the entry point instead of the hub.
    QCOMPARE(window.currentScreen(), LauncherWindow::Screen::Auth);
    QVERIFY(window.findChild<QWidget *>(QStringLiteral("authView"))->isVisible());
}

void TestLauncherWindow::titleBarHasTheThreeWindowButtons()
{
    LauncherWindow window;
    window.resize(1024, 576);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    QVERIFY(window.windowFlags().testFlag(Qt::FramelessWindowHint));
    QVERIFY(window.findChild<QWidget *>(QStringLiteral("titleBar")) != nullptr);
    QVERIFY(window.findChild<QPushButton *>(QStringLiteral("windowMinimizeButton")) != nullptr);
    QVERIFY(window.findChild<QPushButton *>(QStringLiteral("windowMaximizeButton")) != nullptr);
    QVERIFY(window.findChild<QPushButton *>(QStringLiteral("windowCloseButton")) != nullptr);

    auto *maximize = window.findChild<QPushButton *>(QStringLiteral("windowMaximizeButton"));
    maximize->click();
    QVERIFY(window.isMaximized());
    maximize->click();
    QVERIFY(!window.isMaximized());
}

QTEST_MAIN(TestLauncherWindow)
#include "test_launcher_window.moc"
