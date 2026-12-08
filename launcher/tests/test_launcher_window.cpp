// SPDX-License-Identifier: GPL-3.0-only
// Offscreen tests for the redesigned shell: the auth entry screen, the hub
// composition, the settings overlay, the theme choice and the rule that the
// admin card does not exist without permission.
#include <QtTest>

#include <QFile>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QSignalSpy>
#include <QSlider>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTemporaryDir>

#include "core/SettingsStore.h"
#include "gui/LauncherWindow.h"
#include "gui/SkinView.h"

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
    void skinViewRendersAWalkingCharacter();
    void hubWorksWithoutServerConfig();
    void configTwoServersDriveTheHub();
    void configSingleServerHidesSelector();
    void versionGateHidesTheLaunchButton();
    void validAccentIsAppliedAndRejectedFallsBack();
    void settingsServerCardShowsConfigState();
};

namespace {

QByteArray twoServerPayload()
{
    return R"JSON({"servers":[
      {
        "id": "alpha",
        "display_name": "Alfa Szerver",
        "banner_url": "https://cdn.example.com/alpha.png",
        "background": {
          "light": "https://cdn.example.com/light.png",
          "dark": "https://cdn.example.com/dark.png",
          "blur": 12,
          "scrim": 40
        },
        "theme": { "accent_fill": "#276B4C", "on_accent": "#FFFFFF" },
        "play_button": { "label": "BELÉPÉS" },
        "links": [
          { "id": "shop", "label": "Bolt", "url": "https://shop.example.com", "new": true },
          { "id": "bad", "label": "Bad", "url": "javascript:alert(1)" }
        ]
      },
      {
        "id": "beta",
        "display_name": "Béta Szerver",
        "min_launcher_version": "0.0.1",
        "play_button": { "label": "CSATLAKOZÁS" }
      }
    ]})JSON";
}

} // namespace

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

void TestLauncherWindow::skinViewRendersAWalkingCharacter()
{
    LauncherWindow window;
    window.resize(1200, 800);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *skin = window.findChild<SkinView *>(QStringLiteral("skinStage"));
    QVERIFY(skin != nullptr);
    skin->setWalking(false);
    QVERIFY(!skin->isWalking());

    const float before = skin->walkPhase();
    skin->advanceAnimation(0.8); // half of the 1.6 s cycle
    QVERIFY(qAbs(skin->walkPhase() - (before + static_cast<float>(M_PI))) < 0.01f);

    skin->setYawDegrees(35.0f);
    QCOMPARE(skin->yawDegrees(), 35.0f);

    // The painter really draws the blocky character: the grab has opaque
    // pixels, and it changes when the model turns.
    const QImage front = skin->grab().toImage();
    QVERIFY(!front.isNull());
    int opaque = 0;
    for (int y = 0; y < front.height(); ++y) {
        for (int x = 0; x < front.width(); ++x) {
            if (front.pixelColor(x, y).alpha() > 0)
                ++opaque;
        }
    }
    QVERIFY(opaque > 1000);

    skin->setYawDegrees(0.0f);
    const QImage flat = skin->grab().toImage();
    const QImage turned = [&]() {
        skin->setYawDegrees(70.0f);
        return skin->grab().toImage();
    }();
    QVERIFY(flat != turned);
}

void TestLauncherWindow::hubWorksWithoutServerConfig()
{
    LauncherWindow window;
    window.resize(1024, 576);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    // No config endpoint: exactly the built-in hub, nothing invented.
    QVERIFY(!window.isUpdateRequired());
    auto *play = window.findChild<QPushButton *>(QStringLiteral("playButton"));
    QVERIFY(play != nullptr);
    QCOMPARE(play->text(), QStringLiteral("JÁTÉK INDÍTÁSA"));
    QVERIFY(!play->isHidden());

    auto *selector = window.findChild<QPushButton *>(QStringLiteral("serverSelector"));
    QVERIFY(selector != nullptr);
    QVERIFY(selector->isHidden()); // no instances, no config servers

    QVERIFY(window.findChild<QWidget *>(QStringLiteral("hubExtraButtons"))->isHidden());
    QVERIFY(window.findChild<QWidget *>(QStringLiteral("updateGate"))->isHidden());

    auto *backdrop = window.findChild<QWidget *>(QStringLiteral("hubBackdrop"));
    QVERIFY(backdrop != nullptr);
    QVERIFY(!backdrop->isHidden());
    QVERIFY(backdrop->testAttribute(Qt::WA_TransparentForMouseEvents));
}

void TestLauncherWindow::configTwoServersDriveTheHub()
{
    LauncherWindow window;
    window.resize(1200, 800);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.applyLauncherConfigForTesting(twoServerPayload());

    auto *selector = window.findChild<QPushButton *>(QStringLiteral("serverSelector"));
    QVERIFY(selector != nullptr);
    QVERIFY(!selector->isHidden());
    QCOMPARE(selector->text(), QStringLiteral("Alfa Szerver"));

    // No downloaded banner in the test mode: the display name is the fallback.
    auto *banner = window.findChild<QLabel *>(QStringLiteral("hubBanner"));
    QVERIFY(banner != nullptr);
    QCOMPARE(banner->text(), QStringLiteral("Alfa Szerver"));
    QVERIFY(!banner->isHidden());

    auto *play = window.findChild<QPushButton *>(QStringLiteral("playButton"));
    QCOMPARE(play->text(), QStringLiteral("BELÉPÉS"));

    auto *extra = window.findChild<QWidget *>(QStringLiteral("hubExtraButtons"));
    QVERIFY(extra != nullptr);
    QVERIFY(!extra->isHidden());
    const QList<QPushButton *> linkButtons = extra->findChildren<QPushButton *>(
        QStringLiteral("hubExtraButton"), Qt::FindDirectChildrenOnly);
    QCOMPARE(linkButtons.size(), 1); // javascript: is dropped by the parser
    QCOMPARE(linkButtons.first()->text(), QStringLiteral("Bolt"));
    auto *newDot = extra->findChild<QWidget *>(QStringLiteral("linkNewDot"));
    QVERIFY2(newDot != nullptr, "a link marked new carries a static accent dot");
    QVERIFY(!newDot->isHidden());

    // The selector lists both servers, with a check mark on the active one.
    QMenu *menu = selector->menu();
    QVERIFY(menu != nullptr);
    QVERIFY(QMetaObject::invokeMethod(menu, "aboutToShow", Qt::DirectConnection));
    QCOMPARE(menu->actions().size(), 2);
    QCOMPARE(menu->actions().at(0)->text(), QStringLiteral("Alfa Szerver"));
    QVERIFY(menu->actions().at(0)->isChecked());
    QVERIFY(!menu->actions().at(1)->isChecked());

    menu->actions().at(1)->trigger();
    QCOMPARE(selector->text(), QStringLiteral("Béta Szerver"));
    QCOMPARE(play->text(), QStringLiteral("CSATLAKOZÁS"));

    SettingsStore::Settings stored;
    QVERIFY(SettingsStore::load(window.settingsPath(), stored));
    QCOMPARE(stored.serverId, QStringLiteral("beta"));

    // A new window reopens the persisted choice once the config arrives.
    LauncherWindow reloaded;
    reloaded.applyLauncherConfigForTesting(twoServerPayload());
    QCOMPARE(reloaded.findChild<QPushButton *>(QStringLiteral("serverSelector"))->text(),
             QStringLiteral("Béta Szerver"));
}

void TestLauncherWindow::configSingleServerHidesSelector()
{
    LauncherWindow window;
    window.applyLauncherConfigForTesting(
        R"JSON({"servers":[{"id":"solo","display_name":"Solo Szerver"}]})JSON");

    auto *selector = window.findChild<QPushButton *>(QStringLiteral("serverSelector"));
    QVERIFY(selector != nullptr);
    QVERIFY(selector->isHidden());
    QCOMPARE(window.findChild<QLabel *>(QStringLiteral("hubBanner"))->text(),
             QStringLiteral("Solo Szerver"));
    QCOMPARE(window.findChild<QPushButton *>(QStringLiteral("playButton"))->text(),
             QStringLiteral("JÁTÉK INDÍTÁSA"));
}

void TestLauncherWindow::versionGateHidesTheLaunchButton()
{
    LauncherWindow window;
    window.resize(1024, 576);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.applyLauncherConfigForTesting(
        R"JSON({"servers":[{"id":"future","display_name":"Jövő Szerver",
                 "min_launcher_version":"99.0.0",
                 "play_button":{"label":"INDÍTÁS"}}]})JSON");

    QVERIFY(window.isUpdateRequired());
    auto *gate = window.findChild<QWidget *>(QStringLiteral("updateGate"));
    QVERIFY(gate != nullptr);
    QVERIFY(!gate->isHidden());
    QVERIFY(window.findChild<QPushButton *>(QStringLiteral("playButton"))->isHidden());
    auto *title = window.findChild<QLabel *>(QStringLiteral("updateGateTitle"));
    QVERIFY(title != nullptr);
    QCOMPARE(title->text(), QStringLiteral("Frissítés szükséges"));

    auto *gateButton = window.findChild<QPushButton *>(QStringLiteral("updateGateButton"));
    QVERIFY(gateButton != nullptr);
    QSignalSpy spy(&window, &LauncherWindow::updateCheckRequested);
    gateButton->click();
    QCOMPARE(spy.count(), 1);

    // A version that satisfies the gate brings the launch button back.
    window.applyLauncherConfigForTesting(
        R"JSON({"servers":[{"id":"future","display_name":"Jövő Szerver"}]})JSON");
    QVERIFY(!window.isUpdateRequired());
    QVERIFY(!window.findChild<QPushButton *>(QStringLiteral("playButton"))->isHidden());
    QVERIFY(window.findChild<QWidget *>(QStringLiteral("updateGate"))->isHidden());
}

void TestLauncherWindow::validAccentIsAppliedAndRejectedFallsBack()
{
    LauncherWindow window;
    window.applyLauncherConfigForTesting(
        R"JSON({"servers":[{"id":"a","display_name":"A",
                 "theme":{"accent_fill":"#7A1F1F","on_accent":"#FFFFFF"}}]})JSON");
    QVERIFY(window.styleSheet().contains(QStringLiteral("#7a1f1f"), Qt::CaseInsensitive));

    // White on white fails the 4.5:1 guard, so the token accent comes back.
    window.applyLauncherConfigForTesting(
        R"JSON({"servers":[{"id":"b","display_name":"B",
                 "theme":{"accent_fill":"#FFFFFF","on_accent":"#FFFFFF"}}]})JSON");
    QVERIFY(!window.styleSheet().contains(QStringLiteral("#7a1f1f"), Qt::CaseInsensitive));
    const Theme::Palette base = Theme::palette(Theme::Mode::Dark);
    QVERIFY(window.styleSheet().contains(base.accentFill.name(), Qt::CaseInsensitive));
}

void TestLauncherWindow::settingsServerCardShowsConfigState()
{
    LauncherWindow window;
    auto *summary = window.findChild<QLabel *>(QStringLiteral("serverSettingsLabel"));
    auto *links = window.findChild<QLabel *>(QStringLiteral("serverLinksLabel"));
    auto *backgroundError = window.findChild<QLabel *>(QStringLiteral("backgroundErrorLabel"));
    QVERIFY(summary != nullptr && links != nullptr && backgroundError != nullptr);

    // No backend configured, so the neutral state is honest about that.
    QVERIFY(summary->text().contains(QStringLiteral("Nincs szerver konfiguráció")));

    window.applyLauncherConfigForTesting(twoServerPayload());
    QVERIFY(summary->text().contains(QStringLiteral("Alfa Szerver")));
    QCOMPARE(window.findChild<QLabel *>(QStringLiteral("serverConfigLabel"))->text(),
             QStringLiteral("Azonosító: alpha"));
    QVERIFY(links->text().contains(QStringLiteral("Bolt")));
    QVERIFY(backgroundError->isHidden());
}

QTEST_MAIN(TestLauncherWindow)
#include "test_launcher_window.moc"
