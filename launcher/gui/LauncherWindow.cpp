// SPDX-License-Identifier: GPL-3.0-only
#include "LauncherWindow.h"

#include "AuthView.h"
#include "ConfirmDialog.h"
#include "HubBackdrop.h"
#include "SkinEditOverlay.h"
#include "SkinView.h"
#include "TitleBar.h"
#include "WindowGeometry.h"
#include "CrashReportDialog.h"
#include "auth/BackendAuthClient.h"
#include "auth/SessionManager.h"
#include "auth/TokenStorage.h"
#include "core/DownloadAsset.h"
#include "core/FriendlyError.h"
#include "core/InstanceList.h"
#include "core/InstancePersistence.h"
#include "core/JoinTicketHandoff.h"
#include "core/ServerInstance.h"
#include "core/SkinClient.h"
#include "core/SkinSlotStore.h"
#include "core/SystemMemory.h"
#include "core/SystemMotion.h"
#include "core/Version.h"
#include "game/JavaDetector.h"
#include "launch/GameWindowProbe.h"
#include "launch/LaunchTask.h"
#include "launch/java/JavaProvisioner.h"
#include "minecraft/InstanceContentSync.h"
#include "minecraft/InstanceProvisioner.h"
#include "minecraft/MinecraftInstance.h"
#include "ui/SkinPreviewWidget.h"
#include "updates/UpdateChecker.h"

#include <QAbstractItemModel>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QCursor>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFont>
#include <QFrame>
#include <QGridLayout>
#include <QGraphicsOpacityEffect>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QLocale>
#include <QDate>
#include <QDateTime>
#include <QMenu>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QProcess>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyle>
#include <QTimer>
#include <QUrl>
#include <QStyleHints>
#include <QSysInfo>
#include <QVBoxLayout>
#include <QWindow>

#ifdef Q_OS_WIN
#  include <windows.h>
#  include <windowsx.h>
#endif

namespace {

QString appDataDirectory()
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (dir.isEmpty())
        dir = QDir::homePath() + QStringLiteral("/.barelauncher");
    return dir;
}

// The right-rail status query is a single small TCP round trip; 30 s keeps the
// count fresh while the launcher sits open without hammering the server.
constexpr int kServerStatusPollMs = 30000;

} // namespace

QString LauncherWindow::defaultSettingsPath()
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (dir.isEmpty())
        dir = QDir::homePath() + QStringLiteral("/.barelauncher");
    return dir + QStringLiteral("/launcher.json");
}

LauncherWindow::LauncherWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_settingsPath(defaultSettingsPath())
    , m_tokenStorage(std::make_unique<TokenStorage>(appDataDirectory()))
    , m_authClient(new BackendAuthClient(this))
    , m_sessions(new SessionManager(m_authClient, m_tokenStorage.get(), this))
    , m_javaResolver([] { return JavaDetector::detectJava24(); })
{
    m_assetManager = new QNetworkAccessManager(this);
    // 8.4: 8 s after the start the button says the launch is taking longer,
    // without turning a normal wait into an error.
    m_slowLaunchTimer = new QTimer(this);
    m_slowLaunchTimer->setSingleShot(true);
    m_slowLaunchTimer->setInterval(8000);
    connect(m_slowLaunchTimer, &QTimer::timeout, this, &LauncherWindow::onLaunchSlow);
    // Play waits for this answer: a hung update server must not hold the
    // launch forever, so the gate opens after 12 s (fail open).
    m_launchUpdateTimeout = new QTimer(this);
    m_launchUpdateTimeout->setSingleShot(true);
    m_launchUpdateTimeout->setInterval(12000);
    connect(m_launchUpdateTimeout, &QTimer::timeout, this, [this]() {
        if (!m_launchUpdateCheckPending)
            return;
        m_launchUpdateCheckPending = false;
        appendLaunchLog(tr("A frissítés-ellenőrzés nem válaszolt időben, az indítás folytatódik."));
        proceedPlayFlow();
    });
    m_gameWindowProbe = [](qint64 pid) { return GameWindowProbe::isGameWindowVisible(pid); };
    m_gameWindowTimer = new QTimer(this);
    m_gameWindowTimer->setInterval(300);
    connect(m_gameWindowTimer, &QTimer::timeout, this, [this]() {
        if (!m_gameStarting)
            return;
        if (m_gameWindowProbe && m_gameWindowProbe(m_gameProcessPid))
            finishGameWindowWait();
    });
    // "Frissítés keresése" feedback: the result line is shown in the settings
    // card, and after an answer the button sleeps for 30 s so a curious click
    // does not hammer the update endpoint.
    m_updateResultTimeout = new QTimer(this);
    m_updateResultTimeout->setSingleShot(true);
    m_updateResultTimeout->setInterval(20000);
    connect(m_updateResultTimeout, &QTimer::timeout, this, [this]() {
        if (!m_updateCheckPending)
            return;
        m_updateCheckPending = false;
        setUpdateCheckState(tr("Nem érkezett válasz a frissítés-kiszolgálótól."), QStringLiteral("error"));
        startUpdateCooldown();
    });
    m_updateCooldownTimer = new QTimer(this);
    m_updateCooldownTimer->setInterval(1000);
    connect(m_updateCooldownTimer, &QTimer::timeout, this, [this]() {
        if (m_updateCooldownSeconds > 0)
            --m_updateCooldownSeconds;
        if (m_updateCooldownSeconds <= 0) {
            m_updateCooldownTimer->stop();
            if (m_checkUpdateButton != nullptr) {
                m_checkUpdateButton->setEnabled(true);
                m_checkUpdateButton->setText(tr("Frissítés keresése"));
            }
            return;
        }
        if (m_checkUpdateButton != nullptr)
            m_checkUpdateButton->setText(tr("Frissítés (%1 s)").arg(m_updateCooldownSeconds));
    });
    // Right-rail server status: Minecraft Server List Ping against the active
    // server's address. Results arrive asynchronously; failures read as offline.
    m_serverStatus = new ServerStatus(this);
    connect(m_serverStatus, &ServerStatus::statusChanged, this,
            [this](const ServerStatus::Result &result) { updateRailStatus(result); });
    // Frameless, but with the native resize frame kept (spec 5.1, route B):
    // the window manager still owns resize, snap and animations, the client
    // area covers the whole window, and this window draws its own title bar.
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowSystemMenuHint
                   | Qt::WindowMinMaxButtonsHint);
    setMinimumSize(WindowGeometry::minimumSize());

    buildUi();
    loadSettings();
    loadCachedSkin();
    applyTheme();
    updateAuthUi();
    attemptSessionRestore();
    refreshHub();
    readPendingLaunchMarker();
    fetchLauncherConfig();
}

LauncherWindow::~LauncherWindow() = default;

void LauncherWindow::buildUi()
{
    auto *central = new QWidget(this);
    central->setObjectName(QStringLiteral("launcherCentral"));
    auto *root = new QVBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    m_titleBar = new TitleBar(central);
    m_titleBar->setTitle(tr("BareLauncher"));
    root->addWidget(m_titleBar);
    setWindowTitle(tr("BareLauncher"));

    m_screens = new QStackedWidget(central);
    m_screens->setObjectName(QStringLiteral("launcherScreens"));

    m_authView = new AuthView(m_screens);
    m_authView->setVersionLabel(
        QStringLiteral("v%1").arg(QLatin1String(LauncherVersion::kVersion)));
    m_theme = Theme::modeFromName(m_settings.theme);
    m_authView->setThemeMode(m_theme);
    m_hub = buildHub();
    m_screens->addWidget(m_authView);
    m_screens->addWidget(m_hub);
    root->addWidget(m_screens, 1);

    setCentralWidget(central);

    // No QStatusBar: its flat strip ran to the window edge and showed through
    // in full screen. Status feedback goes to the launch column instead.

    // The overlay lives above the screens and is resized with the window.
    buildSettingsOverlay();
    // Child of the central widget (not of the screen stack): a QStackedWidget
    // only exposes its current page to accessibility, so an overlay parented
    // there would vanish from the screen reader tree. The title bar is raised
    // above the scrim when an overlay opens, so the caption buttons stay
    // clickable without hiding the overlay from assistive tech.
    m_overlay->setParent(central);
    m_overlay->hide();
    buildNewsOverlay();
    m_newsOverlay->setParent(central);

    connect(m_titleBar, &TitleBar::minimizeRequested, this, &QWidget::showMinimized);
    connect(m_titleBar, &TitleBar::maximizeRequested, this, &LauncherWindow::onWindowMaximizeRequested);
    connect(m_titleBar, &TitleBar::closeRequested, this, &QWidget::close);
    connect(m_authView, &AuthView::loginRequested, this, &LauncherWindow::onLoginRequested);
    connect(m_authView, &AuthView::registerRequested, this, &LauncherWindow::onRegisterRequested);
    connect(m_authView, &AuthView::settingsRequested, this, [this]() { showSettings(true); });
    connect(m_authView, &AuthView::themeToggleRequested, this, [this]() {
        setThemeMode(m_theme == Theme::Mode::Dark ? Theme::Mode::Light : Theme::Mode::Dark);
    });
    connect(m_playButton, &QPushButton::clicked, this, &LauncherWindow::onPlayClicked);

    showScreen(Screen::Auth);
}

QWidget *LauncherWindow::buildHub()
{
    auto *hub = new QWidget(this);
    hub->setObjectName(QStringLiteral("hub"));

    // Full-bleed background layer; the grid sits on top of it.
    m_backdrop = new HubBackdrop(hub);
    m_backdrop->setGeometry(hub->rect());
    connect(m_backdrop, &HubBackdrop::loadFailed, this,
            [this](const QString &) { updateServerSettingsCard(); });

    auto *grid = new QGridLayout(hub);
    // Tighter left edge so the character sits close to the frame; the play
    // column is centred against the whole grid instead of the middle cell.
    grid->setContentsMargins(12, 12, 12, 12);
    grid->setHorizontalSpacing(16);
    grid->setVerticalSpacing(8);

    auto *bannerBox = new QWidget(hub);
    bannerBox->setObjectName(QStringLiteral("hubBannerBox"));
    bannerBox->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);
    auto *bannerLayout = new QVBoxLayout(bannerBox);
    bannerLayout->setContentsMargins(0, 0, 0, 0);
    bannerLayout->setSpacing(0);

    // Top-left brand: the server's own SzetfagyunkSMP header lockup. The
    // launcher brand lives in the title bar, not here. The text label stays
    // as the accessible/fallback title.
    m_brandLogoLabel = new QLabel(bannerBox);
    m_brandLogoLabel->setObjectName(QStringLiteral("hubBrandLogo"));
    m_brandLogoLabel->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);
    m_brandLogoLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_brandLogoLabel->setAccessibleName(tr("SzetfagyunkSMP"));

    m_bannerLabel = new QLabel(tr("SzetfagyunkSMP"), bannerBox);
    m_bannerLabel->setObjectName(QStringLiteral("hubBanner"));
    m_bannerLabel->setTextFormat(Qt::PlainText);
    m_bannerLabel->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);

    // Image banner from the server config; the text label is the fallback.
    m_bannerImageLabel = new QLabel(bannerBox);
    m_bannerImageLabel->setObjectName(QStringLiteral("hubBannerImage"));
    m_bannerImageLabel->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);
    m_bannerImageLabel->setScaledContents(false);
    m_bannerImageLabel->hide();
    bannerLayout->addWidget(m_brandLogoLabel);
    bannerLayout->addWidget(m_bannerLabel);
    bannerLayout->addWidget(m_bannerImageLabel);

    m_extraButtonsRow = new QWidget(hub);
    m_extraButtonsRow->setObjectName(QStringLiteral("hubExtraButtons"));
    auto *extraLayout = new QHBoxLayout(m_extraButtonsRow);
    extraLayout->setContentsMargins(0, 0, 0, 0);
    extraLayout->setSpacing(8);
    m_extraButtonsRow->hide();

    m_serverButton = new QPushButton(tr("Szerver"), hub);
    m_serverButton->setObjectName(QStringLiteral("serverSelector"));
    m_serverButton->setCursor(Qt::PointingHandCursor);
    m_serverButton->setMaximumWidth(320);
    m_serverMenu = new QMenu(m_serverButton);
    m_serverButton->setMenu(m_serverMenu);
    m_serverButton->hide();

    m_serverDetailLabel = new QLabel(hub);
    m_serverDetailLabel->setObjectName(QStringLiteral("serverDetailLabel"));
    m_serverDetailLabel->setTextFormat(Qt::PlainText);
    // One line by design: a wrapped label's size hint would be the width of its
    // first line and the rest ("· server-id") would be clipped.
    m_serverDetailLabel->setWordWrap(false);
    // Only the "no instance" hint uses this line now; the brand lockup owns the
    // top-left identity slot.
    m_serverDetailLabel->hide();

    // Bottom-left: the player. The 3D viewer paints the nametag itself so the
    // plate can follow the head angle; the QLabel is only the accessible text
    // source and stays out of the layout.
    auto *skinColumn = new QWidget(hub);
    skinColumn->setObjectName(QStringLiteral("skinColumn"));
    auto *skinLayout = new QVBoxLayout(skinColumn);
    skinLayout->setContentsMargins(0, 0, 0, 0);
    skinLayout->setSpacing(4);
    m_nameTag = new QLabel(tr("Játékos"), skinColumn);
    m_nameTag->setObjectName(QStringLiteral("nameTag"));
    m_nameTag->setAlignment(Qt::AlignCenter);
    m_nameTag->hide();
    m_skinStage = new SkinView(skinColumn);
    m_skinStage->setObjectName(QStringLiteral("skinStage"));
    // A narrow stage: the character is 16:32, so a wide box only adds empty
    // space around it. The size follows the UI scale in applyTier().
    m_skinStage->setFixedSize(240, 400);
    m_skinStage->setNameTag(m_nameTag->text());
    m_skinEditButton = new QPushButton(tr("Szerkesztés"), skinColumn);
    m_skinEditButton->setObjectName(QStringLiteral("skinEditButton"));
    m_skinEditButton->setFlat(true);
    m_skinEditButton->setCursor(Qt::PointingHandCursor);
    skinLayout->addWidget(m_skinStage, 0, Qt::AlignHCenter);
    skinLayout->addWidget(m_skinEditButton, 0, Qt::AlignHCenter);

    // Bottom-centre: one primary action. It becomes a progress bar while the
    // launch runs (spec 4.4 / 8.4).
    auto *playColumn = new QWidget(hub);
    playColumn->setObjectName(QStringLiteral("playColumn"));
    auto *playLayout = new QVBoxLayout(playColumn);
    playLayout->setContentsMargins(0, 0, 0, 0);
    playLayout->setSpacing(8);
    playLayout->setAlignment(Qt::AlignHCenter | Qt::AlignBottom);

    m_playButton = new QPushButton(tr("JÁTÉK INDÍTÁSA"), playColumn);
    m_playButton->setObjectName(QStringLiteral("playButton"));
    m_playButton->setCursor(Qt::PointingHandCursor);
    m_playButton->setMinimumSize(280, 56);
    m_playButton->setMaximumWidth(320);
    // Under the button: a thin indeterminate bar (8.4). The pipeline emits no
    // per-step progress, so no percentage is shown and the size never changes.
    m_playProgress = new QProgressBar(playColumn);
    m_playProgress->setObjectName(QStringLiteral("playProgress"));
    m_playProgress->setRange(0, 0);
    m_playProgress->setTextVisible(false);
    m_playProgress->setFixedHeight(2);
    m_playProgress->hide();
    m_launchHintLabel = new QLabel(playColumn);
    m_launchHintLabel->setObjectName(QStringLiteral("launchHintLabel"));
    m_launchHintLabel->setWordWrap(true);
    m_launchHintLabel->setAlignment(Qt::AlignCenter);
    m_launchHintLabel->hide();
    m_launchStatusLabel = new QLabel(playColumn);
    m_launchStatusLabel->setObjectName(QStringLiteral("launchStatusLabel"));
    m_launchStatusLabel->setWordWrap(true);
    m_launchStatusLabel->setAlignment(Qt::AlignCenter);
    m_javaStatusLabel = new QLabel(playColumn);
    m_javaStatusLabel->setObjectName(QStringLiteral("javaStatusLabel"));
    m_javaStatusLabel->setWordWrap(true);
    m_javaStatusLabel->setAlignment(Qt::AlignCenter);
    m_javaStatusLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_javaStatusLabel->setMaximumWidth(420);
    playLayout->addWidget(m_playButton, 0, Qt::AlignHCenter);
    playLayout->addWidget(m_playProgress, 0, Qt::AlignHCenter);
    // No alignment flag: the wrapped labels must take the full column width so
    // the layout can ask for their wrapped height. A centred item uses only its
    // one-line size hint and clips the second line.
    playLayout->addWidget(m_launchHintLabel);
    playLayout->addWidget(m_launchStatusLabel);
    playLayout->addWidget(m_javaStatusLabel);

    // Right rail: server status and news, never competing with the play button.
    m_rail = new QWidget(hub);
    m_rail->setObjectName(QStringLiteral("hubRail"));
    m_rail->setMaximumWidth(320);
    auto *railLayout = new QVBoxLayout(m_rail);
    railLayout->setContentsMargins(0, 0, 0, 0);
    railLayout->setSpacing(12);
    auto *statusFrame = new QFrame(m_rail);
    statusFrame->setObjectName(QStringLiteral("railCard"));
    auto *statusLayout = new QVBoxLayout(statusFrame);
    auto *statusTitle = new QLabel(tr("Szerver státusz"), statusFrame);
    statusTitle->setObjectName(QStringLiteral("railCardTitle"));
    m_railStatusLabel = new QLabel(tr("Nem érhető el"), statusFrame);
    m_railStatusLabel->setObjectName(QStringLiteral("railStatusLabel"));
    m_railStatusLabel->setProperty("state", QStringLiteral("idle"));
    m_railStatusLabel->setWordWrap(true);
    statusLayout->addWidget(statusTitle);
    statusLayout->addWidget(m_railStatusLabel);
    auto *newsFrame = new QFrame(m_rail);
    newsFrame->setObjectName(QStringLiteral("railCard"));
    auto *newsLayout = new QVBoxLayout(newsFrame);
    auto *newsTitle = new QLabel(tr("Hírek"), newsFrame);
    newsTitle->setObjectName(QStringLiteral("railCardTitle"));
    m_railNewsLabel = new QLabel(tr("Nincs betöltött hír."), newsFrame);
    m_railNewsLabel->setObjectName(QStringLiteral("railCardBody"));
    m_railNewsLabel->setWordWrap(true);
    auto *newsButton = new QPushButton(tr("Hírek megnyitása"), newsFrame);
    newsButton->setObjectName(QStringLiteral("newsButton"));
    newsButton->setFlat(true);
    newsButton->setCursor(Qt::PointingHandCursor);
    newsLayout->addWidget(newsTitle);
    newsLayout->addWidget(m_railNewsLabel);
    newsLayout->addWidget(newsButton, 0, Qt::AlignLeft);
    railLayout->addWidget(statusFrame);
    railLayout->addWidget(newsFrame);
    railLayout->addStretch(1);

    // Top-right chrome: the quick light/dark switch sits next to settings, in
    // the same 36x36 box. Both glyphs are painted monochrome so they keep their
    // contrast in either theme.
    auto *topActions = new QWidget(hub);
    topActions->setObjectName(QStringLiteral("hubTopActions"));
    auto *topActionsLayout = new QHBoxLayout(topActions);
    topActionsLayout->setContentsMargins(0, 0, 0, 0);
    topActionsLayout->setSpacing(8);

    m_themeToggleButton = new QPushButton(topActions);
    m_themeToggleButton->setObjectName(QStringLiteral("themeToggleButton"));
    m_themeToggleButton->setCursor(Qt::PointingHandCursor);
    m_themeToggleButton->setFixedSize(36, 36);
    m_themeToggleButton->setToolTip(tr("Világos mód"));
    m_themeToggleButton->setAccessibleName(tr("Világos mód"));

    m_settingsButton = new QPushButton(topActions);
    m_settingsButton->setObjectName(QStringLiteral("settingsButton"));
    m_settingsButton->setToolTip(tr("Beállítások"));
    m_settingsButton->setAccessibleName(tr("Beállítások"));
    m_settingsButton->setCursor(Qt::PointingHandCursor);
    m_settingsButton->setFixedSize(36, 36);

    topActionsLayout->addWidget(m_themeToggleButton);
    topActionsLayout->addWidget(m_settingsButton);

    // A dedicated state instead of the hub when the server needs a newer
    // launcher (design 10.2). It covers the grid and only offers "Frissítés".
    m_updateGate = new QWidget(hub);
    m_updateGate->setObjectName(QStringLiteral("updateGate"));
    m_updateGate->setAttribute(Qt::WA_StyledBackground, true);
    auto *gateLayout = new QVBoxLayout(m_updateGate);
    gateLayout->setContentsMargins(48, 48, 48, 48);
    gateLayout->setSpacing(12);
    gateLayout->setAlignment(Qt::AlignCenter);
    auto *gateTitle = new QLabel(tr("Frissítés szükséges"), m_updateGate);
    gateTitle->setObjectName(QStringLiteral("updateGateTitle"));
    gateTitle->setAlignment(Qt::AlignCenter);
    m_updateGateBody = new QLabel(m_updateGate);
    m_updateGateBody->setObjectName(QStringLiteral("updateGateBody"));
    m_updateGateBody->setTextFormat(Qt::PlainText);
    m_updateGateBody->setWordWrap(true);
    m_updateGateBody->setMaximumWidth(460);
    m_updateGateBody->setAlignment(Qt::AlignCenter);
    m_updateGateButton = new QPushButton(tr("Frissítés"), m_updateGate);
    m_updateGateButton->setObjectName(QStringLiteral("updateGateButton"));
    m_updateGateButton->setProperty("primary", true);
    m_updateGateButton->setCursor(Qt::PointingHandCursor);
    m_updateGateButton->setMinimumWidth(160);
    gateLayout->addWidget(gateTitle);
    gateLayout->addWidget(m_updateGateBody);
    gateLayout->addWidget(m_updateGateButton, 0, Qt::AlignHCenter);
    m_updateGate->hide();

    grid->addWidget(bannerBox, 0, 0, Qt::AlignLeft | Qt::AlignTop);
    grid->addWidget(m_extraButtonsRow, 0, 1, Qt::AlignRight | Qt::AlignTop);
    grid->addWidget(topActions, 0, 2, Qt::AlignRight | Qt::AlignTop);
    grid->addWidget(m_serverButton, 1, 0, Qt::AlignLeft);
    grid->addWidget(m_serverDetailLabel, 2, 0, Qt::AlignLeft);
    grid->setRowStretch(3, 1);
    grid->addWidget(skinColumn, 4, 0, Qt::AlignLeft | Qt::AlignBottom);
    grid->addWidget(m_rail, 4, 2, Qt::AlignRight | Qt::AlignBottom);
    // Span all three columns and centre: the middle cell alone is offset by the
    // unequal side columns, which is what pushed the launch column to the right.
    grid->addWidget(playColumn, 4, 0, 1, 3, Qt::AlignHCenter | Qt::AlignBottom);
    grid->setColumnStretch(1, 1);

    m_hiddenLog = new QPlainTextEdit(hub);
    m_hiddenLog->setObjectName(QStringLiteral("launchLogView"));
    m_hiddenLog->setReadOnly(true);
    m_hiddenLog->hide();

    connect(m_settingsButton, &QPushButton::clicked, this, [this]() { showSettings(true); });
    connect(m_themeToggleButton, &QPushButton::clicked, this, [this]() {
        setThemeMode(m_theme == Theme::Mode::Dark ? Theme::Mode::Light : Theme::Mode::Dark);
    });
    connect(m_skinEditButton, &QPushButton::clicked, this, [this]() { showSkinEditor(true); });
    connect(m_skinStage, &SkinView::clicked, this, [this]() { showSkinEditor(true); });
    // A .png dropped on the character opens the editor with the file already in
    // the preview; the upload still needs the explicit Feltöltés click.
    connect(m_skinStage, &SkinView::skinDropped, this, [this](const QString &path) {
        ensureSkinEditor();
        if (m_skinEditor == nullptr)
            return;
        m_skinEditor->setPlayerName(m_nameTag != nullptr ? m_nameTag->text() : QString());
        // The preview for the dropped file wins; the editor validates it and
        // reports a rejected file in its own status line.
        m_skinEditor->openWithSkin(path);
    });
    connect(m_serverMenu, &QMenu::aboutToShow, this, [this]() { populateServerMenu(); });
    connect(newsButton, &QPushButton::clicked, this, &LauncherWindow::onNewsClicked);
    connect(m_updateGateButton, &QPushButton::clicked, this,
            &LauncherWindow::updateCheckRequested);
    m_backdrop->lower();
    return hub;
}

QWidget *LauncherWindow::makeSettingsCard(const QString &title, QVBoxLayout **bodyOut, QWidget *parent)
{
    auto *frame = new QFrame(parent);
    frame->setObjectName(QStringLiteral("settingsCardBlock"));
    auto *layout = new QVBoxLayout(frame);
    layout->setContentsMargins(16, 14, 16, 16);
    layout->setSpacing(10);
    auto *titleLabel = new QLabel(title, frame);
    titleLabel->setObjectName(QStringLiteral("settingsCardTitle"));
    layout->addWidget(titleLabel);
    auto *body = new QVBoxLayout();
    body->setSpacing(8);
    body->setContentsMargins(0, 0, 0, 0);
    layout->addLayout(body);
    if (bodyOut != nullptr)
        *bodyOut = body;
    return frame;
}

void LauncherWindow::buildSettingsOverlay()
{
    m_overlay = new QWidget(this);
    m_overlay->setObjectName(QStringLiteral("settingsOverlay"));
    m_overlay->setAttribute(Qt::WA_StyledBackground, true);

    auto *scrimLayout = new QVBoxLayout(m_overlay);
    scrimLayout->setContentsMargins(24, 24, 24, 24);
    scrimLayout->setAlignment(Qt::AlignCenter);

    m_settingsCard = new QFrame(m_overlay);
    m_settingsCard->setObjectName(QStringLiteral("settingsCard"));
    m_settingsCard->setMaximumWidth(720);
    auto *cardLayout = new QVBoxLayout(m_settingsCard);
    cardLayout->setContentsMargins(24, 20, 24, 20);
    cardLayout->setSpacing(12);

    auto *header = new QHBoxLayout();
    auto *title = new QLabel(tr("Beállítások"), m_settingsCard);
    title->setObjectName(QStringLiteral("settingsTitle"));
    m_settingsCloseButton = new QPushButton(QStringLiteral("✕"), m_settingsCard);
    m_settingsCloseButton->setObjectName(QStringLiteral("settingsCloseButton"));
    m_settingsCloseButton->setFixedSize(28, 28);
    m_settingsCloseButton->setFlat(true);
    m_settingsCloseButton->setCursor(Qt::PointingHandCursor);
    m_settingsCloseButton->setToolTip(tr("Bezárás"));
    header->addWidget(title);
    header->addStretch(1);
    header->addWidget(m_settingsCloseButton);
    cardLayout->addLayout(header);

    m_settingsScroll = new QScrollArea(m_settingsCard);
    m_settingsScroll->setObjectName(QStringLiteral("settingsScroll"));
    m_settingsScroll->setWidgetResizable(true);
    m_settingsScroll->setFrameShape(QFrame::NoFrame);
    m_settingsScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_settingsScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_settingsContent = new QWidget(m_settingsScroll);
    auto *contentLayout = new QVBoxLayout(m_settingsContent);
    contentLayout->setContentsMargins(0, 0, 8, 0);
    contentLayout->setSpacing(16);

    QVBoxLayout *body = nullptr;

    // 1. Appearance.
    QWidget *appearance = makeSettingsCard(tr("Megjelenés"), &body, m_settingsContent);
    auto *themeRow = new QHBoxLayout();
    m_themeDarkButton = new QPushButton(tr("Sötét"), appearance);
    m_themeDarkButton->setObjectName(QStringLiteral("themeDarkButton"));
    m_themeLightButton = new QPushButton(tr("Világos"), appearance);
    m_themeLightButton->setObjectName(QStringLiteral("themeLightButton"));
    for (QPushButton *button : {m_themeDarkButton, m_themeLightButton}) {
        button->setCheckable(true);
        button->setCursor(Qt::PointingHandCursor);
        button->setProperty("secondary", true);
    }
    themeRow->addWidget(m_themeDarkButton);
    themeRow->addWidget(m_themeLightButton);
    themeRow->addStretch(1);
    body->addLayout(themeRow);

    // One scale for every screen: fonts, controls, cards and the character.
    // 100 % is compact, 150 % is the designed default, 200 % is large.
    auto *scaleRow = new QHBoxLayout();
    auto *scaleCaption = new QLabel(tr("Felület mérete"), appearance);
    scaleCaption->setObjectName(QStringLiteral("uiScaleCaption"));
    m_uiScaleSlider = new QSlider(Qt::Horizontal, appearance);
    m_uiScaleSlider->setObjectName(QStringLiteral("uiScaleSlider"));
    m_uiScaleSlider->setRange(100, 200);
    m_uiScaleSlider->setSingleStep(5);
    m_uiScaleSlider->setPageStep(10);
    m_uiScaleSlider->setValue(m_settings.uiScalePercent);
    m_uiScaleSlider->setToolTip(tr("A teljes launcher mérete, 100 és 200% között."));
    m_uiScaleValueLabel = new QLabel(QStringLiteral("%1%").arg(m_settings.uiScalePercent),
                                     appearance);
    m_uiScaleValueLabel->setObjectName(QStringLiteral("uiScaleValueLabel"));
    m_uiScaleValueLabel->setMinimumWidth(48);
    m_uiScaleValueLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    scaleRow->addWidget(scaleCaption);
    scaleRow->addWidget(m_uiScaleSlider, 1);
    scaleRow->addWidget(m_uiScaleValueLabel);
    body->addLayout(scaleRow);

    // Design 6.7: the switch parks the character animation and the short
    // transitions. Until the player touches it, the OS preference decides.
    m_reducedMotionCheck = new QCheckBox(tr("Csökkentett mozgás"), appearance);
    m_reducedMotionCheck->setObjectName(QStringLiteral("reducedMotionCheck"));
    m_reducedMotionCheck->setCursor(Qt::PointingHandCursor);
    m_reducedMotionCheck->setToolTip(
        tr("Leállítja a karakter sétáló animációját, az elengedés utáni "
           "tehetetlenséget és a késleltetett visszatérést."));
    body->addWidget(m_reducedMotionCheck, 0, Qt::AlignLeft);
    contentLayout->addWidget(appearance);

    // 2. Performance.
    QWidget *performance = makeSettingsCard(tr("Teljesítmény"), &body, m_settingsContent);
    auto *ramRow = new QHBoxLayout();
    m_ramSlider = new QSlider(Qt::Horizontal, performance);
    m_ramSlider->setObjectName(QStringLiteral("ramSlider"));
    const int allowed = SystemMemory::allowedMaxMb();
    m_ramSlider->setRange(SystemMemory::kMinMb, qMax(SystemMemory::kMinMb, allowed));
    m_ramSlider->setSingleStep(256);
    m_ramSlider->setPageStep(512);
    m_ramValueLabel = new QLabel(tr("4 GB"), performance);
    m_ramValueLabel->setObjectName(QStringLiteral("ramValueLabel"));
    m_autoRamButton = new QPushButton(tr("Automatikus"), performance);
    m_autoRamButton->setObjectName(QStringLiteral("autoRamButton"));
    m_autoRamButton->setProperty("secondary", true);
    ramRow->addWidget(m_ramSlider, 1);
    ramRow->addWidget(m_ramValueLabel);
    ramRow->addWidget(m_autoRamButton);
    m_ramInfoLabel = new QLabel(performance);
    m_ramInfoLabel->setObjectName(QStringLiteral("ramInfoLabel"));
    m_ramInfoLabel->setWordWrap(true);
    body->addLayout(ramRow);
    body->addWidget(m_ramInfoLabel);
    contentLayout->addWidget(performance);

    // 3. Account.
    QWidget *account = makeSettingsCard(tr("Fiók"), &body, m_settingsContent);
    m_accountLabel = new QLabel(tr("Nincs bejelentkezve"), account);
    m_accountLabel->setObjectName(QStringLiteral("accountSummaryLabel"));
    m_accountLabel->setWordWrap(true);
    m_skinPreview = new SkinPreviewWidget(account);
    m_skinPreview->setObjectName(QStringLiteral("skinPreview"));
    m_skinPreview->setAuthClient(m_authClient);
    m_openSkinEditorButton = new QPushButton(tr("Skin szerkesztése"), account);
    m_openSkinEditorButton->setObjectName(QStringLiteral("openSkinEditorButton"));
    m_openSkinEditorButton->setProperty("secondary", true);
    m_openSkinEditorButton->setCursor(Qt::PointingHandCursor);
    auto *accountRow = new QHBoxLayout();
    m_logoutButton = new QPushButton(tr("Kijelentkezés"), account);
    m_logoutButton->setObjectName(QStringLiteral("logoutButton"));
    m_changePasswordButton = new QPushButton(tr("Jelszó módosítása (web)"), account);
    m_changePasswordButton->setObjectName(QStringLiteral("changePasswordButton"));
    m_changePasswordButton->setProperty("secondary", true);
    m_deleteProfileButton = new QPushButton(tr("Profil törlése"), account);
    m_deleteProfileButton->setObjectName(QStringLiteral("deleteProfileButton"));
    m_deleteProfileButton->setProperty("destructive", true);
    m_deleteProfileButton->setCursor(Qt::PointingHandCursor);
    m_deleteProfileButton->setToolTip(
        tr("A helyi profil eltávolítása erről a gépről."));
    accountRow->addWidget(m_openSkinEditorButton);
    accountRow->addWidget(m_logoutButton);
    accountRow->addWidget(m_changePasswordButton);
    accountRow->addStretch(1);
    auto *accountDangerRow = new QHBoxLayout();
    accountDangerRow->addStretch(1);
    accountDangerRow->addWidget(m_deleteProfileButton);
    body->addWidget(m_accountLabel);
    body->addWidget(m_skinPreview);
    body->addLayout(accountRow);
    body->addLayout(accountDangerRow);
    contentLayout->addWidget(account);

    // 4. Launcher.
    QWidget *launcher = makeSettingsCard(tr("BareLauncher"), &body, m_settingsContent);
    m_versionLabel = new QLabel(
        tr("Verzió: %1").arg(QLatin1String(LauncherVersion::kVersion)), launcher);
    m_versionLabel->setObjectName(QStringLiteral("launcherVersionLabel"));
    m_offlineCheck = new QCheckBox(tr("Offline mód"), launcher);
    m_offlineCheck->setObjectName(QStringLiteral("offlineModeCheck"));
    m_offlineCheck->setCursor(Qt::PointingHandCursor);
    m_offlineCheck->setToolTip(
        tr("Offline módban nincs bejelentkezés, játékindítás és skinfeltöltés."));
    auto *launcherRow = new QHBoxLayout();
    m_checkUpdateButton = new QPushButton(tr("Frissítés keresése"), launcher);
    m_checkUpdateButton->setObjectName(QStringLiteral("checkUpdateButton"));
    m_checkUpdateButton->setProperty("secondary", true);
    m_crashButton = new QPushButton(tr("Hibajelentés"), launcher);
    m_crashButton->setObjectName(QStringLiteral("crashButton"));
    m_crashButton->setProperty("secondary", true);
    m_openLogButton = new QPushButton(tr("Napló megnyitása"), launcher);
    m_openLogButton->setObjectName(QStringLiteral("openLogButton"));
    m_openLogButton->setProperty("secondary", true);
    m_deleteLauncherButton = new QPushButton(tr("Launcher törlése"), launcher);
    m_deleteLauncherButton->setObjectName(QStringLiteral("deleteLauncherButton"));
    m_deleteLauncherButton->setProperty("destructive", true);
    m_deleteLauncherButton->setCursor(Qt::PointingHandCursor);
    m_deleteLauncherButton->setToolTip(
        tr("A launcher helyi adatainak törlése és kilépés."));
    launcherRow->addWidget(m_checkUpdateButton);
    launcherRow->addWidget(m_crashButton);
    launcherRow->addWidget(m_openLogButton);
    launcherRow->addStretch(1);
    auto *launcherDangerRow = new QHBoxLayout();
    launcherDangerRow->addStretch(1);
    launcherDangerRow->addWidget(m_deleteLauncherButton);
    // The check result lives under the row: "Új verzió érhető el", "Naprakész"
    // or the failure reason, so the button click always has a visible answer.
    m_updateCheckLabel = new QLabel(launcher);
    m_updateCheckLabel->setObjectName(QStringLiteral("updateCheckLabel"));
    m_updateCheckLabel->setTextFormat(Qt::PlainText);
    m_updateCheckLabel->setWordWrap(true);
    m_updateCheckLabel->hide();
    body->addWidget(m_versionLabel);
    body->addWidget(m_offlineCheck, 0, Qt::AlignLeft);
    body->addLayout(launcherRow);
    body->addWidget(m_updateCheckLabel);
    body->addLayout(launcherDangerRow);
    contentLayout->addWidget(launcher);

    // 5. Server.
    QWidget *server = makeSettingsCard(tr("Szerver"), &body, m_settingsContent);
    m_serverSettingsLabel = new QLabel(server);
    m_serverSettingsLabel->setObjectName(QStringLiteral("serverSettingsLabel"));
    m_serverSettingsLabel->setTextFormat(Qt::PlainText);
    m_serverSettingsLabel->setWordWrap(true);
    m_serverConfigLabel = new QLabel(server);
    m_serverConfigLabel->setObjectName(QStringLiteral("serverConfigLabel"));
    m_serverConfigLabel->setTextFormat(Qt::PlainText);
    m_serverConfigLabel->setWordWrap(true);
    m_serverLinksLabel = new QLabel(server);
    m_serverLinksLabel->setObjectName(QStringLiteral("serverLinksLabel"));
    m_serverLinksLabel->setTextFormat(Qt::PlainText);
    m_serverLinksLabel->setWordWrap(true);
    m_backgroundErrorLabel = new QLabel(tr("A szerver háttere nem tölthető be."), server);
    m_backgroundErrorLabel->setObjectName(QStringLiteral("backgroundErrorLabel"));
    m_backgroundErrorLabel->setWordWrap(true);
    m_backgroundErrorLabel->hide();
    body->addWidget(m_serverSettingsLabel);
    body->addWidget(m_serverConfigLabel);
    body->addWidget(m_serverLinksLabel);
    body->addWidget(m_backgroundErrorLabel);
    contentLayout->addWidget(server);

    // 6. Developer (alpha).
    QWidget *developer = makeSettingsCard(tr("Fejlesztői"), &body, m_settingsContent);
    developer->setObjectName(QStringLiteral("developerCard"));
    m_backendUrlEdit = new QLineEdit(developer);
    m_backendUrlEdit->setObjectName(QStringLiteral("backendUrlEdit"));
    m_backendUrlEdit->setPlaceholderText(QStringLiteral("https://api.example.com"));
    m_backendUrlEdit->setClearButtonEnabled(true);
    m_saveBackendButton = new QPushButton(tr("Mentés"), developer);
    m_saveBackendButton->setObjectName(QStringLiteral("saveBackendButton"));
    m_capabilitiesLabel = new QLabel(developer);
    m_capabilitiesLabel->setObjectName(QStringLiteral("capabilitiesLabel"));
    m_capabilitiesLabel->setWordWrap(true);
    auto *backendRow = new QHBoxLayout();
    backendRow->addWidget(m_backendUrlEdit, 1);
    backendRow->addWidget(m_saveBackendButton);
    body->addLayout(backendRow);
    body->addWidget(m_capabilitiesLabel);
    contentLayout->addWidget(developer);

    contentLayout->addStretch(1);
    m_settingsScroll->setWidget(m_settingsContent);
    cardLayout->addWidget(m_settingsScroll, 1);
    scrimLayout->addWidget(m_settingsCard, 1, Qt::AlignCenter);

    connect(m_settingsCloseButton, &QPushButton::clicked, this, [this]() { showSettings(false); });
    connect(m_themeDarkButton, &QPushButton::clicked, this,
            [this]() { setThemeMode(Theme::Mode::Dark); });
    connect(m_themeLightButton, &QPushButton::clicked, this,
            [this]() { setThemeMode(Theme::Mode::Light); });
    connect(m_uiScaleSlider, &QSlider::valueChanged, this, [this](int value) {
        if (m_uiScaleValueLabel != nullptr)
            m_uiScaleValueLabel->setText(QStringLiteral("%1%").arg(value));
        if (m_settings.uiScalePercent == value)
            return;
        m_settings.uiScalePercent = value;
        applyUiScale();
        applyTier();
        // A drag emits a handful of steps; persisting each keeps the slider
        // truthful if the launcher is closed mid-drag.
        (void)saveSettings();
    });
    connect(m_ramSlider, &QSlider::valueChanged, this, &LauncherWindow::onRamSliderChanged);
    connect(m_autoRamButton, &QPushButton::clicked, this, &LauncherWindow::onAutoRamClicked);
    connect(m_logoutButton, &QPushButton::clicked, this, &LauncherWindow::onLogoutClicked);
    connect(m_changePasswordButton, &QPushButton::clicked, this, [this]() {
        const QUrl url(m_authClient->backendUrl());
        if (url.isValid())
            QDesktopServices::openUrl(url);
    });
    connect(m_checkUpdateButton, &QPushButton::clicked, this,
            &LauncherWindow::onCheckUpdateClicked);
    connect(m_crashButton, &QPushButton::clicked, this, &LauncherWindow::onCrashReportClicked);
    connect(m_openLogButton, &QPushButton::clicked, this, &LauncherWindow::onOpenLogClicked);
    connect(m_saveBackendButton, &QPushButton::clicked, this, &LauncherWindow::onSaveBackendUrl);
    connect(m_backendUrlEdit, &QLineEdit::returnPressed, this, &LauncherWindow::onSaveBackendUrl);
    connect(m_skinPreview, &SkinPreviewWidget::skinUploadFinished,
            this, &LauncherWindow::onSkinUploadFinished);
    connect(m_offlineCheck, &QCheckBox::toggled, this, &LauncherWindow::onOfflineModeToggled);
    connect(m_reducedMotionCheck, &QCheckBox::toggled, this,
            [this](bool reduced) { setReducedMotion(reduced); });
    connect(m_deleteProfileButton, &QPushButton::clicked, this,
            &LauncherWindow::onDeleteProfileClicked);
    connect(m_deleteLauncherButton, &QPushButton::clicked, this,
            &LauncherWindow::onDeleteLauncherClicked);
}

void LauncherWindow::buildNewsOverlay()
{
    m_newsOverlay = new QWidget(this);
    m_newsOverlay->setObjectName(QStringLiteral("newsOverlay"));
    m_newsOverlay->setAttribute(Qt::WA_StyledBackground, true);
    m_newsOverlay->hide();

    auto *scrimLayout = new QVBoxLayout(m_newsOverlay);
    scrimLayout->setContentsMargins(24, 24, 24, 24);
    scrimLayout->setAlignment(Qt::AlignCenter);

    m_newsCard = new QFrame(m_newsOverlay);
    m_newsCard->setObjectName(QStringLiteral("newsCard"));
    auto *cardLayout = new QVBoxLayout(m_newsCard);
    cardLayout->setContentsMargins(24, 20, 24, 20);
    cardLayout->setSpacing(12);

    auto *header = new QHBoxLayout();
    auto *title = new QLabel(tr("Hírek"), m_newsCard);
    title->setObjectName(QStringLiteral("settingsTitle"));
    auto *close = new QPushButton(QStringLiteral("✕"), m_newsCard);
    close->setObjectName(QStringLiteral("newsCloseButton"));
    close->setFixedSize(28, 28);
    close->setFlat(true);
    close->setCursor(Qt::PointingHandCursor);
    close->setToolTip(tr("Bezárás"));
    header->addWidget(title);
    header->addStretch(1);
    header->addWidget(close);
    cardLayout->addLayout(header);

    m_newsScroll = new QScrollArea(m_newsCard);
    m_newsScroll->setObjectName(QStringLiteral("newsScroll"));
    m_newsScroll->setWidgetResizable(true);
    m_newsScroll->setFrameShape(QFrame::NoFrame);
    m_newsScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_newsScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_newsList = new QWidget(m_newsScroll);
    m_newsList->setObjectName(QStringLiteral("newsList"));
    m_newsListLayout = new QVBoxLayout(m_newsList);
    m_newsListLayout->setContentsMargins(0, 0, 8, 0);
    m_newsListLayout->setSpacing(0);
    m_newsScroll->setWidget(m_newsList);
    cardLayout->addWidget(m_newsScroll, 1);
    scrimLayout->addWidget(m_newsCard, 1, Qt::AlignCenter);

    connect(close, &QPushButton::clicked, this, [this]() { showNewsOverlay(false); });
}

void LauncherWindow::updateNewsHtml()
{
    if (m_newsListLayout == nullptr)
        return;
    // The feed is rebuilt as widgets instead of one rich-text blob: only real
    // widgets give a guaranteed 1 px separator and a stable 80 % width across
    // platforms, and the date line can be a real, smaller label.
    auto clearLayout = [this]() {
        while (QLayoutItem *item = m_newsListLayout->takeAt(0)) {
            if (QWidget *widget = item->widget())
                widget->deleteLater();
            delete item;
        }
    };
    clearLayout();

    if (m_news.isEmpty()) {
        auto *empty = new QLabel(m_newsEmptyText, m_newsList);
        empty->setObjectName(QStringLiteral("newsEmpty"));
        empty->setWordWrap(true);
        empty->setTextFormat(Qt::PlainText);
        m_newsListLayout->addWidget(empty);
        m_newsListLayout->addStretch(1);
        return;
    }

    for (int i = 0; i < m_news.size(); ++i) {
        const NewsEntry &entry = m_news.at(i);
        if (i > 0) {
            // 80 % wide, centred, one pixel tall: two equal spacers and a frame
            // with eight times their stretch.
            auto *row = new QWidget(m_newsList);
            row->setObjectName(QStringLiteral("newsSeparatorRow"));
            auto *rowLayout = new QHBoxLayout(row);
            rowLayout->setContentsMargins(0, 10, 0, 10);
            rowLayout->setSpacing(0);
            rowLayout->addStretch(1);
            auto *line = new QFrame(row);
            line->setObjectName(QStringLiteral("newsSeparator"));
            line->setFixedHeight(1);
            line->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
            rowLayout->addWidget(line, 8);
            rowLayout->addStretch(1);
            m_newsListLayout->addWidget(row);
        }
        if (!entry.title.isEmpty()) {
            auto *title = new QLabel(entry.title, m_newsList);
            title->setObjectName(QStringLiteral("newsEntryTitle"));
            title->setWordWrap(true);
            title->setTextFormat(Qt::PlainText);
            title->setTextInteractionFlags(Qt::TextSelectableByMouse);
            m_newsListLayout->addWidget(title);
        }
        if (entry.published.isValid()) {
            // Today only needs the clock: "14:32" says more than today's date.
            const QString when = entry.published.date() == QDate::currentDate()
                                     ? entry.published.toString(QStringLiteral("HH:mm"))
                                     : QLocale().toString(entry.published.date(),
                                                          QLocale::ShortFormat);
            auto *date = new QLabel(when, m_newsList);
            date->setObjectName(QStringLiteral("newsEntryDate"));
            date->setTextInteractionFlags(Qt::TextSelectableByMouse);
            m_newsListLayout->addWidget(date);
        }
        if (!entry.body.isEmpty()) {
            auto *body = new QLabel(entry.body, m_newsList);
            body->setObjectName(QStringLiteral("newsEntryBody"));
            body->setWordWrap(true);
            body->setTextFormat(Qt::PlainText);
            body->setTextInteractionFlags(Qt::TextSelectableByMouse);
            m_newsListLayout->addWidget(body);
        }
        m_newsListLayout->addSpacing(2);
    }
    m_newsListLayout->addStretch(1);
}

void LauncherWindow::showNewsOverlay(bool open)
{
    if (m_newsOverlay == nullptr)
        return;
    if (!open) {
        fadeOverlayOut(m_newsOverlay);
        return;
    }
    QWidget *area = centralWidget();
    if (area != nullptr) {
        m_newsOverlay->setGeometry(area->rect());
        if (m_newsCard != nullptr) {
            const int cardWidth = qMin(qRound(680.0 * m_uiScale), area->width() - 48);
            // Height follows the content: a short feed should not leave a big
            // empty card, a long one still gets its scroll area.
            constexpr int kCardChrome = 96; // header, paddings, list margins
            int content = 0;
            if (m_newsList != nullptr) {
                m_newsList->setFixedWidth(qMax(160, cardWidth - 48 - 8));
                content = m_newsList->sizeHint().height();
            }
            const int wanted = qRound(content + kCardChrome * m_uiScale);
            const int maxHeight = area->height() - 48;
            const int minHeight = qRound(220.0 * m_uiScale);
            m_newsCard->setFixedSize(cardWidth, qBound(qMin(minHeight, maxHeight),
                                                       wanted, maxHeight));
        }
    }
    const bool wasVisible = m_newsOverlay->isVisible();
    m_newsOverlay->show();
    m_newsOverlay->raise();
    if (m_titleBar != nullptr)
        m_titleBar->raise();
    if (!wasVisible)
        fadeOverlayIn(m_newsOverlay);
}

void LauncherWindow::loadSettings()
{
    SettingsStore::Settings loaded;
    m_settings = SettingsStore::load(m_settingsPath, loaded) ? loaded : SettingsStore::defaults();
    // A pre-configured build (or a test machine) can point at the backend with
    // an environment variable until the player saves one in the settings.
    if (m_settings.backendUrl.isEmpty()) {
        const QString fromEnv = qEnvironmentVariable("MCSERVER_BACKEND_URL").trimmed();
        if (!fromEnv.isEmpty())
            m_settings.backendUrl = fromEnv;
    }
    // A fresh install ships with the production backend already filled in, so
    // the player only has to enter a username and a password.
    if (m_settings.backendUrl.isEmpty())
        m_settings.backendUrl = QStringLiteral("https://szetfagyunksmp.hopto.org");
    m_theme = Theme::modeFromName(m_settings.theme);
    m_offline = m_settings.offlineMode;
    if (m_offlineCheck != nullptr) {
        QSignalBlocker blocker(m_offlineCheck);
        m_offlineCheck->setChecked(m_offline);
    }

    // The key is absent until the player makes a choice, so first start follows
    // Windows' "Animation effects" switch without freezing that decision in.
    if (!m_settings.reducedMotionSet)
        m_settings.reducedMotion = SystemMotion::prefersReducedMotion();
    if (m_reducedMotionCheck != nullptr) {
        QSignalBlocker blocker(m_reducedMotionCheck);
        m_reducedMotionCheck->setChecked(m_settings.reducedMotion);
    }

    if (m_uiScaleSlider != nullptr) {
        QSignalBlocker blocker(m_uiScaleSlider);
        m_uiScaleSlider->setValue(m_settings.uiScalePercent);
        m_uiScaleValueLabel->setText(QStringLiteral("%1%").arg(m_settings.uiScalePercent));
    }

    const int allowed = SystemMemory::allowedMaxMb();
    m_settings.maxMemoryMb = SystemMemory::clampToAllowed(m_settings.maxMemoryMb, allowed);
    if (m_ramSlider != nullptr) {
        QSignalBlocker blocker(m_ramSlider);
        m_ramSlider->setRange(SystemMemory::kMinMb, qMax(SystemMemory::kMinMb, allowed));
        m_ramSlider->setValue(m_settings.maxMemoryMb);
        m_ramValueLabel->setText(formatMb(m_settings.maxMemoryMb));
    }
    if (m_ramInfoLabel != nullptr) {
        const int total = SystemMemory::totalPhysicalMb();
        m_ramInfoLabel->setText(
            total > 0
                ? tr("A gépben %1 memória van; a játék legfeljebb %2 kaphat.")
                      .arg(formatMb(total), formatMb(allowed))
                : tr("A gép memóriája nem állapítható meg; legfeljebb %1 engedélyezett.")
                      .arg(formatMb(allowed)));
    }

    if (m_backendUrlEdit != nullptr) {
        m_backendUrlEdit->setText(m_settings.backendUrl);
        m_authClient->setBackendUrl(m_settings.backendUrl);
        m_backendUrlEdit->setText(m_authClient->backendUrl());
    }
    if (!m_settings.username.isEmpty())
        m_authView->setRememberedIdentifier(m_settings.username);

    applyReducedMotion();
    restoreWindowGeometry();
}

bool LauncherWindow::saveSettings()
{
    rememberWindowGeometry();
    return SettingsStore::save(m_settingsPath, m_settings);
}

void LauncherWindow::applyTheme()
{
    // A server accent is a layer on top of the base theme and only survives the
    // 4.5:1 check; otherwise the token palette is used unchanged.
    const ServerConfig::Server *server = activeServer();
    QColor accentFill;
    QColor onAccent;
    if (server != nullptr) {
        accentFill = QColor(server->accentFill);
        onAccent = QColor(server->onAccent);
    }
    const Theme::Palette palette =
        Theme::paletteWithAccent(m_theme, accentFill, onAccent, nullptr);
    setStyleSheet(Theme::styleSheet(palette, m_uiScale));
    m_styledScale = m_uiScale;
    if (m_titleBar != nullptr) {
        // The caption buttons are self-painted, so their five states need the
        // theme tokens: resting glyph, translucent hover plate, danger close.
        QColor glyph = palette.textSecondary;
        QColor hover = palette.textPrimary;
        hover.setAlpha(24);
        m_titleBar->setButtonColors(glyph, hover, palette.dangerFill, palette.onAccent);
    }
    if (m_authView != nullptr)
        m_authView->setThemeMode(m_theme);
    if (m_backdrop != nullptr)
        m_backdrop->setMode(m_theme);
    if (m_skinStage != nullptr) {
        // Hover hairline from the text token, kept translucent so the skin art
        // stays the focus (7.2.4).
        QColor outline = palette.textPrimary;
        outline.setAlpha(56);
        m_skinStage->setOutlineColor(outline);
    }
    if (m_themeDarkButton != nullptr) {
        m_themeDarkButton->setChecked(m_theme == Theme::Mode::Dark);
        m_themeLightButton->setChecked(m_theme == Theme::Mode::Light);
    }
    if (m_themeToggleButton != nullptr) {
        const bool light = m_theme == Theme::Mode::Light;
        // The icon shows the target mode: a moon while running light, a sun
        // while running dark.
        m_themeToggleButton->setIcon(Theme::themeToggleIcon(!light, palette.textPrimary, 20));
        m_themeToggleButton->setIconSize(QSize(20, 20));
        m_themeToggleButton->setToolTip(light ? tr("Sötét mód") : tr("Világos mód"));
        m_themeToggleButton->setAccessibleName(m_themeToggleButton->toolTip());
    }
    if (m_settingsButton != nullptr) {
        m_settingsButton->setIcon(Theme::settingsIcon(palette.textPrimary, 20));
        m_settingsButton->setIconSize(QSize(20, 20));
    }
    // Rebuild the news list so every label is recreated against the new
    // palette (the separator and date colours are part of the same shift).
    updateNewsHtml();
    refreshHub();
    update();
}

void LauncherWindow::setThemeMode(Theme::Mode mode)
{
    const bool animate = isVisible() && m_theme != mode && !m_settings.reducedMotion;
    // Grab the frame *before* the switch and dissolve it over the new one: the
    // backdrop art, the cards and the chrome all change together, which reads
    // as one crossfade (design 6.6 "only state changes animate", but a theme
    // change is a state change of the whole surface).
    QLabel *veil = nullptr;
    if (animate) {
        const QPixmap snapshot = grab();
        if (!snapshot.isNull()) {
            veil = new QLabel(this);
            veil->setObjectName(QStringLiteral("themeFadeVeil"));
            veil->setAttribute(Qt::WA_TransparentForMouseEvents, true);
            veil->setAttribute(Qt::WA_NoSystemBackground, true);
            veil->setPixmap(snapshot);
            veil->setGeometry(rect());
            veil->show();
            veil->raise();
        }
    }
    m_theme = mode;
    m_settings.theme = Theme::modeName(mode);
    applyTheme();
    (void)saveSettings();
    if (veil != nullptr)
        fadeOutAndDelete(veil, 220);
}

void LauncherWindow::fadeOutAndDelete(QWidget *widget, int milliseconds)
{
    if (widget == nullptr)
        return;
    if (m_settings.reducedMotion || milliseconds <= 0) {
        widget->deleteLater();
        return;
    }
    auto *effect = new QGraphicsOpacityEffect(widget);
    effect->setOpacity(1.0);
    widget->setGraphicsEffect(effect);
    auto *animation = new QPropertyAnimation(effect, "opacity", this);
    animation->setDuration(milliseconds);
    animation->setStartValue(1.0);
    animation->setEndValue(0.0);
    animation->setEasingCurve(QEasingCurve::OutCubic);
    connect(animation, &QPropertyAnimation::finished, widget, &QObject::deleteLater);
    animation->start(QAbstractAnimation::DeleteWhenStopped);
}

void LauncherWindow::fadeOverlayIn(QWidget *overlay)
{
    if (overlay == nullptr)
        return;
    // The previous effect (if any) is dropped first: an opacity layer left on a
    // live overlay would rasterise its text for no benefit.
    overlay->setGraphicsEffect(nullptr);
    if (m_settings.reducedMotion)
        return;
    auto *effect = new QGraphicsOpacityEffect(overlay);
    effect->setOpacity(0.0);
    overlay->setGraphicsEffect(effect);
    auto *animation = new QPropertyAnimation(effect, "opacity", this);
    animation->setDuration(140);
    animation->setStartValue(0.0);
    animation->setEndValue(1.0);
    animation->setEasingCurve(QEasingCurve::OutCubic);
    const quint64 token = ++m_overlayFadeToken;
    animation->start(QAbstractAnimation::DeleteWhenStopped);
    // Drop the layer once it is fully visible, so the card paints crisply.
    QTimer::singleShot(190, overlay, [overlay, this, token]() {
        if (token != m_overlayFadeToken)
            return; // a newer open/close owns the effect now
        overlay->setGraphicsEffect(nullptr);
    });
}

void LauncherWindow::fadeOverlayOut(QWidget *overlay)
{
    if (overlay == nullptr)
        return;
    const quint64 token = ++m_overlayFadeToken;
    if (m_settings.reducedMotion || !overlay->isVisible()) {
        overlay->setGraphicsEffect(nullptr);
        overlay->hide();
        return;
    }
    overlay->setGraphicsEffect(nullptr);
    auto *effect = new QGraphicsOpacityEffect(overlay);
    effect->setOpacity(1.0);
    overlay->setGraphicsEffect(effect);
    auto *animation = new QPropertyAnimation(effect, "opacity", this);
    animation->setDuration(120);
    animation->setStartValue(1.0);
    animation->setEndValue(0.0);
    animation->setEasingCurve(QEasingCurve::InCubic);
    connect(animation, &QPropertyAnimation::finished, this, [this, overlay, token]() {
        if (token != m_overlayFadeToken)
            return; // reopened during the fade: keep it visible
        overlay->hide();
        overlay->setGraphicsEffect(nullptr);
    });
    animation->start(QAbstractAnimation::DeleteWhenStopped);
}

Theme::Mode LauncherWindow::themeMode() const
{
    return m_theme;
}

bool LauncherWindow::isReducedMotion() const
{
    return m_settings.reducedMotion;
}

void LauncherWindow::setReducedMotion(bool reduced)
{
    if (m_settings.reducedMotion == reduced && m_settings.reducedMotionSet)
        return;
    m_settings.reducedMotion = reduced;
    m_settings.reducedMotionSet = true;
    if (m_reducedMotionCheck != nullptr && m_reducedMotionCheck->isChecked() != reduced) {
        QSignalBlocker blocker(m_reducedMotionCheck);
        m_reducedMotionCheck->setChecked(reduced);
    }
    applyReducedMotion();
    (void)saveSettings();
}

void LauncherWindow::applyReducedMotion()
{
    const bool reduced = m_settings.reducedMotion;
    if (m_skinStage != nullptr)
        m_skinStage->setReducedMotion(reduced);
    if (m_skinEditor != nullptr)
        m_skinEditor->setReducedMotion(reduced);
}

void LauncherWindow::showScreen(Screen screen)
{
    const int index = screen == Screen::Hub ? 1 : 0;
    const bool animate = isVisible() && m_screens->currentIndex() != index
                         && !m_settings.reducedMotion;
    if (animate) {
        // A snapshot of the outgoing screen dissolves over the incoming one, so
        // signing in and out is a single 200 ms move instead of a hard cut.
        const QPixmap snapshot = grab();
        m_screens->setCurrentIndex(index);
        if (!snapshot.isNull()) {
            auto *veil = new QLabel(this);
            veil->setObjectName(QStringLiteral("themeFadeVeil"));
            veil->setAttribute(Qt::WA_TransparentForMouseEvents, true);
            veil->setAttribute(Qt::WA_NoSystemBackground, true);
            veil->setPixmap(snapshot);
            veil->setGeometry(rect());
            veil->show();
            veil->raise();
            fadeOutAndDelete(veil, 200);
        }
    } else {
        m_screens->setCurrentIndex(index);
    }
    m_titleBar->setTitle(screen == Screen::Hub ? tr("BareLauncher") : tr("Üdvözöllek"));
}

LauncherWindow::Screen LauncherWindow::currentScreen() const
{
    return m_screens->currentIndex() == 1 ? Screen::Hub : Screen::Auth;
}

bool LauncherWindow::isLoggedIn() const
{
    return m_sessions != nullptr && m_sessions->currentSession() != nullptr;
}

QString LauncherWindow::backendUrl() const
{
    return m_authClient != nullptr ? m_authClient->backendUrl() : QString();
}

QString LauncherWindow::settingsPath() const
{
    return m_settingsPath;
}

void LauncherWindow::setInstanceList(InstanceList *list)
{
    if (m_instanceList == list)
        return;
    if (m_instanceList != nullptr)
        disconnect(m_instanceList, nullptr, this, nullptr);
    m_instanceList = list;
    if (m_instanceList != nullptr) {
        connect(m_instanceList, &QAbstractItemModel::modelReset, this,
                [this]() { refreshHub(); });
        connect(m_instanceList, &InstanceList::instancesChanged, this,
                [this]() { refreshHub(); });
    }
    if (m_selectedInstance < 0 && list != nullptr && list->count() > 0)
        m_selectedInstance = 0;
    refreshHub();
    if (m_configLoaded && m_activeServer >= 0 && m_activeServer < m_servers.size())
        ensureServerInstance(m_servers.at(m_activeServer));
}

InstanceList *LauncherWindow::instanceList() const
{
    return m_instanceList;
}

void LauncherWindow::setJavaResolver(std::function<QString()> resolver)
{
    m_javaResolver = std::move(resolver);
    m_javaResolved = false;
    m_javaPath.clear();
    refreshJavaStatus();
    refreshLaunchUi();
}

bool LauncherWindow::isLaunching() const
{
    return m_launching;
}

bool LauncherWindow::isSettingsOpen() const
{
    return m_settingsOpen;
}

void LauncherWindow::showSettings(bool open)
{
    if (m_overlay == nullptr)
        return;
    updateSettingsCardGeometry();
    // The overlay covers the whole client area; the title bar is raised above
    // it so minimize / maximize / close keep working while a card is open.
    QWidget *area = centralWidget();
    if (area != nullptr)
        m_overlay->setGeometry(area->rect());
    m_settingsOpen = open;
    if (open) {
        m_overlay->setVisible(true);
        m_overlay->raise();
        if (m_titleBar != nullptr)
            m_titleBar->raise();
        fadeOverlayIn(m_overlay);
        m_overlay->setFocus();
        m_settingsCloseButton->setFocus(Qt::OtherFocusReason);
    } else {
        // The fade keeps the card visible for ~120 ms, but the state is already
        // closed; a reopen during the fade cancels the pending hide.
        fadeOverlayOut(m_overlay);
        if (m_settingsButton != nullptr)
            m_settingsButton->setFocus(Qt::OtherFocusReason);
    }
}

void LauncherWindow::updateSettingsCardGeometry()
{
    if (m_settingsCard == nullptr || m_settingsScroll == nullptr || m_settingsContent == nullptr)
        return;

    // Design 7.3: 720 lp wide, but never wider than the window allows.
    constexpr int kOverlayMargin = 24;
    constexpr int kCardPadding = 24;
    constexpr int kCardVerticalPadding = 20;
    const int availableWidth = qMax(320, width() - 2 * kOverlayMargin);
    m_settingsCard->setFixedWidth(qMin(qRound(720.0 * m_uiScale), availableWidth));

    QLayout *cardLayout = m_settingsCard->layout();
    if (cardLayout != nullptr)
        cardLayout->activate();
    const int headerHeight = cardLayout != nullptr && cardLayout->count() > 0
        ? cardLayout->itemAt(0)->sizeHint().height()
        : 32;

    // QScrollArea::sizeHint() caches a small value and caps it, so the card
    // would stay short and scroll even when the window has room. Measure the
    // content at the width it will get instead, and stop at the free height.
    const int viewportWidth = qMax(240, m_settingsCard->width() - 2 * kCardPadding - 8);
    const int contentHeight = m_settingsContent->hasHeightForWidth()
        ? m_settingsContent->heightForWidth(viewportWidth)
        : m_settingsContent->sizeHint().height();
    const int chrome = 2 * kCardVerticalPadding + headerHeight + 12;
    const int maxScroll = qMax(160, height() - 2 * kOverlayMargin - chrome);
    m_settingsScroll->setFixedHeight(qMin(contentHeight, maxScroll));
}

bool LauncherWindow::isSkinEditorOpen() const
{
    return m_skinEditor != nullptr && m_skinEditor->isVisible();
}

QString LauncherWindow::skinSlotDirectory() const
{
    return appDataDirectory() + QStringLiteral("/skins");
}

void LauncherWindow::ensureSkinEditor()
{
    if (m_skinEditor != nullptr)
        return;
    if (m_skinClient == nullptr)
        m_skinClient = new SkinClient(m_authClient, this);
    // Child of the central widget like the other overlays (accessibility), and
    // the title bar is raised above it after open().
    QWidget *host = centralWidget() != nullptr ? centralWidget() : this;
    m_skinEditor = new SkinEditOverlay(host);
    m_skinEditor->setSkinClient(m_skinClient);
    m_skinEditor->setSlotDirectory(skinSlotDirectory());
    m_skinEditor->setUiScale(m_uiScale);
    m_skinEditor->setReducedMotion(m_settings.reducedMotion);
    connect(m_skinEditor, &SkinEditOverlay::skinChanged, this,
            &LauncherWindow::onSkinEditorChanged);
    connect(m_skinEditor, &SkinEditOverlay::closed, this, [this]() {
        if (m_skinEditButton != nullptr && m_skinEditButton->isVisible())
            m_skinEditButton->setFocus(Qt::OtherFocusReason);
    });
}

void LauncherWindow::showSkinEditor(bool open)
{
    if (open) {
        ensureSkinEditor();
        if (m_skinEditor == nullptr)
            return;
        m_skinEditor->setPlayerName(m_nameTag != nullptr ? m_nameTag->text() : QString());
        m_skinEditor->setUploadEnabled(isLoggedIn() && !m_offline);
        if (!m_skinImage.isNull())
            m_skinEditor->setCurrentSkin(m_skinImage);
        m_skinEditor->open();
        if (m_titleBar != nullptr)
            m_titleBar->raise();
        fadeOverlayIn(m_skinEditor);
        return;
    }
    if (m_skinEditor != nullptr) {
        // Snapshot first: the editor hides instantly (its state is closed right
        // away), the picture fades out over the hub, so closing still moves.
        auto *host = centralWidget();
        const QPixmap snapshot = m_settings.reducedMotion ? QPixmap() : m_skinEditor->grab();
        m_skinEditor->close();
        if (!snapshot.isNull() && host != nullptr) {
            auto *veil = new QLabel(host);
            veil->setObjectName(QStringLiteral("themeFadeVeil"));
            veil->setAttribute(Qt::WA_TransparentForMouseEvents, true);
            veil->setAttribute(Qt::WA_NoSystemBackground, true);
            veil->setPixmap(snapshot);
            veil->setGeometry(0, 0, host->width(), host->height());
            veil->show();
            veil->raise();
            if (m_titleBar != nullptr)
                m_titleBar->raise();
            fadeOutAndDelete(veil, 140);
        }
    }
}

void LauncherWindow::openSkinEditorForTesting()
{
    showSkinEditor(true);
}

void LauncherWindow::loadCachedSkin()
{
    if (m_skinStage == nullptr)
        return;
    const QList<SkinSlotStore::Slot> cached = SkinSlotStore::list(skinSlotDirectory());
    for (const SkinSlotStore::Slot &slot : cached) {
        const QImage image(slot.path);
        if (image.isNull())
            continue;
        m_skinImage = image;
        m_skinStage->setSkinImage(image);
        return;
    }
}

void LauncherWindow::onSkinEditorChanged(const QImage &image)
{
    if (image.isNull())
        return;
    m_skinImage = image;
    if (m_skinStage != nullptr)
        m_skinStage->setSkinImage(image);
}

void LauncherWindow::applyOfflineMode(bool offline)
{
    m_offline = offline;
    m_settings.offlineMode = offline;
    if (m_offlineCheck != nullptr) {
        QSignalBlocker blocker(m_offlineCheck);
        m_offlineCheck->setChecked(offline);
    }
    // Re-derives the auth screen, the skin preview gate and every launch reason
    // from the one flag, so the switch cannot disagree with the button.
    updateAuthUi();
    refreshLaunchUi();
    if (m_skinEditor != nullptr)
        m_skinEditor->setUploadEnabled(isLoggedIn() && !offline);
}

void LauncherWindow::onOfflineModeToggled(bool offline)
{
    applyOfflineMode(offline);
    (void)saveSettings();
}

bool LauncherWindow::isOfflineMode() const
{
    return m_offline;
}

void LauncherWindow::setOfflineModeForTesting(bool offline)
{
    applyOfflineMode(offline);
    (void)saveSettings();
}

void LauncherWindow::onLaunchSlow()
{
    m_launchSlow = true;
    refreshLaunchUi();
}

bool LauncherWindow::adminCardExists() const
{
    return m_adminCard != nullptr;
}

void LauncherWindow::setAdminForTesting(bool admin)
{
    m_admin = admin;
    updateAuthUi();
}

void LauncherWindow::setLaunchStateForTesting(bool launching, bool succeeded,
                                              const QString &error)
{
    resetGameWindowWait();
    m_launching = launching;
    m_launchSucceeded = !launching && succeeded;
    m_launchSlow = false;
    m_launchProgressText.clear();
    m_lastLaunchError = error;
    m_playFlowActive = false;
    m_launchUpdateCheckPending = false;
    m_contentSyncBeforeLaunch = false;
    if (m_launchUpdateTimeout != nullptr)
        m_launchUpdateTimeout->stop();
    refreshLaunchUi();
    // Returning to the idle state mirrors gameStopped: a deferred update prompt
    // becomes visible once no game is starting or running.
    maybeShowDeferredUpdatePrompt();
}

void LauncherWindow::updateAuthUi()
{
    const AuthSessionPtr session =
        m_sessions != nullptr ? m_sessions->currentSession() : AuthSessionPtr();
    const bool loggedIn = session != nullptr;
    const bool hasBackend = m_authClient != nullptr && !m_authClient->backendUrl().isEmpty();

    if (m_backendUrlEdit != nullptr) {
        m_backendUrlEdit->setEnabled(!loggedIn && !m_busy);
        m_saveBackendButton->setEnabled(!loggedIn && !m_busy);
    }
    m_authView->setBackendAvailable(hasBackend && !m_offline);
    m_authView->setBusy(m_busy);
    m_authView->setSubtitle(hasBackend ? tr("Jelentkezz be a folytatáshoz")
                                       : tr("Add meg a szerver címét a Beállításokban"));

    if (m_logoutButton != nullptr)
        m_logoutButton->setEnabled(loggedIn && !m_busy);
    if (m_deleteProfileButton != nullptr)
        m_deleteProfileButton->setEnabled(loggedIn && !m_busy);
    if (m_deleteLauncherButton != nullptr)
        m_deleteLauncherButton->setEnabled(!m_busy);
    if (m_skinPreview != nullptr)
        m_skinPreview->setEnabled(loggedIn && !m_offline);
    if (m_skinEditor != nullptr)
        m_skinEditor->setUploadEnabled(loggedIn && !m_offline);
    if (m_accountLabel != nullptr) {
        m_accountLabel->setText(loggedIn
            ? tr("Bejelentkezve: %1").arg(m_displayName.isEmpty() ? session->username
                                                                 : m_displayName)
            : tr("Nincs bejelentkezve"));
    }
    if (m_nameTag != nullptr) {
        m_nameTag->setText(loggedIn ? (m_displayName.isEmpty() ? session->username : m_displayName)
                                    : tr("Játékos"));
        // The plate is painted by SkinView so it can follow the head angle.
        if (m_skinStage != nullptr)
            m_skinStage->setNameTag(m_nameTag->text());
    }
    if (m_capabilitiesLabel != nullptr) {
        m_capabilitiesLabel->setText(hasBackend
            ? tr("Backend: %1").arg(m_authClient->backendUrl())
            : tr("Nincs beállított backend URL. Állítsd be a fejlesztői kártyán."));
    }
    updateServerSettingsCard();

    // The admin card exists only for an account with admin.access; a normal
    // player must not even see a disabled row.
    if (m_admin && m_adminCard == nullptr && m_settingsCard != nullptr) {
        auto *body = new QVBoxLayout();
        QWidget *card = makeSettingsCard(tr("Admin"), &body, m_settingsCard);
        card->setObjectName(QStringLiteral("adminCard"));
        m_adminButton = new QPushButton(tr("Admin felület"), card);
        m_adminButton->setObjectName(QStringLiteral("adminButton"));
        body->addWidget(m_adminButton);
        connect(m_adminButton, &QPushButton::clicked, this, &LauncherWindow::onOpenAdminClicked);
        static_cast<QVBoxLayout *>(m_settingsContent->layout())
            ->insertWidget(m_settingsContent->layout()->count() - 1, card);
        m_adminCard = card;
        updateSettingsCardGeometry();
    } else if (!m_admin && m_adminCard != nullptr) {
        m_adminCard->deleteLater();
        m_adminCard = nullptr;
        m_adminButton = nullptr;
        updateSettingsCardGeometry();
    }

    if (loggedIn) {
        showScreen(Screen::Hub);
        if (m_displayName.isEmpty())
            fetchProfile();
    } else if (currentScreen() == Screen::Hub) {
        showScreen(Screen::Auth);
    }
    refreshHub();
    refreshLaunchUi();
}

void LauncherWindow::setBusy(bool busy)
{
    m_busy = busy;
    updateAuthUi();
}

void LauncherWindow::attemptSessionRestore()
{
    if (m_settings.offlineMode || m_settings.username.isEmpty())
        return;
    if (m_authClient->backendUrl().isEmpty())
        return;
    m_sessions->restore(m_settings.username, [this](bool ok, const QString &error) {
        if (!ok)
            qWarning() << "Session restore failed:" << error;
        updateAuthUi();
    });
}

void LauncherWindow::fetchProfile()
{
    if (m_sessions == nullptr || m_authClient->backendUrl().isEmpty())
        return;
    // The access token may have expired during a long-running launcher
    // session: SessionManager refreshes it (one request at a time, shared by
    // concurrent callers) before handing it out.
    m_sessions->withValidAccessToken([this](const QString &accessToken, const QString &error) {
        if (accessToken.isEmpty()) {
            if (!error.isEmpty())
                qWarning() << "Profile fetch skipped:" << error;
            return;
        }
        const QString baseUrl = m_authClient->backendUrl();
        auto *manager = m_authClient->networkAccessManager();
        QNetworkRequest request(QUrl(baseUrl + QStringLiteral("/api/v1/account/me")));
        request.setRawHeader("Authorization", "Bearer " + accessToken.toUtf8());
        request.setTransferTimeout(15000);
        QNetworkReply *reply = manager->get(request);
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            const QByteArray payload = reply->read(512 * 1024);
            if (reply->error() == QNetworkReply::NoError) {
                const QJsonDocument doc = QJsonDocument::fromJson(payload);
                const QJsonObject object = doc.object();
                m_displayName = object.value(QStringLiteral("display_name")).toString();
                m_admin = object.value(QStringLiteral("admin")).toBool(false);
                if (m_displayName.isEmpty())
                    m_displayName = object.value(QStringLiteral("username")).toString();
                updateAuthUi();
            }
            reply->deleteLater();
        });
    });
}

void LauncherWindow::onLoginRequested(const QString &identifier, const QString &password)
{
    if (m_offline) {
        m_authView->setError(tr("Offline módban nem lehet bejelentkezni."));
        return;
    }
    if (m_authClient->backendUrl().isEmpty()) {
        m_authView->setError(tr("Előbb add meg a szerver címét a Beállításokban."));
        return;
    }
    m_authView->clearError();
    setBusy(true);
    m_sessions->login(identifier, password, deviceId(), deviceName(),
                      [this, identifier](bool ok, const QString &error) {
                          setBusy(false);
                          if (!ok) {
                              m_authView->setError(
                                  tr("Bejelentkezés sikertelen: %1")
                                      .arg(FriendlyError::explain(error)));
                              return;
                          }
                          // Remember the backend's canonical account name (not
                          // what was typed): the stored session, the next
                          // restore and the --username all key off it.
                          const AuthSessionPtr session = m_sessions->currentSession();
                          m_settings.username = (session != nullptr && !session->username.isEmpty())
                                                    ? session->username
                                                    : identifier;
                          (void)saveSettings();
                          m_displayName.clear();
                          m_admin = false;
                          updateAuthUi();
                          fetchLauncherConfig();
                      });
}

void LauncherWindow::onRegisterRequested(const QString &displayName, const QString &username,
                                         const QString &email, const QString &password)
{
    if (m_offline) {
        m_authView->setError(tr("Offline módban nem lehet fiókot létrehozni."));
        return;
    }
    if (m_authClient->backendUrl().isEmpty()) {
        m_authView->setError(tr("Előbb add meg a szerver címét a Beállításokban."));
        return;
    }
    m_authView->clearError();
    setBusy(true);
    m_sessions->registerWithProfile(username, password, displayName, email, deviceId(),
                                    deviceName(), [this, username, displayName](
                                                      bool ok, const QString &error) {
                                        setBusy(false);
                                        if (!ok) {
                                            m_authView->setError(
                                                tr("Regisztráció sikertelen: %1")
                                                    .arg(FriendlyError::explain(error)));
                                            return;
                                        }
                                        const AuthSessionPtr session = m_sessions->currentSession();
                                        m_settings.username =
                                            (session != nullptr && !session->username.isEmpty())
                                                ? session->username
                                                : username;
                                        (void)saveSettings();
                                        m_displayName = displayName;
                                        updateAuthUi();
                                        fetchLauncherConfig();
                                    });
}

void LauncherWindow::onLogoutClicked()
{
    if (m_launching) {
        QWidget *host = (m_overlay != nullptr && m_overlay->isVisible()) ? m_overlay : this;
        const bool proceed = ConfirmDialog::ask(
            host, tr("Kijelentkezés"),
            tr("A játék fut. A kijelentkezés nem állítja le. Folytatod?"),
            tr("Kijelentkezés"), QString(), 0, m_uiScale);
        if (!proceed)
            return;
    }
    setBusy(true);
    m_sessions->logout([this](bool ok, const QString &error) {
        setBusy(false);
        m_settings.username.clear();
        m_displayName.clear();
        m_admin = false;
        (void)saveSettings();
        if (!ok && !error.isEmpty())
            qWarning() << "Logout failed:" << error;
        showSettings(false);
        updateAuthUi();
    });
}

void LauncherWindow::onDeleteProfileClicked()
{
    const AuthSessionPtr session =
        m_sessions != nullptr ? m_sessions->currentSession() : AuthSessionPtr();
    if (session == nullptr)
        return;
    const QString username = session->username;

    // Design 7.3.4: the modal requires the exact username and arms after 3 s.
    // The backend has no self-service account deletion endpoint (DECISION-016),
    // so this removes the local profile only; the body says so plainly.
    QWidget *host = (m_overlay != nullptr && m_overlay->isVisible()) ? m_overlay : this;
    const bool proceed = ConfirmDialog::ask(
        host, tr("Profil törlése"),
        tr("Csak a helyi adatokat törli %1 profiljából: a mentett "
           "bejelentkezést, a megjegyzett felhasználónevet és a gyorsítótárazott "
           "skineket. A fiók a szerveren megmarad; annak törléséhez a webes "
           "felület vagy egy admin szükséges.")
            .arg(username),
        tr("Törlés"), username, 3000, m_uiScale);
    if (!proceed)
        return;

    removeLocalProfileData();
}

void LauncherWindow::onDeleteLauncherClicked()
{
    QWidget *host = (m_overlay != nullptr && m_overlay->isVisible()) ? m_overlay : this;

    // Step 1: the scope, with no typed guard.
    const bool understood = ConfirmDialog::ask(
        host, tr("Launcher törlése"),
        tr("Ez törli a launcher beállításait, a mentett bejelentkezéseket, a "
           "gyorsítótárazott skineket és a naplófájlt erről a gépről, majd "
           "bezárja a launchert. A program mappáját nem törli."),
        tr("Tovább"), QString(), 0, m_uiScale);
    if (!understood)
        return;

    // Step 2: typed confirmation, armed after 3 s.
    const bool confirmed = ConfirmDialog::ask(
        host, tr("Launcher törlése – megerősítés"),
        tr("Írd be: TÖRLÉS. Ezután a helyi adatok visszaállíthatatlanul törlődnek."),
        tr("Launcher törlése"), QStringLiteral("TÖRLÉS"), 3000, m_uiScale);
    if (!confirmed)
        return;

    removeLauncherData();
}

void LauncherWindow::removeLocalProfileData()
{
    const AuthSessionPtr session =
        m_sessions != nullptr ? m_sessions->currentSession() : AuthSessionPtr();
    const QString username = session != nullptr ? session->username : m_settings.username;

    setBusy(true);
    if (m_sessions != nullptr) {
        // Ends the session (server call best effort) and drops the stored token.
        m_sessions->logout([this](bool, const QString &) {
            setBusy(false);
            updateAuthUi();
        });
    }
    if (!username.isEmpty() && m_tokenStorage != nullptr)
        m_tokenStorage->remove(username);
    QDir(skinSlotDirectory()).removeRecursively();

    m_settings.username.clear();
    m_displayName.clear();
    m_admin = false;
    (void)saveSettings();

    m_skinImage = QImage();
    if (m_skinStage != nullptr)
        m_skinStage->setSkinImage(QImage());
    if (m_skinEditor != nullptr)
        m_skinEditor->setCurrentSkin(QImage());
    m_authView->setRememberedIdentifier(QString());

    showSettings(false);
    updateAuthUi();
    showStatus(tr("A helyi profil törölve."));
}

void LauncherWindow::removeLauncherData()
{
    const QString dataDir = appDataDirectory();
    // Settings and the log are files; tokens and cached skins are directories.
    (void)QFile::remove(m_settingsPath);
    (void)QFile::remove(dataDir + QStringLiteral("/launcher.log"));
    QDir(dataDir + QStringLiteral("/tokens")).removeRecursively();
    QDir(skinSlotDirectory()).removeRecursively();

    qInfo() << "launcher local data removed at the player's request";
    QCoreApplication::quit();
}

void LauncherWindow::onSaveBackendUrl()
{
    if (isLoggedIn()) {
        showStatus(tr("Bejelentkezve a backend URL nem módosítható. Jelentkezz ki előbb."));
        return;
    }
    const QString raw = m_backendUrlEdit->text().trimmed();
    if (raw.isEmpty()) {
        showStatus(tr("Add meg a backend URL-t (pl. https://api.example.com)."));
        return;
    }
    m_authClient->setBackendUrl(raw);
    if (m_authClient->backendUrl().isEmpty()) {
        showStatus(tr("Érvénytelen backend URL. HTTPS kötelező; http:// csak localhost esetén."));
        return;
    }
    m_settings.backendUrl = m_authClient->backendUrl();
    m_backendUrlEdit->setText(m_settings.backendUrl);
    (void)saveSettings();
    showStatus(tr("Backend URL mentve: %1").arg(m_settings.backendUrl));
    updateAuthUi();
    fetchLauncherConfig();
}

void LauncherWindow::onRamSliderChanged(int value)
{
    const int clamped = SystemMemory::clampToAllowed(value, SystemMemory::allowedMaxMb());
    m_settings.maxMemoryMb = clamped;
    m_ramValueLabel->setText(formatMb(clamped));
    (void)saveSettings();
}

void LauncherWindow::onAutoRamClicked()
{
    const int automatic = SystemMemory::clampToAllowed(
        SystemMemory::totalPhysicalMb() - SystemMemory::kReservedMb,
        SystemMemory::allowedMaxMb());
    m_ramSlider->setValue(automatic);
}

void LauncherWindow::onSkinUploadFinished(bool success, const QString &skinId, const QString &error)
{
    if (success)
        showStatus(tr("Skin frissítve (ID: %1)").arg(skinId));
    else
        showStatus(tr("Skin feltöltés sikertelen: %1")
                       .arg(FriendlyError::explain(error.isEmpty()
                                                       ? QStringLiteral("skin upload failed")
                                                       : error)));
}

void LauncherWindow::onNewsClicked()
{
    if (m_authClient == nullptr || m_authClient->backendUrl().isEmpty()) {
        m_news.clear();
        m_newsEmptyText = tr("Előbb add meg a backend URL-t a beállításokban.");
        updateNewsHtml();
        showNewsOverlay(true);
        return;
    }
    // Open the in-app reader immediately with a loading line, instead of
    // blocking the window with a native message box.
    m_news.clear();
    m_newsEmptyText = tr("Hírek betöltése…");
    updateNewsHtml();
    showNewsOverlay(true);

    auto *manager = new QNetworkAccessManager(this);
    QNetworkRequest request(QUrl(m_authClient->backendUrl() + QStringLiteral("/api/v1/news")));
    request.setTransferTimeout(15000);
    QNetworkReply *reply = manager->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, manager]() {
        if (reply->error() == QNetworkReply::NoError) {
            const QJsonDocument doc = QJsonDocument::fromJson(reply->read(512 * 1024));
            QString teaser;
            m_news.clear();
            const QJsonArray items = doc.object().value(QStringLiteral("items")).toArray();
            for (const QJsonValue &value : items) {
                const QJsonObject object = value.toObject();
                NewsEntry entry;
                entry.title = object.value(QStringLiteral("title")).toString().left(200);
                entry.body = object.value(QStringLiteral("body")).toString().left(500);
                // The server may or may not send a timestamp; a missing or
                // unparsable one simply hides the date line.
                const QString published = object.value(QStringLiteral("published_at")).toString();
                entry.published = QDateTime::fromString(published, Qt::ISODate);
                m_news.append(entry);
                if (teaser.isEmpty() && !entry.body.isEmpty()) {
                    // Cut on a word boundary and mark the omission; a hard
                    // left(90) ended mid-word ("eles rends").
                    QString preview = entry.body.left(120).simplified();
                    if (preview.size() < entry.body.simplified().size()) {
                        const int lastSpace = preview.lastIndexOf(QLatin1Char(' '));
                        if (lastSpace > 40)
                            preview.truncate(lastSpace);
                        preview += QChar(0x2026);
                    }
                    teaser = QStringLiteral("%1\n%2").arg(entry.title, preview);
                }
                if (m_news.size() >= 40)
                    break;
            }
            const QString empty = tr("Nincs új hír.");
            // The rail is a teaser only; the whole feed lives in the overlay.
            m_railNewsLabel->setText(teaser.isEmpty() ? empty : teaser);
            m_newsEmptyText = empty;
            updateNewsHtml();
            showNewsOverlay(true);
        } else {
            const QString message =
                tr("Hírek betöltése sikertelen: %1")
                    .arg(FriendlyError::explain(reply->errorString()));
            m_news.clear();
            m_newsEmptyText = message;
            updateNewsHtml();
            showNewsOverlay(true);
            showStatus(message);
        }
        reply->deleteLater();
        manager->deleteLater();
    });
}

void LauncherWindow::onCrashReportClicked()
{
    CrashReportDialog dialog(m_authClient ? m_authClient->backendUrl() : QString(), this);
    // The dialog is a separate top-level window, so it does not inherit the
    // launcher's stylesheet: apply the active palette explicitly.
    QColor accentFill;
    QColor onAccent;
    if (const ServerConfig::Server *server = activeServer()) {
        accentFill = QColor(server->accentFill);
        onAccent = QColor(server->onAccent);
    }
    dialog.setStyleSheet(Theme::styleSheet(
        Theme::paletteWithAccent(m_theme, accentFill, onAccent, nullptr), m_uiScale));
    // The same strings go into the request and into the disclosure above the
    // log, so the dialog cannot describe something other than what it sends.
    const QString machine = QSysInfo::machineHostName();
    const QString os = QSysInfo::prettyProductName();
    dialog.setMachineInfo(machine, os);

    QString crashLog;
    QFile file(appDataDirectory() + QStringLiteral("/crash.log"));
    if (file.open(QIODevice::ReadOnly | QIODevice::Text))
        crashLog = QString::fromUtf8(file.read(8 * 1024 * 1024));
    // The launch log is part of the report; showing it here is what makes the
    // "this is what we send" line true.
    const QString shownLog = m_launchLog.isEmpty()
                                 ? crashLog
                                 : m_launchLog + QLatin1Char('\n') + crashLog;
    dialog.setLogText(shownLog);

    connect(&dialog, &CrashReportDialog::sendRequested, this,
            [this, machine, os](const QString &message, const QString &logs) {
                if (m_sessions == nullptr || !m_sessions->currentSession()
                    || m_authClient->backendUrl().isEmpty()) {
                    showStatus(tr("Hibajelentés küldéséhez jelentkezz be."));
                    return;
                }
                // Send with a token that is valid now: a long launcher session
                // may have outlived the access token stored at login.
                m_sessions->withValidAccessToken(
                    [this, machine, os, message, logs](const QString &accessToken,
                                                       const QString &error) {
                        if (accessToken.isEmpty()) {
                            showStatus(
                                tr("A munkamenet lejárt, jelentkezz be újra: %1").arg(error));
                            return;
                        }
                        auto *manager = m_authClient->networkAccessManager();
                        QNetworkRequest request(
                            QUrl(m_authClient->backendUrl()
                                 + QStringLiteral("/api/v1/crash-reports")));
                        request.setHeader(QNetworkRequest::ContentTypeHeader,
                                          QStringLiteral("application/json"));
                        request.setRawHeader("Authorization", "Bearer " + accessToken.toUtf8());
                        QJsonObject object;
                        object[QStringLiteral("message")] = message.left(4000);
                        object[QStringLiteral("logs")] = logs.left(256 * 1024);
                        object[QStringLiteral("machine")] = machine;
                        object[QStringLiteral("os")] = os;
                        QNetworkReply *reply =
                            manager->post(request, QJsonDocument(object).toJson());
                        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
                            showStatus(reply->error() == QNetworkReply::NoError
                                           ? tr("Hibajelentés elküldve.")
                                           : tr("Hibajelentés küldése sikertelen."));
                            reply->deleteLater();
                        });
                    });
            });
    (void)dialog.exec();
}

void LauncherWindow::onOpenLogClicked()
{
    QMessageBox box(QMessageBox::Information, tr("Indítási napló"),
                    m_launchLog.isEmpty() ? tr("A napló üres.") : m_launchLog,
                    QMessageBox::Ok, this);
    box.setTextFormat(Qt::PlainText);
    (void)box.exec();
}

void LauncherWindow::onOpenAdminClicked()
{
    const QUrl url(m_authClient->backendUrl());
    if (url.isValid())
        QDesktopServices::openUrl(url);
}

void LauncherWindow::showStatus(const QString &message)
{
    // The status bar is gone; the launch column is the one place that already
    // reports progress and errors, so transient feedback lands there.
    if (m_launchStatusLabel != nullptr && !m_launching)
        m_launchStatusLabel->setText(message);
}

void LauncherWindow::setUpdateCheckAvailable(bool available)
{
    m_updateCheckAvailable = available;
}

void LauncherWindow::onCheckUpdateClicked()
{
    if (m_checkUpdateButton == nullptr)
        return;
    if (m_updateCheckPending || m_updateCooldownTimer->isActive())
        return;
    if (!m_updateCheckAvailable) {
        // No signing key in this build: there is no endpoint to ask, so say so
        // instead of spinning forever. No request is made, so no cooldown.
        setUpdateCheckState(tr("Ez a build nem tud frissítést ellenőrizni."),
                            QStringLiteral("error"));
        return;
    }
    m_updateCheckPending = true;
    setUpdateCheckState(tr("Frissítés ellenőrzése…"), QStringLiteral("checking"));
    m_checkUpdateButton->setEnabled(false);
    m_checkUpdateButton->setText(tr("Ellenőrzés…"));
    if (m_updateResultTimeout != nullptr)
        m_updateResultTimeout->start();
    emit updateCheckRequested();
}

void LauncherWindow::setUpdateCheckState(const QString &text, const QString &state)
{
    if (m_updateCheckLabel == nullptr)
        return;
    m_updateCheckLabel->setText(text);
    m_updateCheckLabel->setProperty("state", state);
    m_updateCheckLabel->style()->unpolish(m_updateCheckLabel);
    m_updateCheckLabel->style()->polish(m_updateCheckLabel);
    m_updateCheckLabel->setVisible(!text.isEmpty());
}

void LauncherWindow::startUpdateCooldown()
{
    // A hidden 30 s floor between two manual checks. The button counts down in
    // place, so a click is not silently swallowed.
    if (m_updateCooldownTimer == nullptr)
        return;
    m_updateCooldownSeconds = 30;
    if (m_checkUpdateButton != nullptr) {
        m_checkUpdateButton->setEnabled(false);
        m_checkUpdateButton->setText(tr("Frissítés (%1 s)").arg(m_updateCooldownSeconds));
    }
    m_updateCooldownTimer->start();
}

void LauncherWindow::showUpdateAvailable(const QString &version, const QString &url,
                                        const QString &sha256, bool mandatory)
{
    Q_UNUSED(mandatory);
    const bool newer =
        UpdateChecker::compareVersions(version, QString::fromLatin1(LauncherVersion::kVersion)) > 0;
    if (!newer) {
        if (m_updateCheckPending) {
            m_updateCheckPending = false;
            if (m_updateResultTimeout != nullptr)
                m_updateResultTimeout->stop();
            setUpdateCheckState(tr("A launcher naprakész (%1).").arg(version),
                                QStringLiteral("ok"));
            startUpdateCooldown();
        }
        if (m_launchUpdateCheckPending) {
            m_launchUpdateCheckPending = false;
            if (m_launchUpdateTimeout != nullptr)
                m_launchUpdateTimeout->stop();
            appendLaunchLog(tr("A launcher naprakész, az indítás folytatódik."));
            proceedPlayFlow();
        }
        return;
    }

    showStatus(tr("Új verzió érhető el: %1").arg(version));
    m_updateVersion = version;
    m_updateUrl = url;
    m_updateSha256 = sha256;

    // The startup check runs silently: only a check started from the settings
    // button gets the in-place result and the cooldown.
    if (m_updateCheckPending) {
        m_updateCheckPending = false;
        if (m_updateResultTimeout != nullptr)
            m_updateResultTimeout->stop();
        setUpdateCheckState(tr("Új verzió érhető el: %1").arg(version), QStringLiteral("ok"));
        startUpdateCooldown();
    }

    // A Play-triggered check is a gate: the game must not start before the
    // update is installed. The installer is downloaded automatically and
    // launched with a marker so the new version resumes the Play action.
    if (m_launchUpdateCheckPending) {
        m_launchUpdateCheckPending = false;
        if (m_launchUpdateTimeout != nullptr)
            m_launchUpdateTimeout->stop();
        appendLaunchLog(tr("Új launcher verzió érhető el (%1): a játék helyett a frissítés indul.")
                            .arg(version));
        if (!startUpdateDownload(true)) {
            m_playFlowActive = false;
            setUpdateCheckState(tr("A frissítés nem indítható el."), QStringLiteral("error"));
            showStatus(tr("A frissítés nem indítható el."));
            refreshLaunchUi();
        }
        return;
    }

    // A launch-time or startup check can answer while the game is starting or
    // running: never steal focus from it. The prompt is offered when the game
    // stops (gameStopped) or the launch fails instead.
    if (m_launching || m_gameStarting || m_launchSucceeded || m_playFlowActive) {
        m_updatePromptDeferred = true;
        return;
    }
    promptUpdateInstall();
}

void LauncherWindow::setUpdatePromptAskerForTesting(std::function<bool(const QString &)> asker)
{
    m_updatePromptAsker = std::move(asker);
}

void LauncherWindow::setUpdateDownloadHandlerForTesting(
    std::function<void(const QString &, bool)> handler)
{
    m_updateDownloadHandler = std::move(handler);
}

void LauncherWindow::setGameWindowProbeForTesting(std::function<bool(qint64)> probe)
{
    m_gameWindowProbe = std::move(probe);
}

void LauncherWindow::enterGameWindowWaitForTesting(qint64 pid)
{
    // Mirrors the real path between LaunchTask::succeeded and the window poll.
    m_launching = false;
    m_lastLaunchError.clear();
    beginGameWindowWait(pid);
}

void LauncherWindow::promptUpdateInstall()
{
    if (m_updateVersion.isEmpty() || m_updateUrl.isEmpty() || m_updateSha256.isEmpty()
        || m_updateDownloading)
        return;
    if (m_updatePromptedFor == m_updateVersion)
        return;
    m_updatePromptedFor = m_updateVersion;

    bool install = false;
    if (m_updatePromptAsker) {
        install = m_updatePromptAsker(m_updateVersion);
    } else {
        const auto answer = QMessageBox::question(
            this, tr("Frissítés"),
            tr("Új verzió érhető el: %1.\nSzeretnéd most letölteni és telepíteni?")
                .arg(m_updateVersion),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
        install = answer == QMessageBox::Yes;
    }
    if (install)
        startUpdateDownload();
}

void LauncherWindow::maybeShowDeferredUpdatePrompt()
{
    if (!m_updatePromptDeferred || m_launching || m_gameStarting || m_launchSucceeded
        || m_playFlowActive)
        return;
    m_updatePromptDeferred = false;
    promptUpdateInstall();
}

bool LauncherWindow::startUpdateDownload(bool pendingLaunch)
{
    if (m_updateUrl.isEmpty() || m_updateSha256.isEmpty() || m_updateDownloading)
        return false;
    if (m_updateDownloadHandler) {
        m_updateDownloadHandler(m_updateVersion, pendingLaunch);
        return true;
    }
    if (m_updateDownloader == nullptr) {
        m_updateDownloader = new DownloadAsset(this);
        connect(m_updateDownloader, &DownloadAsset::finished, this,
                [this](const QString &localPath) {
                    m_updateDownloading = false;
                    const bool pendingLaunch = m_updateDownloadPendingLaunch;
                    setUpdateCheckState(tr("A frissítő letöltve, a telepítő indul…"),
                                        QStringLiteral("ok"));
                    // Remember the pending Play before the installer takes over;
                    // the relaunched launcher consumes this marker once.
                    if (pendingLaunch && !writePendingLaunchMarker(m_updateVersion)) {
                        qWarning() << "could not write the pending launch marker";
                    }
                    if (!QProcess::startDetached(localPath, QStringList())) {
                        if (pendingLaunch) {
                            (void)QFile::remove(pendingLaunchMarkerPath());
                            m_playFlowActive = false;
                        }
                        setUpdateCheckState(tr("A telepítő indítása nem sikerült."),
                                            QStringLiteral("error"));
                        showStatus(tr("A telepítő indítása nem sikerült."));
                        refreshLaunchUi();
                        return;
                    }
                    QApplication::quit();
                });
        connect(m_updateDownloader, &DownloadAsset::failed, this,
                [this](const QString &reason) {
                    m_updateDownloading = false;
                    const bool pendingLaunch = m_updateDownloadPendingLaunch;
                    qWarning() << "update download failed:" << reason;
                    setUpdateCheckState(tr("A frissítés letöltése nem sikerült."),
                                        QStringLiteral("error"));
                    showStatus(tr("A frissítés letöltése nem sikerült. A launcher használható."));
                    if (pendingLaunch) {
                        m_playFlowActive = false;
                        (void)QFile::remove(pendingLaunchMarkerPath());
                        refreshLaunchUi();
                    }
                });
        connect(m_updateDownloader, &DownloadAsset::progress, this, [this](qreal percent) {
            setUpdateCheckState(tr("Frissítés letöltése… %1%").arg(qRound(percent)),
                                QStringLiteral("checking"));
        });
    }
    const QString tmpDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    const QString target = QDir(tmpDir).filePath(
        QStringLiteral("BareLauncher-%1-setup.exe").arg(m_updateVersion));
    m_updateDownloading = true;
    m_updateDownloadPendingLaunch = pendingLaunch;
    setUpdateCheckState(tr("Frissítés letöltése…"), QStringLiteral("checking"));
    showStatus(tr("Frissítés letöltése…"));
    m_updateDownloader->setMaxRetries(1);
    m_updateDownloader->start(QUrl(m_updateUrl), target, m_updateSha256);
    return true;
}

void LauncherWindow::proceedPlayFlow()
{
    if (!m_playFlowActive)
        return;
    m_playFlowActive = false;
    m_launchUpdateCheckPending = false;
    if (m_launchUpdateTimeout != nullptr)
        m_launchUpdateTimeout->stop();

    const AuthSessionPtr session = m_sessions ? m_sessions->currentSession() : AuthSessionPtr();
    if (session == nullptr) {
        showLaunchFailure(tr("Nincs bejelentkezve."));
        refreshLaunchUi();
        return;
    }
    BaseInstance *instance = selectedInstance();
    if (instance == nullptr) {
        showLaunchFailure(tr("Nincs kiválasztott szerver."));
        refreshLaunchUi();
        return;
    }
    auto *minecraft = qobject_cast<MinecraftInstance *>(instance);
    if (minecraft == nullptr || !minecraft->isPrepared()) {
        startLaunch(session);
        return;
    }
    if (m_launching || m_gameStarting || m_launchSucceeded)
        return;

    // Always verify the server's protected files against a fresh manifest
    // before starting the game, so a change published while the launcher was
    // open (a new mod, for example) reaches the client on the next Play.
    const QString serverId = instance->id();
    if (m_contentSync != nullptr && m_contentSync->isRunning()
        && m_contentSyncingServer == serverId) {
        m_contentSyncBeforeLaunch = true;
        refreshLaunchUi();
        return;
    }
    m_contentSyncBeforeLaunch = true;
    if (!startContentSync(serverId)) {
        m_contentSyncBeforeLaunch = false;
        startLaunch(session);
        return;
    }
    refreshLaunchUi();
}

void LauncherWindow::launchAfterContentSync()
{
    if (!m_contentSyncBeforeLaunch)
        return;
    m_contentSyncBeforeLaunch = false;
    const AuthSessionPtr session = m_sessions ? m_sessions->currentSession() : AuthSessionPtr();
    if (session == nullptr) {
        showLaunchFailure(tr("Nincs bejelentkezve."));
        refreshLaunchUi();
        return;
    }
    if (selectedInstance() == nullptr) {
        showLaunchFailure(tr("Nincs kiválasztott szerver."));
        refreshLaunchUi();
        return;
    }
    startLaunch(session);
}

QString LauncherWindow::pendingLaunchMarkerPath() const
{
    return QFileInfo(m_settingsPath).dir().filePath(QStringLiteral("pending-launch.json"));
}

bool LauncherWindow::writePendingLaunchMarker(const QString &version)
{
    const QString path = pendingLaunchMarkerPath();
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return false;
    QJsonObject object;
    object.insert(QStringLiteral("version"), version);
    object.insert(QStringLiteral("createdAt"),
                  static_cast<double>(QDateTime::currentMSecsSinceEpoch()));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    const QByteArray payload = QJsonDocument(object).toJson(QJsonDocument::Compact);
    return file.write(payload) == payload.size() && file.flush();
}

void LauncherWindow::readPendingLaunchMarker()
{
    const QString path = pendingLaunchMarkerPath();
    if (!QFile::exists(path))
        return;
    QFile file(path);
    QByteArray payload;
    if (file.open(QIODevice::ReadOnly))
        payload = file.readAll();
    file.close();
    // The marker is single-use regardless of whether it validates.
    (void)QFile::remove(path);

    const QJsonDocument document = QJsonDocument::fromJson(payload);
    if (!document.isObject())
        return;
    const QJsonObject object = document.object();
    const QString version = object.value(QStringLiteral("version")).toString();
    const qint64 createdAt = static_cast<qint64>(object.value(QStringLiteral("createdAt")).toDouble());
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    constexpr qint64 kMaxAgeMs = 30 * 60 * 1000;
    if (version != QLatin1String(LauncherVersion::kVersion))
        return;
    if (createdAt <= 0 || now - createdAt > kMaxAgeMs || createdAt - now > 5 * 60 * 1000)
        return;
    m_autoPlayPending = true;
    appendLaunchLog(tr("Az előző frissítés után indított játék folytatása előkészítve."));
    refreshLaunchUi();
}

void LauncherWindow::maybeRunPendingLaunch()
{
    if (!m_autoPlayPending)
        return;
    if (currentScreen() != Screen::Hub || isUpdateRequired() || m_offline || !isLoggedIn())
        return;
    if (m_launching || m_gameStarting || m_launchSucceeded || m_playFlowActive
        || m_launchUpdateCheckPending || m_updateDownloading)
        return;
    BaseInstance *instance = selectedInstance();
    auto *minecraft = qobject_cast<MinecraftInstance *>(instance);
    if (instance == nullptr || minecraft == nullptr || !minecraft->isPrepared())
        return;
    if (effectiveJavaPath(instance).isEmpty())
        return;
    m_autoPlayPending = false;
    appendLaunchLog(tr("A frissítés után a játék automatikusan indul."));
    onPlayClicked();
}

void LauncherWindow::showUpdateCheckFailed(const QString &reason)
{
    showStatus(tr("A frissítés-ellenőrzés nem sikerült. A launcher használható."));
    qWarning() << "update check failed:" << reason;
    if (m_updateCheckPending) {
        m_updateCheckPending = false;
        if (m_updateResultTimeout != nullptr)
            m_updateResultTimeout->stop();
        setUpdateCheckState(tr("A frissítés-ellenőrzés nem sikerült."), QStringLiteral("error"));
        startUpdateCooldown();
    }
    if (m_launchUpdateCheckPending) {
        // Fail open: a broken update endpoint must not lock the player out.
        m_launchUpdateCheckPending = false;
        if (m_launchUpdateTimeout != nullptr)
            m_launchUpdateTimeout->stop();
        appendLaunchLog(tr("A frissítés-ellenőrzés nem sikerült, az indítás folytatódik."));
        proceedPlayFlow();
    }
}

void LauncherWindow::populateServerMenu()
{
    m_serverMenu->clear();
    if (m_configLoaded && !m_servers.isEmpty()) {
        for (int i = 0; i < m_servers.size(); ++i) {
            QAction *action = m_serverMenu->addAction(m_servers.at(i).displayName);
            action->setCheckable(true);
            action->setChecked(i == m_activeServer);
            connect(action, &QAction::triggered, this, [this, i]() { selectServer(i); });
        }
        return;
    }
    if (m_instanceList == nullptr)
        return;
    for (int i = 0; i < m_instanceList->count(); ++i) {
        BaseInstance *instance = m_instanceList->at(i);
        QAction *action = m_serverMenu->addAction(instance->name());
        action->setCheckable(true);
        action->setChecked(i == m_selectedInstance);
        connect(action, &QAction::triggered, this, [this, i]() {
            m_selectedInstance = i;
            m_lastLaunchError.clear();
            refreshHub();
        });
    }
}

void LauncherWindow::refreshHub()
{
    const BaseInstance *instance = selectedInstance();
    const ServerConfig::Server *server = activeServer();

    if (server != nullptr) {
        m_bannerLabel->setText(server->displayName);
        m_serverButton->setText(server->displayName);
        m_serverButton->setVisible(m_servers.size() > 1);
        m_serverButton->setToolTip(tr("Szerver választása"));
        // The brand lockup already carries the name; the old "name · id"
        // detail line would only repeat it.
        m_serverDetailLabel->hide();
    } else {
        m_bannerLabel->setText(instance != nullptr ? instance->name() : tr("SzetfagyunkSMP"));
        const int count = m_instanceList != nullptr ? m_instanceList->count() : 0;
        m_serverButton->setVisible(count > 1);
        if (instance != nullptr) {
            m_serverButton->setText(instance->name());
            m_serverButton->setToolTip(QString());
            m_serverDetailLabel->hide();
        } else {
            m_serverButton->setText(tr("Nincs szerver"));
            m_serverButton->setToolTip(QString());
            m_serverDetailLabel->setText(
                tr("Nincs játék példány. Hozz létre egyet az instances mappában."));
            m_serverDetailLabel->show();
        }
    }

    // The label is server data, the launch state machine stays local.
    if (m_playButton != nullptr) {
        m_playButton->setText(server != nullptr && !server->playButton.label.isEmpty()
                                  ? server->playButton.label
                                  : tr("JÁTÉK INDÍTÁSA"));
    }

    refreshJavaStatus();
    refreshServerStatus();
    refreshLaunchUi();
    applyUpdateGate();
    applyTier();
    syncHubOverlays();
    updateServerSettingsCard();
}

void LauncherWindow::refreshServerStatus()
{
    if (m_serverStatus == nullptr)
        return;
    const ServerConfig::Server *server = activeServer();
    // Only poll while the hub (the rail's home) is on screen and not offline.
    const bool onHub = currentScreen() == Screen::Hub && !m_offline;
    const QString address = (onHub && server != nullptr) ? server->address : QString();
    // A test-injected address (offscreen tests stay on the auth screen, where
    // the hub-driven refresh would otherwise clear it) is left alone.
    if (m_serverStatusForcedForTesting)
        return;
    const QString previous = m_serverStatus->address();
    m_serverStatus->setAddress(address, kServerStatusPollMs);
    if (address.isEmpty())
        updateRailStatus(ServerStatus::Result{});
    else if (previous == address)
        m_serverStatus->refreshNow(); // same target: setAddress alone would not re-query
}

void LauncherWindow::updateRailStatus(const ServerStatus::Result &result)
{
    if (m_railStatusLabel == nullptr)
        return;
    const QString address = m_serverStatus != nullptr ? m_serverStatus->address() : QString();
    QString text = tr("Nem érhető el");
    QString state = QStringLiteral("idle");
    QString tooltip;
    if (!address.isEmpty() && result.online) {
        text = result.maxPlayers > 0
                   ? tr("Online · %1/%2 játékos").arg(result.players).arg(result.maxPlayers)
                   : tr("Online · %1 játékos").arg(result.players);
        state = QStringLiteral("online");
        tooltip = address;
        if (!result.versionName.isEmpty())
            tooltip += QStringLiteral(" · ") + result.versionName;
    } else if (!address.isEmpty()) {
        text = tr("Offline");
        state = QStringLiteral("offline");
        tooltip = address;
    }
    m_railStatusLabel->setText(text);
    m_railStatusLabel->setToolTip(tooltip);
    if (m_railStatusLabel->property("state").toString() != state) {
        m_railStatusLabel->setProperty("state", state);
        m_railStatusLabel->style()->unpolish(m_railStatusLabel);
        m_railStatusLabel->style()->polish(m_railStatusLabel);
    }
}

void LauncherWindow::setServerStatusAddressForTesting(const QString &address, int pollIntervalMs)
{
    if (m_serverStatus == nullptr)
        return;
    m_serverStatusForcedForTesting = true;
    m_serverStatus->setAddress(address, pollIntervalMs);
    if (!address.trimmed().isEmpty())
        m_serverStatus->refreshNow();
}

const ServerConfig::Server *LauncherWindow::activeServer() const
{
    if (!m_configLoaded || m_activeServer < 0 || m_activeServer >= m_servers.size())
        return nullptr;
    return &m_servers.at(m_activeServer);
}

void LauncherWindow::fetchLauncherConfig()
{
    if (m_assetManager == nullptr || m_authClient == nullptr
        || m_authClient->backendUrl().isEmpty()) {
        updateServerSettingsCard();
        return;
    }

    // Unauthenticated by design: the config carries public server identity, no
    // token, password or internal URL.
    QNetworkRequest request(
        QUrl(m_authClient->backendUrl() + QStringLiteral("/api/v1/launcher/config")));
    request.setTransferTimeout(10000);
    QNetworkReply *reply = m_assetManager->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const bool ok = reply->error() == QNetworkReply::NoError;
        const QString errorText = reply->errorString();
        const QByteArray payload = ok ? reply->read(512 * 1024) : QByteArray();
        reply->deleteLater();
        if (ok) {
            applyLauncherConfig(payload, true);
        } else {
            // Keep the last good config; the settings card explains the state.
            m_configFailed = true;
            qWarning() << "launcher config fetch failed:" << errorText;
        }
        updateServerSettingsCard();
    });
}

void LauncherWindow::applyLauncherConfig(const QByteArray &payload, bool loadAssets)
{
    const ServerConfig::ParseResult parsed =
        ServerConfig::parse(payload, QString::fromLatin1(LauncherVersion::kVersion));
    if (parsed.servers.isEmpty()) {
        // Never erase a working hub because one refresh was broken.
        m_configFailed = true;
        updateServerSettingsCard();
        return;
    }

    m_servers = parsed.servers;
    m_configLoaded = true;
    m_configFailed = false;

    int index = 0;
    if (!m_settings.serverId.isEmpty()) {
        for (int i = 0; i < m_servers.size(); ++i) {
            if (m_servers.at(i).id == m_settings.serverId) {
                index = i;
                break;
            }
        }
    }
    m_activeServer = index;

    // Store the resolved choice, so a vanished id does not keep a stale value.
    if (m_settings.serverId != m_servers.at(index).id) {
        m_settings.serverId = m_servers.at(index).id;
        (void)saveSettings();
    }

    // The instance list stays the launch source; when an instance carries the
    // same id as the chosen server, keep the two in sync for the player.
    m_selectedInstance = -1;
    if (m_instanceList != nullptr) {
        for (int i = 0; i < m_instanceList->count(); ++i) {
            if (m_instanceList->at(i)->id() == m_servers.at(index).id) {
                m_selectedInstance = i;
                break;
            }
        }
    }

    applyServerIdentity(loadAssets);
    applyTheme();
    ensureServerInstance(m_servers.at(index));
}

void LauncherWindow::applyServerIdentity(bool loadAssets)
{
    const ServerConfig::Server *server = activeServer();
    if (server == nullptr) {
        ++m_bannerGeneration;
        m_bannerSource = QImage();
        m_bannerImageLabel->clear();
        m_bannerImageLabel->hide();
        if (m_backdrop != nullptr) {
            m_backdrop->setBackground(QString(), QString(), m_theme);
            m_backdrop->setBlur(16);
            m_backdrop->setScrimPercent(72);
            m_backdrop->setVignette(false);
        }
        rebuildExtraButtons();
        updateServerSettingsCard();
        return;
    }

    ++m_bannerGeneration;
    m_bannerSource = QImage();
    m_bannerImageLabel->clear();
    m_bannerImageLabel->hide();
    if (loadAssets && !server->bannerUrl.isEmpty())
        loadBanner(server->bannerUrl);

    if (m_backdrop != nullptr) {
        m_backdrop->setBackground(loadAssets ? server->background.light : QString(),
                                  loadAssets ? server->background.dark : QString(), m_theme);
        m_backdrop->setBlur(server->background.blur);
        m_backdrop->setScrimPercent(server->background.scrim);
        m_backdrop->setVignette(server->background.vignette);
    }

    rebuildExtraButtons();
    updateServerSettingsCard();
}

void LauncherWindow::selectServer(int index)
{
    if (index < 0 || index >= m_servers.size())
        return;
    m_activeServer = index;
    m_settings.serverId = m_servers.at(index).id;
    (void)saveSettings();

    m_selectedInstance = -1;
    if (m_instanceList != nullptr) {
        for (int i = 0; i < m_instanceList->count(); ++i) {
            if (m_instanceList->at(i)->id() == m_settings.serverId) {
                m_selectedInstance = i;
                break;
            }
        }
    }

    m_lastLaunchError.clear();
    m_provisioningError.clear();
    m_javaProvisioningError.clear();
    m_contentError.clear();
    applyServerIdentity(true);
    applyTheme();
    refreshHub();
    ensureServerInstance(m_servers.at(index));
}

void LauncherWindow::loadBanner(const QString &url)
{
    if (m_assetManager == nullptr || url.isEmpty())
        return;
    const quint64 generation = m_bannerGeneration;
    QNetworkRequest request{QUrl(url)};
    request.setTransferTimeout(10000);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                         QNetworkRequest::PreferCache);
    QNetworkReply *reply = m_assetManager->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation]() {
        reply->deleteLater();
        if (generation != m_bannerGeneration)
            return;
        QImage image;
        if (reply->error() == QNetworkReply::NoError) {
            const QByteArray data = reply->read(4 * 1024 * 1024);
            if (!data.isEmpty())
                image.loadFromData(data);
        }
        // No banner is not an error: the text fallback already shows.
        if (image.isNull())
            return;
        m_bannerSource = image;
        updateBannerPixmap();
    });
}

void LauncherWindow::updateBannerPixmap()
{
    if (m_bannerImageLabel == nullptr)
        return;
    if (m_bannerSource.isNull()) {
        m_bannerImageLabel->hide();
        return;
    }

    const int height = m_tier == Tier::Compact ? 40 : (m_tier == Tier::Wide ? 56 : 48);
    QImage scaled = m_bannerSource.scaledToHeight(height, Qt::SmoothTransformation);
    if (scaled.isNull()) {
        m_bannerImageLabel->hide();
        return;
    }
    // Too wide banners are cropped on the right edge, never stretched.
    const int width = qMin(scaled.width(), 320);
    scaled = scaled.copy(0, 0, width, scaled.height());
    m_bannerImageLabel->setPixmap(QPixmap::fromImage(scaled));
    m_bannerImageLabel->setFixedSize(width, height);
    m_bannerImageLabel->show();
}

void LauncherWindow::updateBrandLogo()
{
    if (m_brandLogoLabel == nullptr || m_bannerLabel == nullptr)
        return;
    // The hub top-left slot is the server's header, not the launcher brand:
    // keep showing the SzetfagyunkSMP horizontal lockup.
    const QString path = m_theme == Theme::Mode::Light
                             ? QStringLiteral(":/branding/logo-horizontal-light.png")
                             : QStringLiteral(":/branding/logo-horizontal-dark.png");
    const QPixmap source(path);
    if (source.isNull()) {
        // Missing artwork must never leave an empty brand slot: keep the
        // server-name text fallback visible.
        m_brandLogoLabel->clear();
        m_brandLogoLabel->hide();
        if (m_bannerSource.isNull())
            m_bannerLabel->show();
        return;
    }
    // Height follows the tier and the damped UI scale, like the rest of the
    // hub; the width keeps the kit's aspect ratio (never stretched).
    const qreal baseHeight = m_tier == Tier::Compact ? 40.0
                             : (m_tier == Tier::Wide ? 56.0 : 48.0);
    const qreal dpr = devicePixelRatioF() > 0.0 ? devicePixelRatioF() : 1.0;
    const int logicalHeight = qMax(1, qRound(baseHeight * m_uiScale));
    const int physicalHeight = qMax(1, qRound(logicalHeight * dpr));
    QPixmap scaled = source.scaledToHeight(physicalHeight, Qt::SmoothTransformation);
    if (scaled.isNull()) {
        m_brandLogoLabel->clear();
        m_brandLogoLabel->hide();
        if (m_bannerSource.isNull())
            m_bannerLabel->show();
        return;
    }
    const int logicalWidth = qMax(1, qRound(scaled.width() / dpr));
    scaled.setDevicePixelRatio(dpr);
    m_brandLogoLabel->setPixmap(scaled);
    m_brandLogoLabel->setFixedSize(logicalWidth, logicalHeight);
    m_brandLogoLabel->show();
    // The lockup already carries the name; the text banner is only the
    // fallback when the embedded artwork is unavailable.
    m_bannerLabel->hide();
}

void LauncherWindow::rebuildExtraButtons()
{
    if (m_extraButtonsRow == nullptr)
        return;
    auto *layout = qobject_cast<QHBoxLayout *>(m_extraButtonsRow->layout());
    if (layout == nullptr)
        return;

    m_linkDots.clear();
    while (QLayoutItem *item = layout->takeAt(0)) {
        if (QWidget *widget = item->widget())
            widget->deleteLater();
        delete item;
    }

    const ServerConfig::Server *server = activeServer();
    QList<ServerConfig::Link> safeLinks;
    if (server != nullptr) {
        for (const ServerConfig::Link &link : server->links) {
            if (ServerConfig::isSafeUrl(link.url))
                safeLinks.append(link);
        }
    }
    if (safeLinks.isEmpty()) {
        m_extraButtonsRow->hide();
        return;
    }

    const auto addButton = [this, layout](const ServerConfig::Link &link) {
        auto *button = new QPushButton(link.label, m_extraButtonsRow);
        button->setObjectName(QStringLiteral("hubExtraButton"));
        button->setProperty("hubLink", true);
        button->setProperty("linkLabel", link.label);
        button->setToolTip(link.label);
        button->setAccessibleName(link.label);
        button->setCursor(Qt::PointingHandCursor);
        button->setFixedHeight(36);
        const QString url = link.url;
        connect(button, &QPushButton::clicked, this,
                [url]() { (void)QDesktopServices::openUrl(QUrl(url)); });
        layout->addWidget(button);
        if (link.isNew) {
            auto *dot = new QWidget(button);
            dot->setObjectName(QStringLiteral("linkNewDot"));
            dot->setFixedSize(6, 6);
            dot->setAttribute(Qt::WA_TransparentForMouseEvents);
            dot->show();
            m_linkDots.append(qMakePair(static_cast<QWidget *>(button), dot));
        }
    };

    // At most four links fit next to the settings button; the rest live behind
    // a "…" menu (design 7.2.3). This is a visual limit, not a data limit.
    const int inlineCount = qMin(4, safeLinks.size());
    for (int i = 0; i < inlineCount; ++i)
        addButton(safeLinks.at(i));

    if (safeLinks.size() > inlineCount) {
        auto *more = new QPushButton(QStringLiteral("…"), m_extraButtonsRow);
        more->setObjectName(QStringLiteral("hubExtraButton"));
        more->setToolTip(tr("További linkek"));
        more->setAccessibleName(tr("További linkek"));
        more->setCursor(Qt::PointingHandCursor);
        more->setFixedHeight(36);
        auto *menu = new QMenu(more);
        for (int i = inlineCount; i < safeLinks.size(); ++i) {
            const ServerConfig::Link &link = safeLinks.at(i);
            QAction *action = menu->addAction(link.isNew ? tr("%1 · új").arg(link.label)
                                                          : link.label);
            const QString url = link.url;
            connect(action, &QAction::triggered, this,
                    [url]() { (void)QDesktopServices::openUrl(QUrl(url)); });
        }
        more->setMenu(menu);
        layout->addWidget(more);
    }

    m_extraButtonsRow->show();
    layout->activate();
    applyTier();
    positionNewDots();
}

void LauncherWindow::positionNewDots()
{
    for (const auto &pair : m_linkDots) {
        QWidget *button = pair.first;
        QWidget *dot = pair.second;
        dot->move(qMax(0, button->width() - 9), 3);
        dot->raise();
    }
}

void LauncherWindow::updateServerSettingsCard()
{
    if (m_serverSettingsLabel == nullptr)
        return;

    const bool hasBackend = m_authClient != nullptr && !m_authClient->backendUrl().isEmpty();
    const ServerConfig::Server *server = activeServer();

    if (server != nullptr) {
        m_serverSettingsLabel->setText(tr("Aktív szerver: %1").arg(server->displayName));
        m_serverConfigLabel->setText(tr("Azonosító: %1").arg(server->id));
        QStringList links;
        for (const ServerConfig::Link &link : server->links) {
            if (ServerConfig::isSafeUrl(link.url))
                links.append(link.label);
        }
        m_serverLinksLabel->setText(links.isEmpty()
                                        ? tr("A szerver nem adott extra linket.")
                                        : tr("Linkek: %1").arg(links.join(QStringLiteral(", "))));
    } else {
        m_serverSettingsLabel->setText(
            hasBackend
                ? (m_configFailed ? tr("A szerver konfiguráció nem érhető el.")
                                  : tr("A szerver konfiguráció betöltése folyamatban…"))
                : tr("Nincs szerver konfiguráció. A szerverlista a backendről érkezik."));
        m_serverConfigLabel->clear();
        m_serverLinksLabel->clear();
    }

    if (m_backgroundErrorLabel != nullptr) {
        const bool failed =
            m_backdrop != nullptr && !m_backdrop->lastError().isEmpty();
        m_backgroundErrorLabel->setVisible(failed);
    }
}

void LauncherWindow::applyUpdateGate()
{
    if (m_updateGate == nullptr || m_hub == nullptr)
        return;
    const bool required = isUpdateRequired();
    if (required) {
        const ServerConfig::Server *server = activeServer();
        if (server != nullptr && m_updateGateBody != nullptr) {
            m_updateGateBody->setText(
                tr("A(z) %1 szerver legalább %2 verziójú launchert vár. "
                   "A futó verzió: %3.")
                    .arg(server->displayName, server->minLauncherVersion,
                         QString::fromLatin1(LauncherVersion::kVersion)));
        }
        m_updateGate->setGeometry(m_hub->rect());
        m_updateGate->show();
        m_updateGate->raise();
    } else {
        m_updateGate->hide();
    }
    if (m_playButton != nullptr)
        m_playButton->setVisible(!required);
}

void LauncherWindow::syncHubOverlays()
{
    if (m_hub == nullptr)
        return;
    const QRect area = m_hub->rect();
    if (m_backdrop != nullptr) {
        m_backdrop->setGeometry(area);
        m_backdrop->lower();
    }
    if (m_updateGate != nullptr && m_updateGate->isVisible())
        m_updateGate->setGeometry(area);
    if (m_extraButtonsRow != nullptr && m_extraButtonsRow->isVisible())
        positionNewDots();
}

bool LauncherWindow::isUpdateRequired() const
{
    const ServerConfig::Server *server = activeServer();
    if (server == nullptr)
        return false;
    return ServerConfig::requiresUpdate(*server,
                                        QString::fromLatin1(LauncherVersion::kVersion));
}

void LauncherWindow::applyLauncherConfigForTesting(const QByteArray &payload)
{
    // No asset downloads: the offscreen tests stay deterministic and offline.
    applyLauncherConfig(payload, false);
}

int LauncherWindow::activeJavaMajor() const
{
    const ServerConfig::Server *server = activeServer();
    return server != nullptr && server->javaMajor > 0 ? server->javaMajor : 25;
}

QString LauncherWindow::activeMinecraftVersion() const
{
    const ServerConfig::Server *server = activeServer();
    return server != nullptr && !server->minecraftVersion.isEmpty()
               ? server->minecraftVersion
               : QStringLiteral("1.20.1");
}

QString LauncherWindow::activeFabricLoaderVersion() const
{
    const ServerConfig::Server *server = activeServer();
    return server != nullptr && !server->fabricLoaderVersion.isEmpty()
               ? server->fabricLoaderVersion
               : QStringLiteral("0.20.1");
}

QString LauncherWindow::effectiveJavaPath(const BaseInstance *instance) const
{
    if (instance != nullptr) {
        if (JavaProvisioner::isProvisioned(instance->instanceRoot(), activeJavaMajor()))
            return JavaProvisioner::javaExecutable(
                JavaProvisioner::runtimeRoot(instance->instanceRoot()));
        if (const auto *minecraft = qobject_cast<const MinecraftInstance *>(instance)) {
            if (!minecraft->javaPath().isEmpty() && QFileInfo::exists(minecraft->javaPath()))
                return minecraft->javaPath();
        }
    }
    if (!m_javaResolved) {
        m_javaPath = m_javaResolver ? m_javaResolver() : QString();
        m_javaResolved = true;
    }
    return m_javaPath;
}

void LauncherWindow::refreshJavaStatus()
{
    if (m_javaStatusLabel == nullptr)
        return;
    const BaseInstance *instance = selectedInstance();
    const QString javaExe = effectiveJavaPath(instance);
    const bool javaProvisioning =
        m_javaProvisioner != nullptr && m_javaProvisioner->isRunning()
        && instance != nullptr && instance->instanceRoot() == m_javaProvisioningRoot;
    // Principle 4.2: the player does not see technical detail on the hub, so
    // the readiness line stays short and the full path lives in the tooltip.
    if (javaProvisioning && javaExe.isEmpty()) {
        m_javaStatusLabel->setText(tr("Java %1 előkészítése…").arg(activeJavaMajor()));
        m_javaStatusLabel->setToolTip(QString());
        return;
    }
    m_javaStatusLabel->setText(javaExe.isEmpty()
                                   ? tr("Nem található Java %1 vagy újabb.").arg(activeJavaMajor())
                                   : tr("Java %1 kész.").arg(activeJavaMajor()));
    m_javaStatusLabel->setToolTip(javaExe.isEmpty()
                                      ? QString()
                                      : QDir::toNativeSeparators(javaExe));
}

void LauncherWindow::ensureServerInstance(const ServerConfig::Server &server)
{
    if (m_instanceList == nullptr || server.id.isEmpty())
        return;

    // An instance may already exist for this server (previous session, or the
    // list was loaded before the config arrived).
    for (int i = 0; i < m_instanceList->count(); ++i) {
        if (m_instanceList->at(i)->id() != server.id)
            continue;
        m_selectedInstance = i;
        BaseInstance *existing = m_instanceList->at(i);
        auto *minecraft = qobject_cast<MinecraftInstance *>(existing);
        if (minecraft != nullptr && !minecraft->isPrepared())
            startProvisioning(server.id);
        startContentSync(server.id);
        startJavaProvisioning(existing);
        refreshJavaStatus();
        refreshLaunchUi();
        return;
    }

    ServerInstance::Spec spec;
    spec.serverId = server.id;
    spec.displayName = server.displayName;
    // The backend's launcher config carries the versions this server runs.
    spec.minecraftVersion = activeMinecraftVersion();
    spec.fabricLoaderVersion = activeFabricLoaderVersion();

    const ServerInstance::CreateResult created =
        ServerInstance::ensure(m_instanceList->instancesDir(), spec);
    if (!created.ok) {
        m_provisioningError = created.error;
        appendLaunchLog(tr("A játékpéldány létrehozása nem sikerült: %1").arg(created.error));
        refreshLaunchUi();
        return;
    }

    InstanceMetadata meta;
    meta.id = server.id;
    meta.name = server.displayName.isEmpty() ? server.id : server.displayName;
    meta.type = QStringLiteral("MinecraftInstance");
    meta.traits = QStringList{QStringLiteral("minecraft"), QStringLiteral("fabric"),
                              QStringLiteral("modloader")};
    BaseInstance *instance = m_instanceList->createInstance(meta, created.root);
    if (instance == nullptr) {
        m_provisioningError = tr("A játékpéldány nem vehető fel a listára.");
        appendLaunchLog(m_provisioningError);
        refreshLaunchUi();
        return;
    }

    m_selectedInstance = m_instanceList->count() - 1;
    appendLaunchLog(tr("Játékpéldány létrehozva: %1").arg(instance->name()));
    refreshHub();
    startProvisioning(server.id);
    startContentSync(server.id);
    startJavaProvisioning(instance);
    refreshLaunchUi();
}

void LauncherWindow::startJavaProvisioning(const BaseInstance *instance)
{
    if (instance == nullptr || m_offline)
        return;
    const QString root = instance->instanceRoot();
    if (root.isEmpty())
        return;
    const int javaMajor = activeJavaMajor();
    if (JavaProvisioner::isProvisioned(root, javaMajor)) {
        m_javaProvisioningError.clear();
        persistJavaPath(const_cast<BaseInstance *>(instance),
                        JavaProvisioner::javaExecutable(JavaProvisioner::runtimeRoot(root)));
        refreshJavaStatus();
        refreshLaunchUi();
        return;
    }

    if (m_javaProvisioner == nullptr) {
        m_javaProvisioner = new JavaProvisioner(m_assetManager, this);
        connect(m_javaProvisioner, &JavaProvisioner::progress, this,
                [this](const QString &instRoot, const QString &message) {
                    if (instRoot == m_javaProvisioningRoot) {
                        appendLaunchLog(message);
                        refreshJavaStatus();
                        refreshLaunchUi();
                    }
                });
        connect(m_javaProvisioner, &JavaProvisioner::finished, this,
                [this](const QString &instRoot, const QString &javaExe) {
                    if (instRoot == m_javaProvisioningRoot)
                        m_javaProvisioningError.clear();
                    if (m_instanceList != nullptr) {
                        for (int i = 0; i < m_instanceList->count(); ++i) {
                            BaseInstance *item = m_instanceList->at(i);
                            if (item->instanceRoot() == instRoot) {
                                persistJavaPath(item, javaExe);
                                break;
                            }
                        }
                    }
                    refreshJavaStatus();
                    refreshLaunchUi();
                });
        connect(m_javaProvisioner, &JavaProvisioner::failed, this,
                [this](const QString &instRoot, const QString &reason) {
                    if (instRoot == m_javaProvisioningRoot)
                        m_javaProvisioningError = reason;
                    appendLaunchLog(tr("A Java futtatókörnyezet előkészítése nem sikerült: %1")
                                        .arg(reason));
                    refreshJavaStatus();
                    refreshLaunchUi();
                });
    }

    if (m_javaProvisioner->isRunning()) {
        if (m_javaProvisioner->instanceRoot() == root)
            return;
        m_javaProvisioner->cancel();
    }

    m_javaProvisioningRoot = root;
    m_javaProvisioningError.clear();

    JavaProvisioner::Request request;
    request.instanceRoot = root;
    request.javaMajor = javaMajor;
    m_javaProvisioner->start(request);
    refreshJavaStatus();
    refreshLaunchUi();
}

void LauncherWindow::startProvisioning(const QString &serverId)
{
    if (m_instanceList == nullptr)
        return;
    BaseInstance *instance = m_instanceList->getInstanceById(serverId);
    if (instance == nullptr)
        return;

    if (m_provisioner == nullptr) {
        m_provisioner = new InstanceProvisioner(m_assetManager, this);
        connect(m_provisioner, &InstanceProvisioner::progress, this,
                [this](const QString &, const QString &message) {
                    appendLaunchLog(message);
                    refreshLaunchUi();
                });
        connect(m_provisioner, &InstanceProvisioner::finished, this,
                [this](const QString &id) {
                    m_provisioningError.clear();
                    reloadInstancesForServer(id);
                    showStatus(tr("A játékpéldány elkészült."));
                });
        connect(m_provisioner, &InstanceProvisioner::failed, this,
                [this](const QString &id, const QString &reason) {
                    m_provisioningError = reason;
                    appendLaunchLog(tr("A játékpéldány előkészítése nem sikerült: %1")
                                        .arg(reason));
                    if (id == m_provisioningServer)
                        showStatus(tr("A játékpéldány előkészítése nem sikerült."));
                    refreshLaunchUi();
                });
    }

    if (m_provisioner->isRunning()) {
        if (m_provisioner->serverId() == serverId)
            return;
        m_provisioner->cancel();
    }

    m_provisioningServer = serverId;
    m_provisioningError.clear();

    InstanceProvisioner::Request request;
    request.serverId = serverId;
    request.displayName = instance->name();
    request.minecraftVersion = activeMinecraftVersion();
    request.fabricLoaderVersion = activeFabricLoaderVersion();
    request.instanceRoot = instance->instanceRoot();
    m_provisioner->start(request);
    refreshLaunchUi();
}

bool LauncherWindow::startContentSync(const QString &serverId)
{
    if (m_instanceList == nullptr || m_assetManager == nullptr)
        return false;
    BaseInstance *instance = m_instanceList->getInstanceById(serverId);
    if (instance == nullptr)
        return false;
    const QString backend = backendUrl();
    if (backend.isEmpty())
        return false;

    if (m_contentSync == nullptr) {
        m_contentSync = new InstanceContentSync(m_assetManager, this);
        connect(m_contentSync, &InstanceContentSync::progress, this,
                [this](const QString &id, const QString &message) {
                    if (id == m_contentSyncingServer) {
                        appendLaunchLog(message);
                        refreshLaunchUi();
                    }
                });
        connect(m_contentSync, &InstanceContentSync::finished, this,
                [this](const QString &id) {
                    if (id != m_contentSyncingServer)
                        return;
                    m_contentError.clear();
                    showStatus(tr("A játékpéldány fájljai naprakészek."));
                    // A sync started by Play hands over to the launch right away.
                    if (m_contentSyncBeforeLaunch) {
                        launchAfterContentSync();
                        return;
                    }
                    refreshLaunchUi();
                });
        connect(m_contentSync, &InstanceContentSync::failed, this,
                [this](const QString &id, const QString &reason) {
                    if (id != m_contentSyncingServer)
                        return;
                    m_contentError = reason;
                    const bool wasBeforeLaunch = m_contentSyncBeforeLaunch;
                    m_contentSyncBeforeLaunch = false;
                    if (wasBeforeLaunch)
                        m_playFlowActive = false;
                    appendLaunchLog(tr("A példány fájljainak frissítése nem sikerült: %1")
                                        .arg(reason));
                    refreshLaunchUi();
                });
    }

    m_contentSyncingServer = serverId;
    m_contentError.clear();
    InstanceContentSync::Request request;
    request.serverId = serverId;
    request.backendUrl = backend;
    request.instanceRoot = instance->instanceRoot();
    m_contentSync->start(request);
    refreshLaunchUi();
    return true;
}

void LauncherWindow::reloadInstancesForServer(const QString &serverId)
{
    if (m_instanceList == nullptr)
        return;
    m_instanceList->loadList();
    m_selectedInstance = -1;
    for (int i = 0; i < m_instanceList->count(); ++i) {
        if (m_instanceList->at(i)->id() == serverId) {
            m_selectedInstance = i;
            break;
        }
    }
    refreshHub();
    refreshLaunchUi();
}

void LauncherWindow::refreshLaunchUi()
{
    if (m_playButton == nullptr)
        return;

    const BaseInstance *instance = selectedInstance();
    const ServerConfig::Server *server = activeServer();
    const QString idleLabel = server != nullptr && !server->playButton.label.isEmpty()
                                  ? server->playButton.label
                                  : tr("JÁTÉK INDÍTÁSA");
    const auto *minecraft = qobject_cast<const MinecraftInstance *>(instance);
    const bool prepared = minecraft != nullptr && minecraft->isPrepared();
    const bool provisioning =
        m_provisioner != nullptr && m_provisioner->isRunning()
        && (instance == nullptr || m_provisioningServer.isEmpty()
            || instance->id() == m_provisioningServer);
    const bool contentSyncing =
        m_contentSync != nullptr && m_contentSync->isRunning()
        && (instance == nullptr || m_contentSyncingServer.isEmpty()
            || instance->id() == m_contentSyncingServer);
    const QString javaExe = effectiveJavaPath(instance);
    const bool javaProvisioning =
        m_javaProvisioner != nullptr && m_javaProvisioner->isRunning()
        && instance != nullptr && instance->instanceRoot() == m_javaProvisioningRoot;

    const bool contentSyncBeforeLaunch = contentSyncing && m_contentSyncBeforeLaunch;
    // One eligibility rule for both the idle button and the retry button, so a
    // failed launch can only be retried when the real preconditions hold.
    const bool canRetry = !isUpdateRequired() && !m_offline && isLoggedIn()
                          && instance != nullptr && prepared && !javaExe.isEmpty()
                          && !contentSyncing;
    const bool canStart = canRetry && m_contentError.isEmpty()
                          && !m_launchUpdateCheckPending && !m_playFlowActive
                          && !m_gameStarting;

    QString label = idleLabel;
    QString reason;
    QString state = QStringLiteral("idle");
    bool enabled = false;
    bool runningStyle = false;

    if (m_launching) {
        // The button keeps its stable "Ellenőrzés…" label; the status line
        // names the current phase and, when the step can measure it, shows
        // how many files are already done.
        label = tr("Ellenőrzés…");
        reason = m_launchProgressText.isEmpty() ? tr("Ellenőrzés…") : m_launchProgressText;
    } else if (m_gameStarting) {
        // The JVM exists, but the Minecraft window has not appeared yet: keep
        // the starting state instead of claiming that the game is running.
        label = tr("JÁTÉK INDUL…");
        reason = tr("A Minecraft indul…");
    } else if (m_launchSucceeded) {
        label = tr("JÁTÉK FUT");
        reason = tr("A játék fut. Bezárhatod a launchert.");
        runningStyle = true;
    } else if (m_launchUpdateCheckPending) {
        label = tr("Ellenőrzés…");
        reason = tr("Frissítés ellenőrzése…");
    } else if (contentSyncBeforeLaunch) {
        label = tr("Ellenőrzés…");
        reason = tr("A játékpéldány fájljainak frissítése…");
    } else if (!m_lastLaunchError.isEmpty()) {
        label = tr("ÚJRAPRÓBÁLÁS");
        reason = m_lastLaunchError;
        state = QStringLiteral("error");
        enabled = canStart;
    } else if (m_offline) {
        reason = tr("Offline módban nem indítható játék.");
        state = QStringLiteral("error");
    } else if (!isLoggedIn()) {
        reason = tr("Jelentkezz be az indításhoz.");
        state = QStringLiteral("error");
    } else if (provisioning || contentSyncing || (javaProvisioning && javaExe.isEmpty())) {
        label = tr("ELŐKÉSZÍTÉS…");
        reason = tr("A játékpéldány előkészítése folyamatban van.");
    } else if (m_instanceList == nullptr || m_instanceList->count() == 0) {
        reason = tr("Nincs játék példány, ezért nincs mit elindítani.");
        state = QStringLiteral("error");
    } else if (instance == nullptr) {
        reason = tr("Válassz szervert az indításhoz.");
    } else if (!prepared) {
        reason = m_provisioningError.isEmpty()
                     ? tr("A játékpéldány még nem készült el.")
                     : tr("A játékpéldány előkészítése nem sikerült: %1")
                           .arg(m_provisioningError);
        state = QStringLiteral("error");
    } else if (!m_contentError.isEmpty()) {
        label = tr("ÚJRAPRÓBÁLÁS");
        reason = tr("A példány fájljainak frissítése nem sikerült: %1").arg(m_contentError);
        state = QStringLiteral("error");
        enabled = canRetry;
    } else if (javaExe.isEmpty()) {
        reason = m_javaProvisioningError.isEmpty()
                     ? tr("Nem található Java %1 vagy újabb, ezért a játék nem indítható.")
                           .arg(activeJavaMajor())
                     : tr("A Java előkészítése nem sikerült: %1").arg(m_javaProvisioningError);
        state = QStringLiteral("error");
    } else {
        reason = tr("Kész az indításra: %1").arg(instance->name());
        enabled = canStart;
    }

    m_playButton->setText(label);
    m_playButton->setEnabled(enabled);
    // 8.4 keeps the button in place: it stays visible through the checking
    // phase and only the update gate replaces it.
    m_playButton->setVisible(!isUpdateRequired());
    m_playButton->setProperty("launchState",
                              runningStyle ? QStringLiteral("running")
                                           : QStringLiteral("idle"));
    m_playButton->style()->unpolish(m_playButton);
    m_playButton->style()->polish(m_playButton);

    m_playProgress->setVisible(m_launching || m_gameStarting || m_launchUpdateCheckPending
                               || contentSyncBeforeLaunch);
    if (!m_launching && !m_gameStarting && !m_launchUpdateCheckPending && !contentSyncBeforeLaunch
        && m_playProgress->maximum() == 0) {
        m_playProgress->setRange(0, 100);
        m_playProgress->setValue(0);
    }
    m_launchHintLabel->setText(tr("Ez tovább tart a szokásosnál."));
    m_launchHintLabel->setVisible((m_launching || m_gameStarting) && m_launchSlow);

    m_launchStatusLabel->setText(reason);
    m_launchStatusLabel->setProperty("state", state);
    m_launchStatusLabel->style()->unpolish(m_launchStatusLabel);
    m_launchStatusLabel->style()->polish(m_launchStatusLabel);

    // A launcher relaunched by an update resumes the Play action as soon as the
    // session, instance and Java are ready. Deferred so this runs outside the
    // current UI refresh instead of re-entering it.
    if (m_autoPlayPending && !m_autoPlayScheduled) {
        m_autoPlayScheduled = true;
        QTimer::singleShot(0, this, [this]() {
            m_autoPlayScheduled = false;
            maybeRunPendingLaunch();
        });
    }
}

void LauncherWindow::appendLaunchLog(const QString &line)
{
    m_launchLog += line + QLatin1Char('\n');
    if (m_hiddenLog != nullptr)
        m_hiddenLog->appendPlainText(line);
}

BaseInstance *LauncherWindow::selectedInstance() const
{
    if (m_instanceList == nullptr)
        return nullptr;
    // The active server owns the selection. A stale index from another server
    // must never become the launch target after switching in the hub.
    const ServerConfig::Server *server = activeServer();
    if (server != nullptr) {
        for (int i = 0; i < m_instanceList->count(); ++i) {
            if (m_instanceList->at(i)->id() == server->id)
                return m_instanceList->at(i);
        }
        return nullptr;
    }
    if (m_selectedInstance < 0 || m_selectedInstance >= m_instanceList->count())
        return nullptr;
    return m_instanceList->at(m_selectedInstance);
}

void LauncherWindow::persistJavaPath(BaseInstance *instance, const QString &javaPath)
{
    auto *minecraft = qobject_cast<MinecraftInstance *>(instance);
    if (minecraft == nullptr || javaPath.isEmpty())
        return;
    minecraft->setJavaPath(javaPath);
    minecraft->saveNow();
}

void LauncherWindow::showLaunchFailure(const QString &message)
{
    m_lastLaunchError = tr("Az indítás nem sikerült: %1").arg(FriendlyError::explain(message));
    if (m_launchStatusLabel != nullptr) {
        m_launchStatusLabel->setText(m_lastLaunchError);
        m_launchStatusLabel->setProperty("state", QStringLiteral("error"));
        m_launchStatusLabel->style()->unpolish(m_launchStatusLabel);
        m_launchStatusLabel->style()->polish(m_launchStatusLabel);
    }
    showStatus(m_lastLaunchError);
}

void LauncherWindow::startLaunch(const AuthSessionPtr &session)
{
    BaseInstance *instance = selectedInstance();
    if (instance == nullptr)
        return;
    auto *minecraft = qobject_cast<MinecraftInstance *>(instance);
    if (minecraft == nullptr || !minecraft->isPrepared()) {
        showLaunchFailure(tr("A játékpéldány még nem készült el."));
        return;
    }
    const QString javaExe = effectiveJavaPath(instance);
    if (javaExe.isEmpty()) {
        showLaunchFailure(tr("Nem található Java %1 vagy újabb.").arg(activeJavaMajor()));
        return;
    }
    persistJavaPath(instance, javaExe);

    // The proxy spends a single-use join ticket, so exactly one is requested
    // per launch, right before the process starts. A launch with no backend
    // session (offline) skips this and will be refused by the proxy.
    if (session == nullptr || m_offline || session->access_token.isEmpty()) {
        beginLaunchTask(session, instance);
        return;
    }

    m_launching = true;
    m_launchSucceeded = false;
    m_launchSlow = false;
    m_launchProgressText.clear();
    m_lastLaunchError.clear();
    m_launchLog.clear();
    m_playProgress->setRange(0, 0);
    m_playProgress->setValue(0);
    refreshLaunchUi();
    appendLaunchLog(tr("Csatlakozási jegy kérése…"));

    auto requestTicket = [this, session](bool takeover, const QString &accessToken) {
        m_authClient->requestJoinTicket(
            accessToken, takeover,
            [this, session](const JoinTicketResult &ticket) {
                if (!ticket.success) {
                    showLaunchFailure(
                        tr("A csatlakozási jegyet nem sikerült beszerezni: %1").arg(ticket.error));
                    m_launching = false;
                    refreshLaunchUi();
                    return;
                }
                const qint64 expiresAt =
                    QDateTime::currentMSecsSinceEpoch() + qMax(0, ticket.expiresIn) * 1000LL;
                QString error;
                if (!JoinTicketHandoff::write(JoinTicketHandoff::handoffPath(), ticket.ticket,
                                              ticket.username, expiresAt, &error)) {
                    // Without the handoff file the mod cannot answer the proxy,
                    // so do not start a game that cannot join.
                    showLaunchFailure(
                        tr("A csatlakozási jegyet nem sikerült kiírni: %1").arg(error));
                    m_launching = false;
                    refreshLaunchUi();
                    return;
                }
                // The selection may have changed while the request was in flight.
                BaseInstance *current = selectedInstance();
                if (current == nullptr) {
                    JoinTicketHandoff::remove(JoinTicketHandoff::handoffPath());
                    m_launching = false;
                    refreshLaunchUi();
                    return;
                }
                beginLaunchTask(session, current);
            });
    };

    // The presence check and the ticket request both authenticate with the
    // access token; get a currently valid one first (refreshing if the long
    // session outlived it) so a launch does not fail with 401 right after the
    // token's 24 h lifetime.
    m_sessions->withValidAccessToken(
        [this, requestTicket](const QString &accessToken, const QString &error) {
            if (accessToken.isEmpty()) {
                showLaunchFailure(
                    tr("A munkamenet lejárt, jelentkezz be újra: %1").arg(error));
                m_launching = false;
                refreshLaunchUi();
                return;
            }
            // Ask the backend whether the account already holds a live game
            // session. Only an explicit "close the other one" answer carries
            // takeover=true; a failed check proceeds without it, and the proxy
            // then refuses the join if a session truly exists.
            m_authClient->requestPresenceStatus(
                accessToken, [this, requestTicket, accessToken](const PresenceStatus &presence) {
                    if (presence.ok && presence.inGame) {
                        if (presence.switchesRemaining <= 0) {
                            showLaunchFailure(
                                tr("Ez a fiók már bent van, és a váltási keret elfogyott. "
                                   "Próbáld később."));
                            m_launching = false;
                            refreshLaunchUi();
                            return;
                        }
                        const QString where = presence.serverName.isEmpty()
                            ? tr("egy másik szerveren")
                            : tr("a(z) %1 szerveren").arg(presence.serverName);
                        const bool proceed = ConfirmDialog::ask(
                            this, tr("A fiók már bent van"),
                            tr("Ez a fiók jelenleg %1 fut. Ha folytatod, a másik "
                               "játék-kapcsolat azonnal lecsatlakozik, és a másik kliens "
                               "elveszítheti a nem mentett állapotát.")
                                .arg(where),
                            tr("Másik kör bezárása"), QString(), 1500, m_uiScale);
                        if (!proceed) {
                            m_launching = false;
                            refreshLaunchUi();
                            return;
                        }
                        appendLaunchLog(tr("A másik kör bezárása kérve."));
                        requestTicket(true, accessToken);
                        return;
                    }
                    requestTicket(false, accessToken);
                });
        });
}

void LauncherWindow::beginLaunchTask(const AuthSessionPtr &session, BaseInstance *instance)
{
    if (instance == nullptr)
        return;

    resetGameWindowWait();
    m_launching = true;
    m_launchSucceeded = false;
    m_launchSlow = false;
    m_launchProgressText.clear();
    m_lastLaunchError.clear();
    m_launchLog.clear();
    m_playProgress->setRange(0, 0);
    m_playProgress->setValue(0);
    refreshLaunchUi();
    appendLaunchLog(tr("Indítás: %1").arg(instance->name()));

    auto target = std::make_shared<MinecraftTarget>();
    // The server address comes from the launcher config. The game joins it
    // right after start (Minecraft 1.20+ quick play).
    if (const ServerConfig::Server *server = activeServer();
        server != nullptr && !server->address.isEmpty()) {
        const int colon = server->address.lastIndexOf(QLatin1Char(':'));
        if (colon > 0) {
            target->address = server->address.left(colon);
            const int port = server->address.mid(colon + 1).toInt();
            if (port > 0 && port <= 65535)
                target->port = static_cast<quint16>(port);
        } else {
            target->address = server->address;
        }
    }
    std::unique_ptr<LaunchTask> task = instance->createLaunchTask(session, target);
    if (!task) {
        showLaunchFailure(tr("Az indítási feladat nem hozható létre."));
        m_launching = false;
        refreshLaunchUi();
        return;
    }
    m_launchTask = task.release();
    if (m_launchTask->parent() == nullptr)
        m_launchTask->setParent(this);
    connect(m_launchTask, &LaunchTask::logLine, this, &LauncherWindow::appendLaunchLog);
    connect(m_launchTask, &LaunchTask::progress, this,
            [this](const QString &message, int percent) {
                m_launchProgressText = message;
                if (m_playProgress != nullptr && percent >= 0) {
                    m_playProgress->setRange(0, 100);
                    m_playProgress->setValue(qBound(0, percent, 100));
                }
                refreshLaunchUi();
            });
    connect(m_launchTask, &LaunchTask::gameProcessStarted, this, [this](qint64 pid) {
        m_gameProcessPid = pid;
        appendLaunchLog(tr("A játék folyamata elindult (pid %1), a Minecraft ablaka betöltés alatt…")
                            .arg(pid));
    });
    connect(m_launchTask, &LaunchTask::succeeded, this, [this]() {
        m_launching = false;
        m_launchSlow = false;
        // The JVM exists, but "JÁTÉK FUT" waits until the Minecraft window is
        // actually on screen. The task is NOT destroyed here: it owns the
        // QProcess, and a QProcess destructor kills the running game. It stays
        // alive until the player quits the game (gameStopped) or the launcher
        // exits (detach).
        if (m_gameProcessPid > 0)
            beginGameWindowWait(m_gameProcessPid);
        else
            finishGameWindowWait();
    });
    connect(m_launchTask, &LaunchTask::gameStopped, this, [this]() {
        appendLaunchLog(tr("A játék bezárult."));
        resetGameWindowWait();
        m_launching = false;
        m_launchSucceeded = false;
        m_launchSlow = false;
        // The mod deletes the handoff file when it answers the login query;
        // this covers a game that quit before it got that far.
        JoinTicketHandoff::remove(JoinTicketHandoff::handoffPath());
        if (m_slowLaunchTimer != nullptr)
            m_slowLaunchTimer->stop();
        if (m_launchTask != nullptr)
            m_launchTask->deleteLater();
        m_launchTask = nullptr;
        refreshLaunchUi();
        // Leaving the server (the launcher skin mod closes the game on
        // disconnect) or quitting Minecraft brings the launcher straight back
        // to the front, window restored if it was minimised.
        showNormal();
        raise();
        activateWindow();
        maybeShowDeferredUpdatePrompt();
        refreshServerStatus();
    });
    connect(m_launchTask, &LaunchTask::failed, this, [this](const QString &reason) {
        appendLaunchLog(reason);
        showLaunchFailure(reason);
        resetGameWindowWait();
        m_launching = false;
        m_launchSucceeded = false;
        m_launchSlow = false;
        // The game never started, so the mod could not consume the ticket.
        // Do not leave a usable credential on disk.
        JoinTicketHandoff::remove(JoinTicketHandoff::handoffPath());
        if (m_slowLaunchTimer != nullptr)
            m_slowLaunchTimer->stop();
        if (m_launchTask != nullptr)
            m_launchTask->deleteLater();
        m_launchTask = nullptr;
        refreshLaunchUi();
        maybeShowDeferredUpdatePrompt();
    });
    if (m_slowLaunchTimer != nullptr)
        m_slowLaunchTimer->start();
    m_launchTask->start();
}

void LauncherWindow::beginGameWindowWait(qint64 pid)
{
    m_gameProcessPid = pid;
    m_gameStarting = true;
    m_launching = false;
    m_launchSucceeded = false;
    if (m_slowLaunchTimer != nullptr && !m_slowLaunchTimer->isActive())
        m_slowLaunchTimer->start();
    refreshLaunchUi();
    if (m_gameProcessPid <= 0 || !m_gameWindowProbe || m_gameWindowProbe(m_gameProcessPid)) {
        finishGameWindowWait();
        return;
    }
    if (m_gameWindowTimer != nullptr)
        m_gameWindowTimer->start();
}

void LauncherWindow::finishGameWindowWait()
{
    if (m_gameWindowTimer != nullptr)
        m_gameWindowTimer->stop();
    m_gameStarting = false;
    m_playFlowActive = false;
    m_launchSucceeded = true;
    m_launchSlow = false;
    if (m_slowLaunchTimer != nullptr)
        m_slowLaunchTimer->stop();
    appendLaunchLog(tr("A Minecraft ablaka megjelent, a játék elindult."));
    refreshLaunchUi();
}

void LauncherWindow::resetGameWindowWait()
{
    if (m_gameWindowTimer != nullptr)
        m_gameWindowTimer->stop();
    m_gameStarting = false;
    m_gameProcessPid = 0;
}

void LauncherWindow::onPlayClicked()
{
    if (m_launching || m_offline || m_gameStarting || m_launchSucceeded || m_playFlowActive
        || m_launchUpdateCheckPending || m_updateDownloading)
        return;
    // Every launch checks for an update first. If a newer version exists the
    // game does NOT start: the installer downloads and runs, and the relaunched
    // launcher resumes this Play automatically. A failed or timed-out check
    // fails open so an unreachable update endpoint never blocks launching.
    m_playFlowActive = true;
    m_lastLaunchError.clear();
    if (m_updateCheckAvailable) {
        m_launchUpdateCheckPending = true;
        if (m_launchUpdateTimeout != nullptr)
            m_launchUpdateTimeout->start();
        if (!m_updateCheckPending)
            emit updateCheckRequested();
        refreshLaunchUi();
        return;
    }
    proceedPlayFlow();
}

void LauncherWindow::applyTier()
{
    const int w = this->width();
    m_tier = w < 720 ? Tier::Compact : (w >= 1200 ? Tier::Wide : Tier::Regular);
    const bool tiny = height() < 420;
    m_skinStage->setVisible(!tiny);
    m_skinEditButton->setVisible(!tiny);
    m_rail->setVisible(m_tier != Tier::Compact);
    // The hub stage starts ~2.5x the old 140x200 preview and follows the damped
    // window scale, so a wide window gets a larger character without the layout
    // jumping 1:1 with every pixel of resize.
    const qreal stageScale = m_uiScale * (m_tier == Tier::Compact ? 0.72 : 1.0);
    const int skinWidth = qRound(240.0 * stageScale);
    const int skinHeight = qRound(400.0 * stageScale);
    m_skinStage->setFixedSize(skinWidth, skinHeight);
    const QSize playBase = m_tier == Tier::Compact
                               ? QSize(200, 48)
                               : (m_tier == Tier::Wide ? QSize(320, 60) : QSize(280, 56));
    const QSize playSize(qRound(playBase.width() * m_uiScale),
                         qRound(playBase.height() * m_uiScale));
    m_playButton->setMinimumSize(playSize);
    // 8.4: the bar is a 2 lp indeterminate line directly below the button and
    // never takes the button's height or changes the column's layout.
    m_playProgress->setFixedHeight(2);
    m_playProgress->setFixedWidth(playSize.width());

    // Identity sizes per tier: banner height, selector width, link button text.
    m_serverButton->setMaximumWidth(m_tier == Tier::Compact ? QWIDGETSIZE_MAX : 320);
    updateBrandLogo();
    updateBannerPixmap();
    if (m_extraButtonsRow != nullptr) {
        const QList<QPushButton *> buttons =
            m_extraButtonsRow->findChildren<QPushButton *>(QString(),
                                                           Qt::FindDirectChildrenOnly);
        for (QPushButton *button : buttons) {
            const QString label = button->property("linkLabel").toString();
            if (label.isEmpty()) // the "…" overflow button keeps its glyph
                continue;
            button->setMinimumWidth(36);
            if (m_tier == Tier::Compact) {
                button->setText(label.left(1).toUpper());
                button->setMaximumWidth(36);
            } else {
                button->setText(label);
                button->setMaximumWidth(QWIDGETSIZE_MAX);
            }
        }
    }
    positionNewDots();
}

LauncherWindow::Tier LauncherWindow::hubTier() const
{
    // Derived from the current width instead of the cached value, so a caller
    // that resized the window before showing it still gets the right tier.
    const int w = width();
    return w < 720 ? Tier::Compact : (w >= 1200 ? Tier::Wide : Tier::Regular);
}

qreal LauncherWindow::uiScale() const
{
    return m_uiScale;
}

qreal LauncherWindow::computeUiScale() const
{
    // Design 6.6: the hub is designed at 1024x576. Growing the window by 200 lp
    // grows the content by only 0.42 * the relative growth, so the layout keeps
    // its air instead of stretching 1:1, and shrinking is damped the same way.
    constexpr qreal kBaseWidth = 1024.0;
    constexpr qreal kBaseHeight = 576.0;
    constexpr qreal kDamping = 0.42;
    const qreal windowScale =
        qMin(width() / kBaseWidth, height() / kBaseHeight);
    const qreal responsive = 1.0 + kDamping * (windowScale - 1.0);
    // The settings slider is relative to the designed 150 %: at 150 % the
    // launcher looks exactly as it did, 100 % shrinks it and 200 % doubles the
    // growth without ever letting a small window collapse.
    const int percent = qBound(100, m_settings.uiScalePercent, 200);
    const qreal chosen = percent / 150.0;
    return qBound(0.55, responsive * chosen, 2.0);
}

void LauncherWindow::applyUiScale()
{
    const qreal scale = computeUiScale();
    if (qFuzzyCompare(scale, m_uiScale)) {
        // The damped scale is clamped at the extremes, but the settings card
        // still has to follow the available width.
        updateSettingsCardGeometry();
        return;
    }
    m_uiScale = scale;

    // Restyling is the expensive part, so it only happens when the change is
    // actually visible; the sizes below are cheap and always follow the scale.
    if (qAbs(m_uiScale - m_styledScale) >= 0.04) {
        const ServerConfig::Server *server = activeServer();
        QColor accentFill;
        QColor onAccent;
        if (server != nullptr) {
            accentFill = QColor(server->accentFill);
            onAccent = QColor(server->onAccent);
        }
        const Theme::Palette palette =
            Theme::paletteWithAccent(m_theme, accentFill, onAccent, nullptr);
        setStyleSheet(Theme::styleSheet(palette, m_uiScale));
        m_styledScale = m_uiScale;
    }

    if (m_skinEditor != nullptr)
        m_skinEditor->setUiScale(m_uiScale);
    if (m_authView != nullptr)
        m_authView->setUiScale(m_uiScale);
    if (m_skinStage != nullptr)
        m_skinStage->setUiScale(m_uiScale);
    updateSettingsCardGeometry();
}

QString LauncherWindow::formatMb(int mb)
{
    if (mb <= 0)
        return QStringLiteral("?");
    if (mb % 1024 == 0)
        return tr("%1 GB").arg(mb / 1024);
    return tr("%1 GB").arg(QLocale().toString(mb / 1024.0, 'f', 1));
}

QString LauncherWindow::deviceId()
{
    const QByteArray unique = QSysInfo::machineUniqueId();
    return unique.isEmpty() ? deviceName() : QString::fromUtf8(unique);
}

QString LauncherWindow::deviceName()
{
    const QString host = QSysInfo::machineHostName();
    return host.isEmpty() ? QStringLiteral("unknown-device") : host;
}

void LauncherWindow::restoreWindowGeometry()
{
    const QList<QScreen *> screens = QGuiApplication::screens();
    QList<QRect> workAreas;
    for (QScreen *screen : screens)
        workAreas.append(screen->availableGeometry());

    if (workAreas.isEmpty())
        return;

    if (!m_settings.windowGeometry.isEmpty()
        && restoreGeometry(m_settings.windowGeometry)) {
        const QRect clamped = WindowGeometry::clampRestored(geometry(), workAreas);
        setGeometry(clamped);
        m_geometryRestored = true;
        return;
    }

    QScreen *target = QGuiApplication::screenAt(QCursor::pos());
    if (target == nullptr)
        target = QGuiApplication::primaryScreen();
    const QRect area = target != nullptr ? target->availableGeometry() : workAreas.first();
    setGeometry(WindowGeometry::firstOpenRect(area));
}

void LauncherWindow::rememberWindowGeometry()
{
    m_settings.windowGeometry = saveGeometry();
    const QScreen *current = screen() != nullptr ? screen() : QGuiApplication::primaryScreen();
    m_settings.windowScreen = current != nullptr ? current->name() : QString();
}

void LauncherWindow::onWindowMaximizeRequested()
{
    if (isMaximized()) {
        showNormal();
        m_titleBar->setMaximized(false);
    } else {
        showMaximized();
        m_titleBar->setMaximized(true);
    }
}

void LauncherWindow::closeEvent(QCloseEvent *event)
{
    // Closing the launcher must not close the game (design 8.4). The running
    // process is released before this window and its children are destroyed.
    if (m_launchTask != nullptr)
        m_launchTask->detachRunningProcess();
    rememberWindowGeometry();
    m_settings.theme = Theme::modeName(m_theme);
    (void)SettingsStore::save(m_settingsPath, m_settings);
    QMainWindow::closeEvent(event);
}

void LauncherWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    QWidget *area = centralWidget();
    if (m_overlay != nullptr && area != nullptr)
        m_overlay->setGeometry(area->rect());
    if (m_newsOverlay != nullptr && m_newsOverlay->isVisible())
        showNewsOverlay(true);
    if (m_skinEditor != nullptr && m_skinEditor->isVisible() && area != nullptr)
        m_skinEditor->setGeometry(area->rect());
    applyUiScale();
    applyTier();
    syncHubOverlays();
}

void LauncherWindow::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event);
    // Restoring the window is a good moment to refresh the rail status at once
    // instead of waiting for the next poll tick.
    if (m_serverStatus != nullptr && !m_serverStatus->address().isEmpty())
        m_serverStatus->refreshNow();
#ifdef Q_OS_WIN
    // Keep the native thick frame for resize/snap, but remove the non-client
    // area so the client draws the full window (spec 5.1, route B).
    const HWND hwnd = reinterpret_cast<HWND>(winId());
    const LONG_PTR style = GetWindowLongPtr(hwnd, GWL_STYLE);
    SetWindowLongPtr(hwnd, GWL_STYLE,
                     style | WS_THICKFRAME | WS_CAPTION | WS_SYSMENU | WS_MAXIMIZEBOX
                         | WS_MINIMIZEBOX);
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                 SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
#endif
}

void LauncherWindow::keyPressEvent(QKeyEvent *event)
{
    // Esc closes the topmost layer only: the skin editor sits above settings.
    if (event->key() == Qt::Key_Escape && isSkinEditorOpen()) {
        showSkinEditor(false);
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Escape && m_newsOverlay != nullptr
        && m_newsOverlay->isVisible()) {
        showNewsOverlay(false);
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Escape && isSettingsOpen()) {
        showSettings(false);
        event->accept();
        return;
    }
    QMainWindow::keyPressEvent(event);
}

QPoint LauncherWindow::physicalClientToLogical(const QPoint &clientPhysical,
                                               qreal devicePixelRatio)
{
    if (devicePixelRatio <= 0.0)
        return clientPhysical;
    return QPoint(qRound(clientPhysical.x() / devicePixelRatio),
                  qRound(clientPhysical.y() / devicePixelRatio));
}

bool LauncherWindow::nativeEvent(const QByteArray &eventType, void *message, qintptr *result)
{
#ifdef Q_OS_WIN
    if (eventType == "windows_generic_MSG") {
        MSG *msg = static_cast<MSG *>(message);
        switch (msg->message) {
        case WM_NCCALCSIZE:
            if (msg->wParam == TRUE) {
                // A maximized frameless window is sized to the work area plus
                // the invisible resize border by Windows, so the content hangs a
                // few pixels off every edge. Pin the client rect to the work
                // area while zoomed and the full-screen view lines up.
                if (IsZoomed(msg->hwnd)) {
                    MONITORINFO monitor{};
                    monitor.cbSize = sizeof(MONITORINFO);
                    if (GetMonitorInfoW(MonitorFromWindow(msg->hwnd, MONITOR_DEFAULTTONEAREST),
                                        &monitor)) {
                        auto *params = reinterpret_cast<NCCALCSIZE_PARAMS *>(msg->lParam);
                        params->rgrc[0] = monitor.rcWork;
                    }
                }
                if (result != nullptr)
                    *result = 0;
                return true;
            }
            break;
        case WM_NCHITTEST: {
            // The message carries physical screen pixels; bring the point into
            // physical client pixels and then into Qt's logical widget space,
            // otherwise the resize border scales with the display DPI.
            POINT cursor{GET_X_LPARAM(msg->lParam), GET_Y_LPARAM(msg->lParam)};
            ScreenToClient(msg->hwnd, &cursor);
            const QPoint local =
                physicalClientToLogical(QPoint(cursor.x, cursor.y), devicePixelRatioF());
            // The caption buttons are ordinary widgets inside the client area.
            // Returning HTMINBUTTON/HTMAXBUTTON/HTCLOSE here makes Windows paint
            // its own pressed frame (the retro flash) and consume the first
            // click, so their strip answers HTCLIENT and Qt delivers the mouse
            // event to the self-painted control. The rest of the bar drags the
            // window through HTCAPTION.
            if (local.y() >= 0 && local.y() < TitleBar::kHeight) {
                const QRect buttons = m_titleBar != nullptr
                                          ? m_titleBar->windowButtonsRect().translated(
                                                m_titleBar->pos())
                                          : QRect(width() - 3 * TitleBar::kButtonWidth, 0,
                                                  3 * TitleBar::kButtonWidth, TitleBar::kHeight);
                if (buttons.contains(local)) {
                    *result = HTCLIENT;
                    return true;
                }
                *result = HTCAPTION;
                return true;
            }
            const int border = 6;
            const bool left = local.x() < border;
            const bool right = local.x() >= width() - border;
            const bool top = local.y() < border;
            const bool bottom = local.y() >= height() - border;
            if (top && left) {
                *result = HTTOPLEFT;
                return true;
            }
            if (top && right) {
                *result = HTTOPRIGHT;
                return true;
            }
            if (bottom && left) {
                *result = HTBOTTOMLEFT;
                return true;
            }
            if (bottom && right) {
                *result = HTBOTTOMRIGHT;
                return true;
            }
            if (left) {
                *result = HTLEFT;
                return true;
            }
            if (right) {
                *result = HTRIGHT;
                return true;
            }
            if (top) {
                *result = HTTOP;
                return true;
            }
            if (bottom) {
                *result = HTBOTTOM;
                return true;
            }
            break;
        }
        case WM_GETMINMAXINFO: {
            auto *info = reinterpret_cast<MINMAXINFO *>(msg->lParam);
            const qreal ratio = devicePixelRatioF();
            info->ptMinTrackSize.x = static_cast<LONG>(WindowGeometry::kMinWidth * ratio);
            info->ptMinTrackSize.y = static_cast<LONG>(WindowGeometry::kMinHeight * ratio);
            return true;
        }
        default:
            break;
        }
    }
#else
    Q_UNUSED(eventType);
    Q_UNUSED(message);
    Q_UNUSED(result);
#endif
    return QMainWindow::nativeEvent(eventType, message, result);
}
