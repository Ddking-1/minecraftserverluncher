// SPDX-License-Identifier: GPL-3.0-only
#include "LauncherWindow.h"

#include "AuthView.h"
#include "TitleBar.h"
#include "WindowGeometry.h"
#include "CrashReportDialog.h"
#include "auth/BackendAuthClient.h"
#include "auth/SessionManager.h"
#include "auth/TokenStorage.h"
#include "core/FriendlyError.h"
#include "core/InstanceList.h"
#include "core/PathDisplay.h"
#include "core/SystemMemory.h"
#include "core/Version.h"
#include "game/JavaDetector.h"
#include "launch/LaunchTask.h"
#include "minecraft/MinecraftInstance.h"
#include "ui/SkinPreviewWidget.h"

#include <QAbstractItemModel>
#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QCursor>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFrame>
#include <QGridLayout>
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
#include <QMenu>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyle>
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
        dir = QDir::homePath() + QStringLiteral("/.minecraftserverlauncher");
    return dir;
}

} // namespace

QString LauncherWindow::defaultSettingsPath()
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (dir.isEmpty())
        dir = QDir::homePath() + QStringLiteral("/.minecraftserverlauncher");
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
    // Frameless, but with the native resize frame kept (spec 5.1, route B):
    // the window manager still owns resize, snap and animations, the client
    // area covers the whole window, and this window draws its own title bar.
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowSystemMenuHint
                   | Qt::WindowMinMaxButtonsHint);
    setMinimumSize(WindowGeometry::minimumSize());

    buildUi();
    loadSettings();
    applyTheme();
    updateAuthUi();
    attemptSessionRestore();
    refreshHub();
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
    m_titleBar->setTitle(tr("Minecraft"));
    root->addWidget(m_titleBar);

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

    m_statusLabel = new QLabel(tr("Kész"), this);
    m_statusLabel->setObjectName(QStringLiteral("statusLabel"));
    statusBar()->addPermanentWidget(m_statusLabel);

    // The overlay lives above the screens and is resized with the window.
    buildSettingsOverlay();
    m_overlay->setParent(central);
    m_overlay->hide();

    connect(m_titleBar, &TitleBar::minimizeRequested, this, &QWidget::showMinimized);
    connect(m_titleBar, &TitleBar::maximizeRequested, this, &LauncherWindow::onWindowMaximizeRequested);
    connect(m_titleBar, &TitleBar::closeRequested, this, &QWidget::close);
    connect(m_authView, &AuthView::loginRequested, this, &LauncherWindow::onLoginRequested);
    connect(m_authView, &AuthView::registerRequested, this, &LauncherWindow::onRegisterRequested);
    connect(m_playButton, &QPushButton::clicked, this, &LauncherWindow::onPlayClicked);

    showScreen(Screen::Auth);
}

QWidget *LauncherWindow::buildHub()
{
    auto *hub = new QWidget(this);
    hub->setObjectName(QStringLiteral("hub"));

    auto *grid = new QGridLayout(hub);
    grid->setContentsMargins(24, 16, 24, 24);
    grid->setHorizontalSpacing(16);
    grid->setVerticalSpacing(8);

    m_bannerLabel = new QLabel(tr("Minecraft"), hub);
    m_bannerLabel->setObjectName(QStringLiteral("hubBanner"));
    m_bannerLabel->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);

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
    m_serverDetailLabel->setWordWrap(true);

    // Bottom-left: the player. The 3D viewer replaces the placeholder; the
    // nametag and the edit button already behave as specified.
    auto *skinColumn = new QWidget(hub);
    skinColumn->setObjectName(QStringLiteral("skinColumn"));
    auto *skinLayout = new QVBoxLayout(skinColumn);
    skinLayout->setContentsMargins(0, 0, 0, 0);
    skinLayout->setSpacing(4);
    m_nameTag = new QLabel(tr("Játékos"), skinColumn);
    m_nameTag->setObjectName(QStringLiteral("nameTag"));
    m_nameTag->setAlignment(Qt::AlignCenter);
    m_skinStage = new QLabel(skinColumn);
    m_skinStage->setObjectName(QStringLiteral("skinStage"));
    m_skinStage->setAlignment(Qt::AlignCenter);
    m_skinStage->setFixedSize(140, 220);
    m_skinStage->setText(tr("3D skin\n(hamarosan)"));
    m_skinEditButton = new QPushButton(tr("Szerkesztés"), skinColumn);
    m_skinEditButton->setObjectName(QStringLiteral("skinEditButton"));
    m_skinEditButton->setFlat(true);
    m_skinEditButton->setCursor(Qt::PointingHandCursor);
    skinLayout->addWidget(m_nameTag, 0, Qt::AlignHCenter);
    skinLayout->addWidget(m_skinStage, 0, Qt::AlignHCenter);
    skinLayout->addWidget(m_skinEditButton, 0, Qt::AlignHCenter);

    // Bottom-centre: one primary action. It becomes a progress bar while the
    // launch runs (spec 4.4 / 8.4).
    auto *playColumn = new QWidget(hub);
    playColumn->setObjectName(QStringLiteral("playColumn"));
    auto *playLayout = new QVBoxLayout(playColumn);
    playLayout->setContentsMargins(0, 0, 0, 0);
    playLayout->setSpacing(6);
    playLayout->setAlignment(Qt::AlignHCenter | Qt::AlignBottom);

    m_playButton = new QPushButton(tr("JÁTÉK INDÍTÁSA"), playColumn);
    m_playButton->setObjectName(QStringLiteral("playButton"));
    m_playButton->setCursor(Qt::PointingHandCursor);
    m_playButton->setMinimumSize(280, 56);
    m_playButton->setMaximumWidth(320);
    m_playProgress = new QProgressBar(playColumn);
    m_playProgress->setObjectName(QStringLiteral("playProgress"));
    m_playProgress->setRange(0, 100);
    m_playProgress->setTextVisible(true);
    m_playProgress->setFixedHeight(56);
    m_playProgress->hide();
    m_launchStatusLabel = new QLabel(playColumn);
    m_launchStatusLabel->setObjectName(QStringLiteral("launchStatusLabel"));
    m_launchStatusLabel->setWordWrap(true);
    m_javaStatusLabel = new QLabel(playColumn);
    m_javaStatusLabel->setObjectName(QStringLiteral("javaStatusLabel"));
    m_javaStatusLabel->setWordWrap(true);
    m_javaStatusLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_javaStatusLabel->setMaximumWidth(420);
    playLayout->addWidget(m_playButton, 0, Qt::AlignHCenter);
    playLayout->addWidget(m_playProgress, 0, Qt::AlignHCenter);
    playLayout->addWidget(m_launchStatusLabel, 0, Qt::AlignHCenter);
    playLayout->addWidget(m_javaStatusLabel, 0, Qt::AlignHCenter);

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
    m_railStatusLabel->setObjectName(QStringLiteral("railCardBody"));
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

    m_settingsButton = new QPushButton(QStringLiteral("⚙"), hub);
    m_settingsButton->setObjectName(QStringLiteral("settingsButton"));
    m_settingsButton->setToolTip(tr("Beállítások"));
    m_settingsButton->setAccessibleName(tr("Beállítások"));
    m_settingsButton->setCursor(Qt::PointingHandCursor);
    m_settingsButton->setFixedSize(36, 36);

    grid->addWidget(m_bannerLabel, 0, 0, Qt::AlignLeft | Qt::AlignTop);
    grid->addWidget(m_extraButtonsRow, 0, 1, Qt::AlignRight | Qt::AlignTop);
    grid->addWidget(m_settingsButton, 0, 2, Qt::AlignRight | Qt::AlignTop);
    grid->addWidget(m_serverButton, 1, 0, Qt::AlignLeft);
    grid->addWidget(m_serverDetailLabel, 2, 0, Qt::AlignLeft);
    grid->setRowStretch(3, 1);
    grid->addWidget(skinColumn, 4, 0, Qt::AlignLeft | Qt::AlignBottom);
    grid->addWidget(playColumn, 4, 1, Qt::AlignHCenter | Qt::AlignBottom);
    grid->addWidget(m_rail, 4, 2, Qt::AlignRight | Qt::AlignBottom);
    grid->setColumnStretch(1, 1);

    m_hiddenLog = new QPlainTextEdit(hub);
    m_hiddenLog->setObjectName(QStringLiteral("launchLogView"));
    m_hiddenLog->setReadOnly(true);
    m_hiddenLog->hide();

    connect(m_settingsButton, &QPushButton::clicked, this, [this]() { showSettings(true); });
    connect(m_skinEditButton, &QPushButton::clicked, this, [this]() { showSettings(true); });
    connect(m_serverMenu, &QMenu::aboutToShow, this, [this]() { populateServerMenu(); });
    connect(newsButton, &QPushButton::clicked, this, &LauncherWindow::onNewsClicked);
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

    auto *scroll = new QScrollArea(m_settingsCard);
    scroll->setObjectName(QStringLiteral("settingsScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *content = new QWidget(scroll);
    auto *contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(0, 0, 8, 0);
    contentLayout->setSpacing(16);

    QVBoxLayout *body = nullptr;

    // 1. Appearance.
    QWidget *appearance = makeSettingsCard(tr("Megjelenés"), &body, content);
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
    contentLayout->addWidget(appearance);

    // 2. Performance.
    QWidget *performance = makeSettingsCard(tr("Teljesítmény"), &body, content);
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
    QWidget *account = makeSettingsCard(tr("Fiók"), &body, content);
    m_accountLabel = new QLabel(tr("Nincs bejelentkezve"), account);
    m_accountLabel->setObjectName(QStringLiteral("accountSummaryLabel"));
    m_accountLabel->setWordWrap(true);
    m_skinPreview = new SkinPreviewWidget(account);
    m_skinPreview->setObjectName(QStringLiteral("skinPreview"));
    m_skinPreview->setAuthClient(m_authClient);
    auto *accountRow = new QHBoxLayout();
    m_logoutButton = new QPushButton(tr("Kijelentkezés"), account);
    m_logoutButton->setObjectName(QStringLiteral("logoutButton"));
    m_changePasswordButton = new QPushButton(tr("Jelszó módosítása (web)"), account);
    m_changePasswordButton->setObjectName(QStringLiteral("changePasswordButton"));
    m_changePasswordButton->setProperty("secondary", true);
    accountRow->addWidget(m_logoutButton);
    accountRow->addWidget(m_changePasswordButton);
    accountRow->addStretch(1);
    body->addWidget(m_accountLabel);
    body->addWidget(m_skinPreview);
    body->addLayout(accountRow);
    contentLayout->addWidget(account);

    // 4. Launcher.
    QWidget *launcher = makeSettingsCard(tr("Launcher"), &body, content);
    m_versionLabel = new QLabel(
        tr("Verzió: %1").arg(QLatin1String(LauncherVersion::kVersion)), launcher);
    m_versionLabel->setObjectName(QStringLiteral("launcherVersionLabel"));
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
    launcherRow->addWidget(m_checkUpdateButton);
    launcherRow->addWidget(m_crashButton);
    launcherRow->addWidget(m_openLogButton);
    launcherRow->addStretch(1);
    body->addWidget(m_versionLabel);
    body->addLayout(launcherRow);
    contentLayout->addWidget(launcher);

    // 5. Server.
    QWidget *server = makeSettingsCard(tr("Szerver"), &body, content);
    m_serverSettingsLabel = new QLabel(server);
    m_serverSettingsLabel->setObjectName(QStringLiteral("serverSettingsLabel"));
    m_serverSettingsLabel->setWordWrap(true);
    body->addWidget(m_serverSettingsLabel);
    contentLayout->addWidget(server);

    // 6. Developer (alpha).
    QWidget *developer = makeSettingsCard(tr("Fejlesztői"), &body, content);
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
    scroll->setWidget(content);
    cardLayout->addWidget(scroll, 1);
    scrimLayout->addWidget(m_settingsCard, 1, Qt::AlignCenter);

    connect(m_settingsCloseButton, &QPushButton::clicked, this, [this]() { showSettings(false); });
    connect(m_themeDarkButton, &QPushButton::clicked, this,
            [this]() { setThemeMode(Theme::Mode::Dark); });
    connect(m_themeLightButton, &QPushButton::clicked, this,
            [this]() { setThemeMode(Theme::Mode::Light); });
    connect(m_ramSlider, &QSlider::valueChanged, this, &LauncherWindow::onRamSliderChanged);
    connect(m_autoRamButton, &QPushButton::clicked, this, &LauncherWindow::onAutoRamClicked);
    connect(m_logoutButton, &QPushButton::clicked, this, &LauncherWindow::onLogoutClicked);
    connect(m_changePasswordButton, &QPushButton::clicked, this, [this]() {
        const QUrl url(m_authClient->backendUrl());
        if (url.isValid())
            QDesktopServices::openUrl(url);
    });
    connect(m_checkUpdateButton, &QPushButton::clicked, this,
            &LauncherWindow::updateCheckRequested);
    connect(m_crashButton, &QPushButton::clicked, this, &LauncherWindow::onCrashReportClicked);
    connect(m_openLogButton, &QPushButton::clicked, this, &LauncherWindow::onOpenLogClicked);
    connect(m_saveBackendButton, &QPushButton::clicked, this, &LauncherWindow::onSaveBackendUrl);
    connect(m_backendUrlEdit, &QLineEdit::returnPressed, this, &LauncherWindow::onSaveBackendUrl);
    connect(m_skinPreview, &SkinPreviewWidget::skinUploadFinished,
            this, &LauncherWindow::onSkinUploadFinished);
}

void LauncherWindow::loadSettings()
{
    SettingsStore::Settings loaded;
    m_settings = SettingsStore::load(m_settingsPath, loaded) ? loaded : SettingsStore::defaults();
    m_theme = Theme::modeFromName(m_settings.theme);
    m_offline = m_settings.offlineMode;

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

    restoreWindowGeometry();
}

bool LauncherWindow::saveSettings()
{
    rememberWindowGeometry();
    return SettingsStore::save(m_settingsPath, m_settings);
}

void LauncherWindow::applyTheme()
{
    setStyleSheet(Theme::styleSheet(m_theme));
    if (m_authView != nullptr)
        m_authView->setThemeMode(m_theme);
    if (m_themeDarkButton != nullptr) {
        m_themeDarkButton->setChecked(m_theme == Theme::Mode::Dark);
        m_themeLightButton->setChecked(m_theme == Theme::Mode::Light);
    }
    update();
}

void LauncherWindow::setThemeMode(Theme::Mode mode)
{
    m_theme = mode;
    m_settings.theme = Theme::modeName(mode);
    applyTheme();
    (void)saveSettings();
}

Theme::Mode LauncherWindow::themeMode() const
{
    return m_theme;
}

void LauncherWindow::showScreen(Screen screen)
{
    m_screens->setCurrentIndex(screen == Screen::Hub ? 1 : 0);
    m_titleBar->setTitle(screen == Screen::Hub ? tr("Minecraft") : tr("Üdvözöllek"));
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
    return m_overlay != nullptr && m_overlay->isVisible();
}

void LauncherWindow::showSettings(bool open)
{
    if (m_overlay == nullptr)
        return;
    m_overlay->setGeometry(centralWidget()->rect());
    m_overlay->setVisible(open);
    if (open) {
        m_overlay->raise();
        m_overlay->setFocus();
        m_settingsCloseButton->setFocus(Qt::OtherFocusReason);
    } else {
        m_settingsButton->setFocus(Qt::OtherFocusReason);
    }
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
    if (m_skinPreview != nullptr)
        m_skinPreview->setEnabled(loggedIn && !m_offline);
    if (m_accountLabel != nullptr) {
        m_accountLabel->setText(loggedIn
            ? tr("Bejelentkezve: %1").arg(m_displayName.isEmpty() ? session->username
                                                                 : m_displayName)
            : tr("Nincs bejelentkezve"));
    }
    if (m_nameTag != nullptr)
        m_nameTag->setText(loggedIn ? (m_displayName.isEmpty() ? session->username : m_displayName)
                                    : tr("Játékos"));
    if (m_capabilitiesLabel != nullptr) {
        m_capabilitiesLabel->setText(hasBackend
            ? tr("Backend: %1").arg(m_authClient->backendUrl())
            : tr("Nincs beállított backend URL. Állítsd be a fejlesztői kártyán."));
    }
    if (m_serverSettingsLabel != nullptr) {
        m_serverSettingsLabel->setText(hasBackend
            ? tr("Aktív szerver: %1").arg(m_authClient->backendUrl())
            : tr("Nincs szerver konfiguráció. A szerverlista a backendről érkezik."));
    }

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
        auto *content = m_settingsCard->findChild<QScrollArea *>()->widget();
        static_cast<QVBoxLayout *>(content->layout())->insertWidget(
            content->layout()->count() - 1, card);
        m_adminCard = card;
    } else if (!m_admin && m_adminCard != nullptr) {
        m_adminCard->deleteLater();
        m_adminCard = nullptr;
        m_adminButton = nullptr;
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
    const AuthSessionPtr session =
        m_sessions != nullptr ? m_sessions->currentSession() : AuthSessionPtr();
    if (session == nullptr || m_authClient->backendUrl().isEmpty())
        return;
    auto *manager = m_authClient->networkAccessManager();
    QNetworkRequest request(QUrl(m_authClient->backendUrl()
                                 + QStringLiteral("/api/v1/account/me")));
    request.setRawHeader("Authorization", "Bearer " + session->access_token.toUtf8());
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
                          m_settings.username = identifier;
                          (void)saveSettings();
                          m_displayName.clear();
                          m_admin = false;
                          updateAuthUi();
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
                                        m_settings.username = username;
                                        (void)saveSettings();
                                        m_displayName = displayName;
                                        updateAuthUi();
                                    });
}

void LauncherWindow::onLogoutClicked()
{
    if (m_launching) {
        const auto answer = QMessageBox::question(
            this, tr("Kijelentkezés"),
            tr("A játék fut. A kijelentkezés nem állítja le. Folytatod?"));
        if (answer != QMessageBox::Yes)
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
        showStatus(tr("Előbb add meg a backend URL-t."));
        return;
    }
    auto *manager = new QNetworkAccessManager(this);
    QNetworkRequest request(QUrl(m_authClient->backendUrl() + QStringLiteral("/api/v1/news")));
    request.setTransferTimeout(15000);
    QNetworkReply *reply = manager->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, manager]() {
        if (reply->error() == QNetworkReply::NoError) {
            const QJsonDocument doc = QJsonDocument::fromJson(reply->read(512 * 1024));
            QString text;
            const QJsonArray items = doc.object().value(QStringLiteral("items")).toArray();
            for (const QJsonValue &value : items) {
                const QJsonObject object = value.toObject();
                const QString title = object.value(QStringLiteral("title")).toString().left(200);
                const QString body = object.value(QStringLiteral("body")).toString().left(500);
                text += QStringLiteral("• %1\n%2\n\n").arg(title, body);
                if (text.size() > 4000)
                    break;
            }
            m_railNewsLabel->setText(text.isEmpty() ? tr("Nincs új hír.") : text.left(300));
            QMessageBox box(QMessageBox::Information, tr("Hírek"),
                            text.isEmpty() ? tr("Nincs új hír.") : text, QMessageBox::Ok, this);
            box.setTextFormat(Qt::PlainText);
            (void)box.exec();
        } else {
            showStatus(tr("Hírek betöltése sikertelen: %1")
                           .arg(FriendlyError::explain(reply->errorString())));
        }
        reply->deleteLater();
        manager->deleteLater();
    });
}

void LauncherWindow::onCrashReportClicked()
{
    CrashReportDialog dialog(m_authClient ? m_authClient->backendUrl() : QString(), this);
    QFile file(appDataDirectory() + QStringLiteral("/crash.log"));
    if (file.open(QIODevice::ReadOnly | QIODevice::Text))
        dialog.setLogText(QString::fromUtf8(file.read(8 * 1024 * 1024)));
    connect(&dialog, &CrashReportDialog::sendRequested, this,
            [this](const QString &message, const QString &logs) {
                const AuthSessionPtr session = m_sessions ? m_sessions->currentSession()
                                                          : AuthSessionPtr();
                if (session == nullptr || m_authClient->backendUrl().isEmpty()) {
                    showStatus(tr("Hibajelentés küldéséhez jelentkezz be."));
                    return;
                }
                auto *manager = m_authClient->networkAccessManager();
                QNetworkRequest request(QUrl(m_authClient->backendUrl()
                                             + QStringLiteral("/api/v1/crash-reports")));
                request.setHeader(QNetworkRequest::ContentTypeHeader,
                                  QStringLiteral("application/json"));
                request.setRawHeader("Authorization",
                                     "Bearer " + session->access_token.toUtf8());
                QJsonObject object;
                object[QStringLiteral("message")] = message.left(4000);
                object[QStringLiteral("logs")] =
                    (m_launchLog + QLatin1Char('\n') + logs).left(256 * 1024);
                object[QStringLiteral("machine")] = QSysInfo::machineHostName();
                object[QStringLiteral("os")] = QSysInfo::prettyProductName();
                QNetworkReply *reply =
                    manager->post(request, QJsonDocument(object).toJson());
                connect(reply, &QNetworkReply::finished, this, [this, reply]() {
                    showStatus(reply->error() == QNetworkReply::NoError
                                   ? tr("Hibajelentés elküldve.")
                                   : tr("Hibajelentés küldése sikertelen."));
                    reply->deleteLater();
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
    if (m_statusLabel != nullptr)
        m_statusLabel->setText(message);
}

void LauncherWindow::showUpdateAvailable(const QString &version)
{
    showStatus(tr("Új verzió érhető el: %1").arg(version));
}

void LauncherWindow::showUpdateCheckFailed(const QString &reason)
{
    showStatus(tr("A frissítés-ellenőrzés nem sikerült. A launcher használható."));
    qWarning() << "update check failed:" << reason;
}

void LauncherWindow::populateServerMenu()
{
    m_serverMenu->clear();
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
    m_bannerLabel->setText(instance != nullptr ? instance->name() : tr("Minecraft"));

    const int count = m_instanceList != nullptr ? m_instanceList->count() : 0;
    m_serverButton->setVisible(count > 1);
    if (instance != nullptr) {
        m_serverButton->setText(instance->name());
        m_serverDetailLabel->setText(tr("%1 · %2").arg(instance->name(), instance->id()));
    } else {
        m_serverButton->setText(tr("Nincs szerver"));
        m_serverDetailLabel->setText(tr("Nincs játék példány. Hozz létre egyet az instances mappában."));
    }
    refreshJavaStatus();
    refreshLaunchUi();
    applyTier();
}

void LauncherWindow::refreshJavaStatus()
{
    if (m_javaStatusLabel == nullptr)
        return;
    if (!m_javaResolved) {
        m_javaPath = m_javaResolver ? m_javaResolver() : QString();
        m_javaResolved = true;
    }
    m_javaStatusLabel->setText(
        m_javaPath.isEmpty()
            ? tr("Nem található Java 21 vagy újabb.")
            : tr("Java rendben: %1")
                  .arg(PathDisplay::withSoftBreaks(QDir::toNativeSeparators(m_javaPath))));
    m_javaStatusLabel->setToolTip(m_javaPath.isEmpty()
                                      ? QString()
                                      : QDir::toNativeSeparators(m_javaPath));
}

void LauncherWindow::refreshLaunchUi()
{
    if (m_playButton == nullptr)
        return;
    const BaseInstance *instance = selectedInstance();
    QString reason;
    QString state = QStringLiteral("idle");
    if (m_launching) {
        reason = tr("Indítás folyamatban…");
        state = QStringLiteral("running");
    } else if (m_offline) {
        reason = tr("Offline módban nem indítható játék.");
        state = QStringLiteral("error");
    } else if (!isLoggedIn()) {
        reason = tr("Jelentkezz be az indításhoz.");
        state = QStringLiteral("error");
    } else if (m_instanceList == nullptr || m_instanceList->count() == 0) {
        reason = tr("Nincs játék példány, ezért nincs mit elindítani.");
        state = QStringLiteral("error");
    } else if (instance == nullptr) {
        reason = tr("Válassz szervert az indításhoz.");
    } else if (m_javaPath.isEmpty()) {
        reason = tr("Nem található Java 21 vagy újabb, ezért a játék nem indítható.");
        state = QStringLiteral("error");
    } else if (!m_lastLaunchError.isEmpty()) {
        reason = m_lastLaunchError;
        state = QStringLiteral("error");
    } else {
        reason = tr("Kész az indításra: %1").arg(instance->name());
    }

    const bool enabled = !m_launching && !m_javaPath.isEmpty() && instance != nullptr
                         && isLoggedIn() && !m_offline;
    m_playButton->setEnabled(enabled);
    m_playButton->setVisible(!m_launching);
    m_playProgress->setVisible(m_launching);
    m_launchStatusLabel->setText(reason);
    m_launchStatusLabel->setProperty("state", state);
    m_launchStatusLabel->style()->unpolish(m_launchStatusLabel);
    m_launchStatusLabel->style()->polish(m_launchStatusLabel);
}

void LauncherWindow::appendLaunchLog(const QString &line)
{
    m_launchLog += line + QLatin1Char('\n');
    if (m_hiddenLog != nullptr)
        m_hiddenLog->appendPlainText(line);
}

BaseInstance *LauncherWindow::selectedInstance() const
{
    if (m_instanceList == nullptr || m_selectedInstance < 0
        || m_selectedInstance >= m_instanceList->count())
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
    if (m_javaPath.isEmpty()) {
        refreshJavaStatus();
        if (m_javaPath.isEmpty()) {
            showLaunchFailure(tr("Nem található Java 21 vagy újabb."));
            return;
        }
    }
    persistJavaPath(instance, m_javaPath);

    m_launching = true;
    m_lastLaunchError.clear();
    m_launchLog.clear();
    m_playProgress->setValue(0);
    refreshLaunchUi();
    appendLaunchLog(tr("Indítás: %1").arg(instance->name()));

    auto target = std::make_shared<MinecraftTarget>();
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
    connect(m_launchTask, &LaunchTask::succeeded, this, [this]() {
        appendLaunchLog(tr("A játék elindult."));
        m_launching = false;
        if (m_launchTask != nullptr)
            m_launchTask->deleteLater();
        m_launchTask = nullptr;
        refreshLaunchUi();
        showStatus(tr("A játék elindult."));
    });
    connect(m_launchTask, &LaunchTask::failed, this, [this](const QString &reason) {
        appendLaunchLog(reason);
        showLaunchFailure(reason);
        m_launching = false;
        if (m_launchTask != nullptr)
            m_launchTask->deleteLater();
        m_launchTask = nullptr;
        refreshLaunchUi();
    });
    m_launchTask->start();
}

void LauncherWindow::onPlayClicked()
{
    if (m_launching || m_offline)
        return;
    const AuthSessionPtr session = m_sessions ? m_sessions->currentSession() : AuthSessionPtr();
    if (session == nullptr) {
        showLaunchFailure(tr("Nincs bejelentkezve."));
        return;
    }
    if (selectedInstance() == nullptr) {
        showLaunchFailure(tr("Nincs kiválasztott szerver."));
        return;
    }
    startLaunch(session);
}

void LauncherWindow::applyTier()
{
    const int w = this->width();
    m_tier = w < 720 ? Tier::Compact : (w >= 1200 ? Tier::Wide : Tier::Regular);
    const bool tiny = height() < 420;
    m_skinStage->setVisible(!tiny);
    m_nameTag->setVisible(!tiny);
    m_skinEditButton->setVisible(!tiny);
    m_rail->setVisible(m_tier != Tier::Compact);
    const int skinSize = m_tier == Tier::Compact ? 96 : (m_tier == Tier::Wide ? 180 : 140);
    m_skinStage->setFixedSize(skinSize, m_tier == Tier::Wide ? 250 : 200);
    const QSize playSize = m_tier == Tier::Compact
                               ? QSize(200, 48)
                               : (m_tier == Tier::Wide ? QSize(320, 60) : QSize(280, 56));
    m_playButton->setMinimumSize(playSize);
    m_playProgress->setFixedHeight(playSize.height());
    m_playProgress->setMinimumWidth(playSize.width());
    m_playProgress->setMaximumWidth(m_tier == Tier::Compact ? qMax(200, w * 60 / 100)
                                                            : playSize.width());
}

LauncherWindow::Tier LauncherWindow::hubTier() const
{
    // Derived from the current width instead of the cached value, so a caller
    // that resized the window before showing it still gets the right tier.
    const int w = width();
    return w < 720 ? Tier::Compact : (w >= 1200 ? Tier::Wide : Tier::Regular);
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
    rememberWindowGeometry();
    m_settings.theme = Theme::modeName(m_theme);
    (void)SettingsStore::save(m_settingsPath, m_settings);
    QMainWindow::closeEvent(event);
}

void LauncherWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    if (m_overlay != nullptr && centralWidget() != nullptr)
        m_overlay->setGeometry(centralWidget()->rect());
    applyTier();
}

void LauncherWindow::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event);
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
    if (event->key() == Qt::Key_Escape && isSettingsOpen()) {
        showSettings(false);
        event->accept();
        return;
    }
    QMainWindow::keyPressEvent(event);
}

bool LauncherWindow::nativeEvent(const QByteArray &eventType, void *message, qintptr *result)
{
#ifdef Q_OS_WIN
    if (eventType == "windows_generic_MSG") {
        MSG *msg = static_cast<MSG *>(message);
        switch (msg->message) {
        case WM_NCCALCSIZE:
            if (msg->wParam == TRUE) {
                if (result != nullptr)
                    *result = 0;
                return true;
            }
            break;
        case WM_NCHITTEST: {
            const QPoint local =
                mapFromGlobal(QPoint(GET_X_LPARAM(msg->lParam), GET_Y_LPARAM(msg->lParam)));
            const QRect titleRect(0, 0, width(), TitleBar::kHeight);
            if (local.y() >= 0 && local.y() < TitleBar::kHeight) {
                const int right = width();
                if (local.x() >= right - TitleBar::kButtonWidth)
                    *result = HTCLOSE;
                else if (local.x() >= right - 2 * TitleBar::kButtonWidth)
                    *result = HTMAXBUTTON;
                else if (local.x() >= right - 3 * TitleBar::kButtonWidth)
                    *result = HTMINBUTTON;
                else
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
            Q_UNUSED(titleRect);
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
