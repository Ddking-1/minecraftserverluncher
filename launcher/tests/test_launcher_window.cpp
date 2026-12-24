// SPDX-License-Identifier: GPL-3.0-only
// Offscreen tests for the redesigned shell: the auth entry screen, the hub
// composition, the settings overlay, the theme choice and the rule that the
// admin card does not exist without permission.
#include <QtTest>

#include <QBuffer>
#include <QCheckBox>
#include <QDir>
#include <QDropEvent>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalSpy>
#include <QSlider>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QUrl>

#include "core/SettingsStore.h"
#include "core/SkinSlotStore.h"
#include "gui/AuthView.h"
#include "gui/ConfirmDialog.h"
#include "gui/CrashReportDialog.h"
#include "gui/LauncherWindow.h"
#include "gui/SkinEditOverlay.h"
#include "gui/SkinView.h"

class TestLauncherWindow : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }
    void init()
    {
        QFile::remove(LauncherWindow::defaultSettingsPath());
        QDir(slotRoot()).removeRecursively();
    }
    void cleanup()
    {
        QFile::remove(LauncherWindow::defaultSettingsPath());
        QDir(slotRoot()).removeRecursively();
    }

    void startsOnTheWelcomeScreen();
    void authScreenReachesSettingsWithoutSession();
    void oldSidebarIsGone();
    void settingsOpenAsOverlayAndCloseWithEscape();
    void themeChoiceIsAppliedAndPersisted();
    void adminCardDoesNotExistWithoutPermission();
    void hubTierFollowsWidth();
    void playIsDisabledWithoutSession();
    void titleBarHasTheThreeWindowButtons();
    void resizeBorderConvertsPhysicalHitPointsToLogical();
    void skinViewRendersAWalkingCharacter();
    void skinViewDistinguishesClickFromDrag();
    void skinViewEasesBackAfterIdle();
    void skinViewReducedMotionParksTheCharacter();
    void reducedMotionSettingIsPersistedAndApplied();
    void confirmDialogGuardsDestructiveAction();
    void destructiveSettingsActionsExist();
    void skinViewTexturesFrontAndBackFace();
    void skinViewOuterLayerKeepsItsTexture();
    void skinViewAcceptsSinglePngDrop();
    void skinViewDetectsSlimModel();
    void skinViewSlimArmsSkipTransparentStrip();
    void skinEditorOpensFromTheHubAndClosesWithEscape();
    void skinEditorListsCachedSlots();
    void skinEditorFitsTheCardAroundThePreview();
    void skinEditorAcceptsPngDropLikeTheHub();
    void offlineModeIsPersistedAndGatesTheLaunch();
    void playButtonPhasesKeepTheSameSize();
    void hubWorksWithoutServerConfig();
    void configTwoServersDriveTheHub();
    void configSingleServerHidesSelector();
    void versionGateHidesTheLaunchButton();
    void validAccentIsAppliedAndRejectedFallsBack();
    void settingsServerCardShowsConfigState();
    void crashReportListsWhatIsSent();
    void playClickRequestsUpdateCheckBeforeLaunch();
    void playBlocksLaunchUntilUpdateCheckAnswers();
    void gameRunningStateWaitsForMinecraftWindow();
    void deferredUpdatePromptWaitsForGameStop();
    void railShowsServerStatusAndPlayerCount();

private:
    static QString slotRoot()
    {
        return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
               + QStringLiteral("/skins");
    }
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

// A real PNG for the slot shelf and the overlay: the store validates the header
// and the overlay decodes the file, so a synthetic header is not enough here.
static QByteArray realPng(int width = 64, int height = 64)
{
    QImage image(width, height, QImage::Format_ARGB32);
    image.fill(QColor(90, 140, 200));
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return bytes;
}

// A grey skin with only the head's front and back faces coloured, so the grab
// can prove which face the camera sees.
static QImage faceTestSkin()
{
    QImage skin(64, 64, QImage::Format_ARGB32);
    skin.fill(QColor(128, 128, 128));
    QPainter painter(&skin);
    painter.fillRect(QRect(8, 8, 8, 8), QColor(220, 30, 30));   // head front
    painter.fillRect(QRect(24, 8, 8, 8), QColor(30, 30, 220));  // head back
    // A real 64x64 skin has an outer layer (hat/jacket/sleeves/pants) over the
    // base regions, and its unused pixels are transparent. This fixture starts
    // as a flat grey sheet, so the outer regions are cleared explicitly;
    // otherwise the opaque "hat" would cover the head faces under test.
    painter.setCompositionMode(QPainter::CompositionMode_Clear);
    painter.fillRect(QRect(32, 0, 32, 16), Qt::transparent);   // hat
    painter.fillRect(QRect(16, 32, 40, 16), Qt::transparent);  // jacket + sleeves
    painter.fillRect(QRect(0, 32, 16, 16), Qt::transparent);   // right pant
    painter.fillRect(QRect(0, 48, 32, 16), Qt::transparent);   // left pant
    painter.end();
    return skin;
}

static int countRedPixels(const QImage &image)
{
    int count = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QColor c = image.pixelColor(x, y);
            if (c.alpha() > 200 && c.red() > 130 && c.green() < 80 && c.blue() < 80)
                ++count;
        }
    }
    return count;
}

static int countBluePixels(const QImage &image)
{
    int count = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QColor c = image.pixelColor(x, y);
            if (c.alpha() > 200 && c.blue() > 130 && c.red() < 80 && c.green() < 80)
                ++count;
        }
    }
    return count;
}

static int countGreenPixels(const QImage &image)
{
    int count = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QColor c = image.pixelColor(x, y);
            if (c.alpha() > 200 && c.green() > 120 && c.red() < 90 && c.blue() < 90)
                ++count;
        }
    }
    return count;
}

// QApplication::notify() only routes drag & drop events that come from the
// window system, so the test calls the drop handler directly.
class DropProbe : public SkinView
{
public:
    using SkinView::dropEvent;
};

class EditorDropProbe : public SkinEditOverlay
{
public:
    using SkinEditOverlay::dropEvent;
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

void TestLauncherWindow::authScreenReachesSettingsWithoutSession()
{
    LauncherWindow window;
    window.resize(1000, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *auth = window.findChild<AuthView *>();
    QVERIFY(auth != nullptr);
    QVERIFY(auth->isVisibleTo(&window));

    // A first-run or offline player needs the backend URL / offline switch,
    // both of which live in the settings overlay.
    auto *settings = auth->findChild<QPushButton *>(QStringLiteral("settingsButton"));
    QVERIFY(settings != nullptr);
    settings->click();
    QVERIFY(window.isSettingsOpen());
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
    auto *brandMark = window.findChild<QLabel *>(QStringLiteral("titleBarBrand"));
    QVERIFY(brandMark != nullptr);
    QVERIFY(!brandMark->pixmap().isNull());
    auto *titleLabel = window.findChild<QLabel *>(QStringLiteral("titleBarLabel"));
    QVERIFY(titleLabel != nullptr);
    // The window opens on the auth screen ("Üdvözöllek"); the hub title is
    // covered by the hub tests.
    QCOMPARE(titleLabel->text(), QStringLiteral("Üdvözöllek"));
    QCOMPARE(window.windowTitle(), QStringLiteral("BareLauncher"));
    QVERIFY(QFile::exists(QStringLiteral(":/branding/nether-portal-icon-256.png")));
    QVERIFY(QFile::exists(QStringLiteral(":/branding/nether-portal-icon-16.png")));
    QVERIFY(!QFile::exists(QStringLiteral(":/branding/symbol-small.png")));
    QVERIFY(window.findChild<QPushButton *>(QStringLiteral("windowMinimizeButton")) != nullptr);
    QVERIFY(window.findChild<QPushButton *>(QStringLiteral("windowMaximizeButton")) != nullptr);
    QVERIFY(window.findChild<QPushButton *>(QStringLiteral("windowCloseButton")) != nullptr);

    auto *maximize = window.findChild<QPushButton *>(QStringLiteral("windowMaximizeButton"));
    maximize->click();
    QVERIFY(window.isMaximized());
    maximize->click();
    QVERIFY(!window.isMaximized());
}

void TestLauncherWindow::resizeBorderConvertsPhysicalHitPointsToLogical()
{
    // WM_NCHITTEST arrives in physical pixels while Qt widgets are laid out in
    // logical pixels. At 100% both are the same.
    QCOMPARE(LauncherWindow::physicalClientToLogical(QPoint(0, 0), 1.0), QPoint(0, 0));
    QCOMPARE(LauncherWindow::physicalClientToLogical(QPoint(1024, 576), 1.0), QPoint(1024, 576));

    // 125% display: a 1024x576 logical window is 1280x720 physical, so the 6 lp
    // resize strip starts at physical 1272 (logical 1018) on the right and
    // physical 713 (logical 570) at the bottom. Comparing the physical point
    // straight against the logical size moved that edge to physical 1018 / 570,
    // turning the right ~24% and bottom ~20% of the window into a resize border
    // that swallowed clicks aimed at buttons there.
    QCOMPARE(LauncherWindow::physicalClientToLogical(QPoint(1272, 500), 1.25), QPoint(1018, 400));
    QCOMPARE(LauncherWindow::physicalClientToLogical(QPoint(700, 713), 1.25), QPoint(560, 570));
    const QPoint rightOfPlayButton =
        LauncherWindow::physicalClientToLogical(QPoint(1018, 570), 1.25);
    QVERIFY(rightOfPlayButton.x() < 1024 - 6);
    QVERIFY(rightOfPlayButton.y() < 576 - 6);

    // 150% display: 1536x864 physical for the same logical window.
    QCOMPARE(LauncherWindow::physicalClientToLogical(QPoint(1527, 400), 1.5), QPoint(1018, 267));
    QVERIFY(LauncherWindow::physicalClientToLogical(QPoint(1176, 400), 1.5).x() < 1024 - 6);

    // A junk ratio must not divide by zero.
    QCOMPARE(LauncherWindow::physicalClientToLogical(QPoint(12, 34), 0.0), QPoint(12, 34));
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

void TestLauncherWindow::skinViewDistinguishesClickFromDrag()
{
    SkinView skin;
    skin.setFixedSize(140, 200);
    skin.show();
    QVERIFY(QTest::qWaitForWindowExposed(&skin));

    QSignalSpy clicked(&skin, &SkinView::clicked);
    QTest::mousePress(&skin, Qt::LeftButton, Qt::NoModifier, QPoint(70, 100));
    QTest::mouseRelease(&skin, Qt::LeftButton, Qt::NoModifier, QPoint(70, 100));
    QCOMPARE(clicked.count(), 1);

    // A real drag turns the character and must not open the editor.
    const float before = skin.yawDegrees();
    QTest::mousePress(&skin, Qt::LeftButton, Qt::NoModifier, QPoint(70, 100));
    QTest::mouseMove(&skin, QPoint(90, 100));
    QTest::mouseRelease(&skin, Qt::LeftButton, Qt::NoModifier, QPoint(90, 100));
    QCOMPARE(clicked.count(), 1);
    QVERIFY(skin.yawDegrees() > before);
}

void TestLauncherWindow::skinViewEasesBackAfterIdle()
{
    SkinView skin;
    skin.setWalking(false);
    skin.setYawDegrees(40.0f);

    // 2.9 s: the countdown has not expired, the angle is untouched.
    skin.advanceAnimation(2.9);
    QCOMPARE(skin.yawDegrees(), 40.0f);

    // 0.2 s later the 1.2 s ease has started but is nowhere near done.
    skin.advanceAnimation(0.2);
    QVERIFY(skin.yawDegrees() < 40.0f);
    QVERIFY(skin.yawDegrees() > 35.0f);

    // 1.3 s is enough to finish the ease and park the character at its
    // three-quarter rest pose.
    skin.advanceAnimation(1.3);
    QCOMPARE(skin.yawDegrees(), SkinView::restYawDegrees());
    QVERIFY(SkinView::restYawDegrees() < 0.0f);
}

void TestLauncherWindow::skinViewReducedMotionParksTheCharacter()
{
    SkinView skin;
    skin.setFixedSize(140, 200);
    skin.show();
    QVERIFY(QTest::qWaitForWindowExposed(&skin));

    skin.setReducedMotion(true);
    QVERIFY(skin.reducedMotion());
    QVERIFY(!skin.isWalking());

    const float phase = skin.walkPhase();
    skin.advanceAnimation(1.0);
    QCOMPARE(skin.walkPhase(), phase);

    // Direct manipulation still works: only self-running motion is off.
    skin.setYawDegrees(0.0f);
    QTest::mousePress(&skin, Qt::LeftButton, Qt::NoModifier, QPoint(70, 100));
    QTest::mouseMove(&skin, QPoint(92, 100));
    QTest::mouseRelease(&skin, Qt::LeftButton, Qt::NoModifier, QPoint(92, 100));
    QVERIFY(skin.yawDegrees() > 0.0f);

    // The release must not start inertia; the character stays where it was.
    const float parked = skin.yawDegrees();
    skin.advanceAnimation(0.5);
    QCOMPARE(skin.yawDegrees(), parked);

    skin.setReducedMotion(false);
    QVERIFY(!skin.reducedMotion());
    // The caller's walking wish survives the switch, so it resumes.
    QVERIFY(skin.isWalking());
}

void TestLauncherWindow::reducedMotionSettingIsPersistedAndApplied()
{
    {
        LauncherWindow window;
        QVERIFY(!window.isReducedMotion());
        auto *check = window.findChild<QCheckBox *>(QStringLiteral("reducedMotionCheck"));
        QVERIFY(check != nullptr);
        QVERIFY(!check->isChecked());

        window.setReducedMotion(true);
        QVERIFY(window.isReducedMotion());
        QVERIFY(check->isChecked());

        SettingsStore::Settings stored;
        QVERIFY(SettingsStore::load(window.settingsPath(), stored));
        QVERIFY(stored.reducedMotion);
        QVERIFY(stored.reducedMotionSet);

        auto *stage = window.findChild<SkinView *>(QStringLiteral("skinStage"));
        QVERIFY(stage != nullptr);
        QVERIFY(stage->reducedMotion());
    }

    {
        // The saved choice wins on the next start.
        LauncherWindow window;
        QVERIFY(window.isReducedMotion());
        auto *check = window.findChild<QCheckBox *>(QStringLiteral("reducedMotionCheck"));
        QVERIFY(check != nullptr);
        QVERIFY(check->isChecked());
    }
}

void TestLauncherWindow::confirmDialogGuardsDestructiveAction()
{
    QWidget host;
    host.resize(800, 600);
    host.show();
    QVERIFY(QTest::qWaitForWindowExposed(&host));

    ConfirmDialog dialog(&host);
    dialog.setTitle(QStringLiteral("Profil törlése"));
    dialog.setBody(QStringLiteral("Teszt törzs"));
    dialog.setRequiredText(QStringLiteral("teszt"));
    dialog.setArmDelayMs(3000);
    QSignalSpy confirmed(&dialog, &ConfirmDialog::confirmed);
    dialog.open();

    QVERIFY(dialog.confirmButton() != nullptr);
    QVERIFY(!dialog.confirmButton()->isEnabled());
    QVERIFY(dialog.input() != nullptr);
    QCOMPARE(dialog.input()->placeholderText(), QStringLiteral("teszt"));

    // A near match is not enough.
    dialog.input()->setText(QStringLiteral("Teszt"));
    QVERIFY(!dialog.confirmButton()->isEnabled());
    // Exact match, but the 3 s arm delay still holds the button.
    dialog.input()->setText(QStringLiteral("teszt"));
    QVERIFY(!dialog.confirmButton()->isEnabled());
    dialog.confirmButton()->click();
    dialog.accept();
    QCOMPARE(confirmed.count(), 0);
    QVERIFY(dialog.isVisible());

    // Clicking outside the card is the safe cancel direction.
    QSignalSpy cancelled(&dialog, &ConfirmDialog::cancelled);
    QTest::mouseClick(&dialog, Qt::LeftButton, Qt::NoModifier, QPoint(2, 2));
    QCOMPARE(cancelled.count(), 1);
    QVERIFY(!dialog.isVisible());

    // A short delay really ends, and the typed text then unlocks the action.
    ConfirmDialog quick(&host);
    quick.setRequiredText(QStringLiteral("TÖRLÉS"));
    quick.setArmDelayMs(150);
    QSignalSpy quickConfirmed(&quick, &ConfirmDialog::confirmed);
    quick.open();
    quick.input()->setText(QStringLiteral("TÖRLÉS"));
    QVERIFY(!quick.confirmButton()->isEnabled());
    auto *hint = quick.findChild<QLabel *>(QStringLiteral("confirmHint"));
    QVERIFY(hint != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(quick.confirmButton()->isEnabled(), 2000);
    QCOMPARE(hint->text(), QStringLiteral("A megerősítés engedélyezett."));
    quick.confirmButton()->click();
    QCOMPARE(quickConfirmed.count(), 1);
    QVERIFY(!quick.isVisible());

    // Escape cancels a dialog that has no typed guard either.
    ConfirmDialog escape(&host);
    QSignalSpy escapeCancelled(&escape, &ConfirmDialog::cancelled);
    escape.open();
    QTest::keyClick(&escape, Qt::Key_Escape);
    QCOMPARE(escapeCancelled.count(), 1);
    QVERIFY(!escape.isVisible());
}

void TestLauncherWindow::destructiveSettingsActionsExist()
{
    LauncherWindow window;

    auto *profile = window.findChild<QPushButton *>(QStringLiteral("deleteProfileButton"));
    auto *launcher = window.findChild<QPushButton *>(QStringLiteral("deleteLauncherButton"));
    QVERIFY(profile != nullptr);
    QVERIFY(launcher != nullptr);
    QCOMPARE(profile->property("destructive").toBool(), true);
    QCOMPARE(launcher->property("destructive").toBool(), true);
    // No session yet: deleting a profile is impossible, deleting local launcher
    // data is always available.
    QVERIFY(!profile->isEnabled());
    QVERIFY(launcher->isEnabled());
}

void TestLauncherWindow::skinViewTexturesFrontAndBackFace()
{
    SkinView skin;
    skin.setFixedSize(140, 200);
    skin.setWalking(false);
    skin.setSkinImage(faceTestSkin());
    QVERIFY(skin.hasSkinImage());
    skin.show();
    QVERIFY(QTest::qWaitForWindowExposed(&skin));

    skin.setYawDegrees(0.0f);
    const QImage front = skin.grab().toImage();
    const int frontRed = countRedPixels(front);
    QVERIFY2(frontRed > 100, "the head's front face must show its red texture");
    QVERIFY(countRedPixels(front) > countBluePixels(front) * 4);

    skin.setYawDegrees(180.0f);
    const QImage back = skin.grab().toImage();
    QVERIFY2(countBluePixels(back) > 100, "turning around must show the blue back face");
    QVERIFY(countBluePixels(back) > countRedPixels(back) * 4);
}

void TestLauncherWindow::skinViewOuterLayerKeepsItsTexture()
{
    auto makeSkin = [](bool withHat) {
        QImage skin(64, 64, QImage::Format_ARGB32);
        skin.fill(Qt::transparent);
        QPainter painter(&skin);
        painter.fillRect(QRect(8, 8, 8, 8), QColor(220, 30, 30));  // head front
        if (withHat)
            painter.fillRect(QRect(40, 8, 8, 8), QColor(30, 200, 40));  // hat front
        painter.end();
        return skin;
    };

    SkinView skin;
    skin.setFixedSize(140, 200);
    skin.setWalking(false);
    skin.show();
    QVERIFY(QTest::qWaitForWindowExposed(&skin));
    skin.setYawDegrees(0.0f);

    // The 64x64 outer layer is inflated over the base head and must win.
    skin.setSkinImage(makeSkin(true));
    const QImage withHat = skin.grab().toImage();
    QVERIFY2(countGreenPixels(withHat) > 80, "the hat layer must cover the head front");
    QVERIFY(countGreenPixels(withHat) > countRedPixels(withHat));

    // A transparent outer layer must stay transparent: the base face shows.
    skin.setSkinImage(makeSkin(false));
    const QImage withoutHat = skin.grab().toImage();
    QVERIFY2(countGreenPixels(withoutHat) < 10, "transparent hat pixels must not be tinted");
    QVERIFY(countRedPixels(withoutHat) > 100);
    QVERIFY(countRedPixels(withoutHat) > countRedPixels(withHat));
}

void TestLauncherWindow::skinViewAcceptsSinglePngDrop()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    DropProbe skin;
    skin.setFixedSize(140, 200);
    skin.show();
    QVERIFY(QTest::qWaitForWindowExposed(&skin));

    QSignalSpy dropped(&skin, &SkinView::skinDropped);
    QVERIFY(dropped.isValid());

    const QString pngPath = dir.filePath(QStringLiteral("skin.png"));
    QImage image(64, 64, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    QVERIFY(image.save(pngPath, "PNG"));

    QMimeData pngMime;
    pngMime.setUrls({QUrl::fromLocalFile(pngPath)});
    QDropEvent pngDrop(QPointF(70, 100), Qt::CopyAction, &pngMime, Qt::LeftButton,
                       Qt::NoModifier);
    skin.dropEvent(&pngDrop);
    QCOMPARE(dropped.count(), 1);
    QCOMPARE(dropped.first().at(0).toString(), QFileInfo(pngPath).absoluteFilePath());
    QVERIFY(pngDrop.isAccepted());

    // Anything that is not a single local .png is refused.
    const QString txtPath = dir.filePath(QStringLiteral("skin.txt"));
    QFile txt(txtPath);
    QVERIFY(txt.open(QIODevice::WriteOnly));
    txt.write("not a skin");
    txt.close();

    QMimeData txtMime;
    txtMime.setUrls({QUrl::fromLocalFile(txtPath)});
    QDropEvent txtDrop(QPointF(70, 100), Qt::CopyAction, &txtMime, Qt::LeftButton,
                       Qt::NoModifier);
    skin.dropEvent(&txtDrop);
    QCOMPARE(dropped.count(), 1);
    QVERIFY(!txtDrop.isAccepted());
}

void TestLauncherWindow::skinViewDetectsSlimModel()
{
    QVERIFY(!SkinView::detectSlimSkin(QImage()));

    QImage classic(64, 64, QImage::Format_ARGB32);
    classic.fill(QColor(120, 80, 60));
    QVERIFY(!SkinView::detectSlimSkin(classic));

    // One transparent column is not enough: a slim strip is 2 px wide.
    QImage partial = classic;
    for (int y = 20; y < 32; ++y)
        partial.setPixelColor(54, y, Qt::transparent);
    QVERIFY(!SkinView::detectSlimSkin(partial));

    QImage right = classic;
    for (int y = 20; y < 32; ++y) {
        for (int x = 54; x < 56; ++x)
            right.setPixelColor(x, y, Qt::transparent);
    }
    QVERIFY(SkinView::detectSlimSkin(right));

    QImage left = classic;
    for (int y = 52; y < 64; ++y) {
        for (int x = 46; x < 48; ++x)
            left.setPixelColor(x, y, Qt::transparent);
    }
    QVERIFY(SkinView::detectSlimSkin(left));

    // Legacy 64x32 textures never have slim arms.
    QImage legacy(64, 32, QImage::Format_ARGB32);
    legacy.fill(QColor(120, 80, 60));
    for (int y = 20; y < 32; ++y) {
        for (int x = 54; x < 56; ++x)
            legacy.setPixelColor(x, y, Qt::transparent);
    }
    QVERIFY(!SkinView::detectSlimSkin(legacy));

    // setSkinImage drives the preview's model flag.
    SkinView skin;
    skin.setSkinImage(right);
    QVERIFY(skin.isSlimModel());
    skin.setSkinImage(classic);
    QVERIFY(!skin.isSlimModel());
    skin.setSkinImage(legacy);
    QVERIFY(!skin.isSlimModel());
}

void TestLauncherWindow::skinViewSlimArmsSkipTransparentStrip()
{
    // Slim marker: transparent right-arm strip. The left-arm strip is painted
    // bright green: a classic 4 px arm samples that last unwrap column in the
    // back view, a 3 px slim arm must stop before it.
    QImage slim(64, 64, QImage::Format_ARGB32);
    slim.fill(Qt::transparent);
    {
        QPainter painter(&slim);
        const QColor red(220, 30, 30);
        painter.fillRect(QRect(0, 16, 16, 16), red);   // right leg
        painter.fillRect(QRect(16, 48, 16, 16), red);  // left leg
        painter.fillRect(QRect(16, 16, 24, 16), red);  // body
        painter.fillRect(QRect(40, 16, 16, 16), red);  // right arm
        painter.fillRect(QRect(32, 48, 16, 16), red);  // left arm
        painter.fillRect(QRect(0, 0, 32, 16), red);    // head
        painter.fillRect(QRect(46, 52, 2, 12), QColor(30, 220, 40)); // left arm strip
    }
    for (int y = 20; y < 32; ++y) {
        for (int x = 54; x < 56; ++x)
            slim.setPixelColor(x, y, Qt::transparent);
    }
    QVERIFY(SkinView::detectSlimSkin(slim));

    QImage classic = slim;
    for (int y = 20; y < 32; ++y) {
        for (int x = 54; x < 56; ++x)
            classic.setPixelColor(x, y, QColor(220, 30, 30));
    }
    QVERIFY(!SkinView::detectSlimSkin(classic));

    struct Shot
    {
        QImage image;
        int opaque = 0;
        int green = 0;
    };
    auto render = [](const QImage &texture, float yaw) {
        SkinView skin;
        skin.setFixedSize(160, 220);
        skin.setWalking(false);
        skin.setSkinImage(texture);
        skin.show();
        Shot shot;
        if (!QTest::qWaitForWindowExposed(&skin))
            return shot;
        skin.setYawDegrees(yaw);
        shot.image = skin.grab().toImage();
        for (int y = 0; y < shot.image.height(); ++y) {
            for (int x = 0; x < shot.image.width(); ++x) {
                const QColor c = shot.image.pixelColor(x, y);
                if (c.alpha() <= 200)
                    continue;
                ++shot.opaque;
                if (c.green() > 110 && c.green() > c.red() + 60 && c.green() > c.blue() + 60)
                    ++shot.green;
            }
        }
        return shot;
    };

    const Shot slimFront = render(slim, 0.0f);
    const Shot classicFront = render(classic, 0.0f);
    QVERIFY(!slimFront.image.isNull());
    QVERIFY(!classicFront.image.isNull());
    QVERIFY2(slimFront.opaque < classicFront.opaque,
             "the slim preview must use narrower arms than classic");

    const Shot slimBack = render(slim, 180.0f);
    const Shot classicBack = render(classic, 180.0f);
    QVERIFY(classicBack.green > 20);
    QVERIFY2(slimBack.green < 5, "slim arms must stop before the transparent strip");
}

void TestLauncherWindow::skinEditorOpensFromTheHubAndClosesWithEscape()
{
    LauncherWindow window;
    window.resize(1024, 576);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    QVERIFY(!window.isSkinEditorOpen());
    auto *skin = window.findChild<SkinView *>(QStringLiteral("skinStage"));
    QVERIFY(skin != nullptr);
    QVERIFY(QMetaObject::invokeMethod(skin, "clicked"));
    QVERIFY(window.isSkinEditorOpen());
    QVERIFY(window.findChild<QWidget *>(QStringLiteral("skinEditOverlay"))->isVisible());

    // Esc closes the skin editor; the hub stays.
    QTest::keyClick(&window, Qt::Key_Escape);
    QVERIFY(!window.isSkinEditorOpen());

    // The settings account card is the second entry point, and Esc unwinds one
    // layer per press: skin editor first, then settings.
    window.showSettings(true);
    QVERIFY(window.findChild<QPushButton *>(QStringLiteral("openSkinEditorButton")) != nullptr);
    window.openSkinEditorForTesting();
    QVERIFY(window.isSkinEditorOpen());
    QTest::keyClick(&window, Qt::Key_Escape);
    QVERIFY(!window.isSkinEditorOpen());
    QVERIFY(window.isSettingsOpen());
    QTest::keyClick(&window, Qt::Key_Escape);
    QVERIFY(!window.isSettingsOpen());
}

void TestLauncherWindow::skinEditorListsCachedSlots()
{
    LauncherWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    QCOMPARE(window.skinSlotDirectory(), slotRoot());
    SkinSlotStore::Slot slot;
    QString error;
    QVERIFY2(SkinSlotStore::add(window.skinSlotDirectory(), realPng(), &slot, &error),
             qPrintable(error));

    window.openSkinEditorForTesting();
    auto *editor = window.findChild<SkinEditOverlay *>(QStringLiteral("skinEditOverlay"));
    QVERIFY(editor != nullptr);
    QCOMPARE(editor->slotCount(), 1);

    // Uploading is refused locally while signed out, with the honest approval
    // line still visible.
    QVERIFY(!editor->isUploadEnabled());
    window.showSkinEditor(false);
    QVERIFY(!window.isSkinEditorOpen());
}

void TestLauncherWindow::skinEditorFitsTheCardAroundThePreview()
{
    LauncherWindow window;
    window.resize(1600, 950);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.openSkinEditorForTesting();

    auto *card = window.findChild<QWidget *>(QStringLiteral("skinEditCard"));
    auto *preview = window.findChild<SkinView *>(QStringLiteral("skinEditPreview"));
    auto *scroll = window.findChild<QScrollArea *>(QStringLiteral("skinEditScroll"));
    QVERIFY(card != nullptr);
    QVERIFY(preview != nullptr);
    QVERIFY(scroll != nullptr);

    // The 3x preview must fit inside the card together with the controls. The
    // regression this guards: a centred card collapses to QScrollArea's cached
    // size hint, so the preview hangs out of it behind a scrollbar.
    QVERIFY2(preview->height() >= 400, qPrintable(QString::number(preview->height())));
    QVERIFY2(preview->width() >= 300, qPrintable(QString::number(preview->width())));
    QVERIFY(preview->height() < card->height());
    QCOMPARE(scroll->verticalScrollBar()->maximum(), 0);

    // A shorter window shrinks the preview instead of overflowing the card.
    window.resize(960, 540);
    QCoreApplication::processEvents();
    QVERIFY(preview->height() < 400);
    QVERIFY(preview->height() + 120 <= card->height());
}

void TestLauncherWindow::skinEditorAcceptsPngDropLikeTheHub()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("dropped.png"));
    const QByteArray png = realPng();
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(png), qint64(png.size()));
    file.close();

    EditorDropProbe editor;
    editor.setFixedSize(1024, 576);
    editor.show();
    QVERIFY(QTest::qWaitForWindowExposed(&editor));

    QMimeData mime;
    mime.setUrls({QUrl::fromLocalFile(path)});
    QDropEvent drop(QPointF(300, 240), Qt::CopyAction, &mime, Qt::LeftButton,
                    Qt::NoModifier);
    editor.dropEvent(&drop);
    QVERIFY(drop.isAccepted());
    auto *status = editor.findChild<QLabel *>(QStringLiteral("skinEditStatus"));
    QVERIFY(status != nullptr);
    QVERIFY2(status->text().contains(QStringLiteral("Előnézet")),
             qPrintable(status->text()));

    // Anything that is not a single local .png is refused instead of loading
    // an arbitrary file into the preview.
    QMimeData badMime;
    badMime.setText(QStringLiteral("not a file"));
    QDropEvent badDrop(QPointF(300, 240), Qt::CopyAction, &badMime, Qt::LeftButton,
                       Qt::NoModifier);
    editor.dropEvent(&badDrop);
    QVERIFY(!badDrop.isAccepted());

    // The hub forwards its own drop to the editor and opens it with the file
    // already in the preview; the upload still waits for an explicit click.
    LauncherWindow window;
    window.resize(1280, 720);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *hubSkin = window.findChild<SkinView *>(QStringLiteral("skinStage"));
    QVERIFY(hubSkin != nullptr);
    QVERIFY(QMetaObject::invokeMethod(hubSkin, "skinDropped", Q_ARG(QString, path)));
    QVERIFY(window.isSkinEditorOpen());
    auto *hubStatus = window.findChild<QLabel *>(QStringLiteral("skinEditStatus"));
    QVERIFY(hubStatus != nullptr);
    QVERIFY2(hubStatus->text().contains(QStringLiteral("Előnézet")),
             qPrintable(hubStatus->text()));
    window.showSkinEditor(false);
}

void TestLauncherWindow::offlineModeIsPersistedAndGatesTheLaunch()
{
    LauncherWindow window;
    window.resize(1024, 576);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(!window.isOfflineMode());

    // The Launcher card switch drives the same state and is persisted.
    auto *check = window.findChild<QCheckBox *>(QStringLiteral("offlineModeCheck"));
    QVERIFY(check != nullptr);
    check->click();
    QVERIFY(window.isOfflineMode());
    QVERIFY(check->isChecked());

    SettingsStore::Settings stored;
    QVERIFY(SettingsStore::load(window.settingsPath(), stored));
    QVERIFY(stored.offlineMode);

    auto *play = window.findChild<QPushButton *>(QStringLiteral("playButton"));
    QVERIFY(!play->isEnabled());
    auto *status = window.findChild<QLabel *>(QStringLiteral("launchStatusLabel"));
    QVERIFY(status->text().contains(QStringLiteral("Offline")));

    // A new window starts offline and the switch shows it.
    LauncherWindow reloaded;
    QVERIFY(reloaded.isOfflineMode());
    QCOMPARE(reloaded.findChild<QCheckBox *>(QStringLiteral("offlineModeCheck"))->isChecked(),
             true);

    // The test hook round-trips the flag without touching a real session.
    reloaded.setOfflineModeForTesting(false);
    QVERIFY(!reloaded.isOfflineMode());
}

void TestLauncherWindow::playButtonPhasesKeepTheSameSize()
{
    LauncherWindow window;
    window.resize(1200, 800);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *play = window.findChild<QPushButton *>(QStringLiteral("playButton"));
    auto *bar = window.findChild<QProgressBar *>(QStringLiteral("playProgress"));
    auto *status = window.findChild<QLabel *>(QStringLiteral("launchStatusLabel"));
    auto *hint = window.findChild<QLabel *>(QStringLiteral("launchHintLabel"));
    QVERIFY(play != nullptr && bar != nullptr && status != nullptr && hint != nullptr);
    QCOMPARE(play->text(), QStringLiteral("JÁTÉK INDÍTÁSA"));
    QVERIFY(hint->isHidden());
    const QSize idleSize = play->size();

    // Checking: the button stays, the bar appears below it, the size is stable.
    window.setLaunchStateForTesting(true);
    QCoreApplication::processEvents();
    QCOMPARE(play->text(), QStringLiteral("Ellenőrzés…"));
    QVERIFY(!play->isHidden());
    QCOMPARE(play->size(), idleSize);
    QVERIFY(!bar->isHidden());

    // Success: running style, the bar disappears, the column does not jump.
    window.setLaunchStateForTesting(false, true);
    QCoreApplication::processEvents();
    QCOMPARE(play->text(), QStringLiteral("JÁTÉK FUT"));
    QCOMPARE(status->text(), QStringLiteral("A játék fut. Bezárhatod a launchert."));
    QCOMPARE(play->property("launchState").toString(), QStringLiteral("running"));
    QVERIFY(bar->isHidden());
    QCOMPARE(play->size(), idleSize);

    // Failure: retry label, the error text stays in the status line.
    window.setLaunchStateForTesting(false, false, QStringLiteral("boom"));
    QCoreApplication::processEvents();
    QCOMPARE(play->text(), QStringLiteral("ÚJRAPRÓBÁLÁS"));
    QVERIFY(status->text().contains(QStringLiteral("boom")));
    QVERIFY(!play->isEnabled()); // no session in an offscreen test

    window.setLaunchStateForTesting(false);
    QCOMPARE(play->text(), QStringLiteral("JÁTÉK INDÍTÁSA"));
    QCOMPARE(play->property("launchState").toString(), QStringLiteral("idle"));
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

    // The hub top-left slot is the server's SzetfagyunkSMP header lockup (not
    // the launcher brand); the text label keeps the server name as the
    // accessible/fallback title.
    auto *brandLogo = window.findChild<QLabel *>(QStringLiteral("hubBrandLogo"));
    QVERIFY(brandLogo != nullptr);
    QVERIFY(!brandLogo->isHidden());
    QVERIFY(!brandLogo->pixmap().isNull());
    QVERIFY(window.findChild<QLabel *>(QStringLiteral("hubBrandWordmark")) == nullptr);
    auto *banner = window.findChild<QLabel *>(QStringLiteral("hubBanner"));
    QVERIFY(banner != nullptr);
    QCOMPARE(banner->text(), QStringLiteral("Alfa Szerver"));
    QVERIFY(banner->isHidden());
    // The old "name · id" detail line is gone; only the no-instance hint uses it.
    auto *detail = window.findChild<QLabel *>(QStringLiteral("serverDetailLabel"));
    QVERIFY(detail != nullptr);
    QVERIFY(detail->isHidden());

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

    // The default backend is set, but its configuration has not arrived yet, so
    // the neutral state says it is still loading.
    QVERIFY(summary->text().contains(QStringLiteral("A szerver konfiguráció betöltése folyamatban")));

    window.applyLauncherConfigForTesting(twoServerPayload());
    QVERIFY(summary->text().contains(QStringLiteral("Alfa Szerver")));
    QCOMPARE(window.findChild<QLabel *>(QStringLiteral("serverConfigLabel"))->text(),
             QStringLiteral("Azonosító: alpha"));
    QVERIFY(links->text().contains(QStringLiteral("Bolt")));
    QVERIFY(backgroundError->isHidden());
}

void TestLauncherWindow::crashReportListsWhatIsSent()
{
    CrashReportDialog dialog{QString()};
    dialog.setMachineInfo(QStringLiteral("DESKTOP-TEST"), QStringLiteral("Windows 11 Pro"));
    dialog.setLogText(QStringLiteral("line one\nline two"));

    // The disclosure names the exact values that travel with the request, not
    // an abstract "system information" (design 7.3.4).
    auto *disclosure = dialog.findChild<QLabel *>(QStringLiteral("crashReportDisclosure"));
    QVERIFY(disclosure != nullptr);
    QVERIFY2(disclosure->text().contains(QStringLiteral("DESKTOP-TEST")),
             qPrintable(disclosure->text()));
    QVERIFY(disclosure->text().contains(QStringLiteral("Windows 11 Pro")));
    QVERIFY(disclosure->text().contains(QStringLiteral("naplót")));

    auto *include = dialog.findChild<QCheckBox *>(QStringLiteral("crashLogIncludeCheck"));
    QVERIFY(include != nullptr);
    QVERIFY(include->isChecked());
    QCOMPARE(dialog.logText(), QStringLiteral("line one\nline two"));

    // Opting out must remove the log from the payload, not just hide it.
    include->setChecked(false);
    QVERIFY(dialog.logText().isEmpty());
    QVERIFY(disclosure->text().contains(QStringLiteral("Napló nélkül")));
    // The host name and OS are still part of the report even without the log.
    QVERIFY(disclosure->text().contains(QStringLiteral("DESKTOP-TEST")));
    QVERIFY(disclosure->text().contains(QStringLiteral("Windows 11 Pro")));
    QVERIFY(!disclosure->text().contains(QStringLiteral("indítási naplójával")));
}

void TestLauncherWindow::playClickRequestsUpdateCheckBeforeLaunch()
{
    LauncherWindow window;
    QSignalSpy requested(&window, &LauncherWindow::updateCheckRequested);

    // No signing key (no real update source): clicking play asks nothing.
    window.setUpdateCheckAvailable(false);
    window.onPlayClicked();
    QCOMPARE(requested.count(), 0);

    // With a source configured every play click re-checks before launching,
    // even when the launch itself cannot start (here: no session).
    window.setUpdateCheckAvailable(true);
    window.onPlayClicked();
    QCOMPARE(requested.count(), 1);
}

void TestLauncherWindow::playBlocksLaunchUntilUpdateCheckAnswers()
{
    LauncherWindow window;
    window.setUpdateCheckAvailable(true);
    QSignalSpy requested(&window, &LauncherWindow::updateCheckRequested);
    auto *play = window.findChild<QPushButton *>(QStringLiteral("playButton"));
    auto *status = window.findChild<QLabel *>(QStringLiteral("launchStatusLabel"));
    QVERIFY(play != nullptr && status != nullptr);

    window.onPlayClicked();
    QCOMPARE(requested.count(), 1);
    QCOMPARE(play->text(), QStringLiteral("Ellenőrzés…"));
    QCOMPARE(status->text(), QStringLiteral("Frissítés ellenőrzése…"));

    // A failed check fails open and continues the launch path (here it stops at
    // the missing session instead of launching).
    window.showUpdateCheckFailed(QStringLiteral("offline"));
    QCOMPARE(requested.count(), 1);
    QVERIFY(status->text().contains(QStringLiteral("Nincs bejelentkezve")));

    // A newer version takes over: the game does not start, the installer is
    // requested with the pending-launch marker, and no question dialog appears.
    QStringList asked;
    window.setUpdatePromptAskerForTesting([&asked](const QString &version) {
        asked.append(version);
        return false;
    });
    QStringList downloads;
    window.setUpdateDownloadHandlerForTesting(
        [&downloads](const QString &version, bool pendingLaunch) {
            downloads.append(version + (pendingLaunch ? QStringLiteral(":play")
                                                      : QStringLiteral(":manual")));
        });
    window.onPlayClicked();
    QCOMPARE(requested.count(), 2);
    const QString sha(64, QLatin1Char('a'));
    window.showUpdateAvailable(QStringLiteral("99.0.0"),
                               QStringLiteral("https://example.com/setup.exe"), sha);
    QCOMPARE(downloads, QStringList{QStringLiteral("99.0.0:play")});
    QVERIFY(asked.isEmpty());
    QVERIFY(!status->text().contains(QStringLiteral("Nincs bejelentkezve")));
}

void TestLauncherWindow::gameRunningStateWaitsForMinecraftWindow()
{
    LauncherWindow window;
    window.resize(1200, 800);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    bool visible = false;
    qint64 probedPid = 0;
    window.setGameWindowProbeForTesting([&visible, &probedPid](qint64 pid) {
        probedPid = pid;
        return visible;
    });
    auto *play = window.findChild<QPushButton *>(QStringLiteral("playButton"));
    auto *bar = window.findChild<QProgressBar *>(QStringLiteral("playProgress"));
    auto *status = window.findChild<QLabel *>(QStringLiteral("launchStatusLabel"));
    QVERIFY(play != nullptr && bar != nullptr && status != nullptr);

    window.enterGameWindowWaitForTesting(4242);
    QCoreApplication::processEvents();
    QCOMPARE(play->text(), QStringLiteral("JÁTÉK INDUL…"));
    QCOMPARE(status->text(), QStringLiteral("A Minecraft indul…"));
    QCOMPARE(play->property("launchState").toString(), QStringLiteral("idle"));
    QVERIFY(!bar->isHidden());
    QCOMPARE(probedPid, qint64(4242));

    // Only when the Minecraft window is actually visible does it say running.
    visible = true;
    QTRY_COMPARE_WITH_TIMEOUT(play->text(), QStringLiteral("JÁTÉK FUT"), 3000);
    QCOMPARE(status->text(), QStringLiteral("A játék fut. Bezárhatod a launchert."));
    QCOMPARE(play->property("launchState").toString(), QStringLiteral("running"));
    QVERIFY(bar->isHidden());
}

void TestLauncherWindow::deferredUpdatePromptWaitsForGameStop()
{
    LauncherWindow window;
    QStringList asked;
    window.setUpdatePromptAskerForTesting([&asked](const QString &version) {
        asked.append(version);
        return false;
    });

    const QString url = QStringLiteral("https://example.com/setup.exe");
    const QString sha(64, QLatin1Char('a'));

    // The game is running: a newly found update must not pop a dialog over it.
    window.setLaunchStateForTesting(false, true);
    window.showUpdateAvailable(QStringLiteral("99.0.0"), url, sha);
    QVERIFY(asked.isEmpty());

    // Leaving the game offers the deferred update exactly once.
    window.setLaunchStateForTesting(false);
    QCOMPARE(asked, QStringList{QStringLiteral("99.0.0")});
    window.showUpdateAvailable(QStringLiteral("99.0.0"), url, sha);
    QCOMPARE(asked.size(), 1);

    // While the launch is still being prepared the prompt waits as well.
    window.setLaunchStateForTesting(true);
    window.showUpdateAvailable(QStringLiteral("99.1.0"), url, sha);
    QCOMPARE(asked.size(), 1);
    window.setLaunchStateForTesting(false, false, QStringLiteral("boom"));
    QCOMPARE(asked.size(), 2);
    QCOMPARE(asked.last(), QStringLiteral("99.1.0"));
}

void TestLauncherWindow::railShowsServerStatusAndPlayerCount()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    const QByteArray json =
        R"({"version":{"name":"1.20.1","protocol":763},"players":{"max":20,"online":3},)"
        R"("description":{"text":"A Minecraft Server"}})";
    connect(&server, &QTcpServer::newConnection, &server, [&server, json]() {
        while (QTcpSocket *socket = server.nextPendingConnection()) {
            connect(socket, &QTcpSocket::readyRead, &server, [socket, json]() {
                socket->readAll();
                if (socket->property("answered").toBool())
                    return;
                socket->setProperty("answered", true);
                const auto varint = [](QByteArray &out, quint32 value) {
                    while ((value & ~0x7Fu) != 0) {
                        out.append(static_cast<char>((value & 0x7Fu) | 0x80u));
                        value >>= 7;
                    }
                    out.append(static_cast<char>(value));
                };
                QByteArray body;
                varint(body, 0);
                varint(body, static_cast<quint32>(json.size()));
                body.append(json);
                QByteArray frame;
                varint(frame, static_cast<quint32>(body.size()));
                frame.append(body);
                socket->write(frame);
                socket->flush();
            });
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        }
    });

    LauncherWindow window;
    window.resize(1024, 576);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *status = window.findChild<QLabel *>(QStringLiteral("railStatusLabel"));
    QVERIFY(status != nullptr);
    QCOMPARE(status->text(), QStringLiteral("Nem érhető el"));

    const QString address = QStringLiteral("127.0.0.1:%1").arg(server.serverPort());
    window.setServerStatusAddressForTesting(address);
    QTRY_COMPARE_WITH_TIMEOUT(status->text(), QStringLiteral("Online · 3/20 játékos"), 5000);
    QCOMPARE(status->property("state").toString(), QStringLiteral("online"));

    // Server goes down: the next query reads Offline.
    server.close();
    window.setServerStatusAddressForTesting(address);
    QTRY_COMPARE_WITH_TIMEOUT(status->text(), QStringLiteral("Offline"), 5000);
    QCOMPARE(status->property("state").toString(), QStringLiteral("offline"));
}

QTEST_MAIN(TestLauncherWindow)
#include "test_launcher_window.moc"
