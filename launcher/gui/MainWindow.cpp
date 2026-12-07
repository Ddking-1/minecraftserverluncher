// SPDX-License-Identifier: GPL-3.0-only
#include "MainWindow.h"

#include "auth/BackendAuthClient.h"
#include "auth/SessionManager.h"
#include "auth/TokenStorage.h"
#include "core/CredentialRules.h"
#include "core/FriendlyError.h"
#include "core/InstanceList.h"
#include "core/PathDisplay.h"
#include "core/SystemMemory.h"
#include "core/Version.h"
#include "game/JavaDetector.h"
#include "gui/CrashReportDialog.h"
#include "launch/LaunchTask.h"
#include "minecraft/MinecraftInstance.h"
#include "ui/SkinPreviewWidget.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QListView>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QMessageBox>
#include <QNetworkRequest>
#include <QPlainTextEdit>
#include <QProcess>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QStackedWidget>
#include <QStyle>
#include <QSysInfo>

#include <QDir>
#include <QDirIterator>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QStatusBar>
#include <QSysInfo>
#include <QVBoxLayout>

namespace {

QString appDataDirectory()
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (dir.isEmpty())
        dir = QDir::homePath() + QStringLiteral("/.minecraftserverlauncher");
    return dir;
}

} // namespace

QString MainWindow::defaultSettingsPath()
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (dir.isEmpty())
        dir = QDir::homePath() + QStringLiteral("/.minecraftserverlauncher");
    return dir + QStringLiteral("/launcher.json");
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_settingsPath(defaultSettingsPath())
    , m_tokenStorage(std::make_unique<TokenStorage>(appDataDirectory()))
    , m_authClient(new BackendAuthClient(this))
    , m_sessions(new SessionManager(m_authClient, m_tokenStorage.get(), this))
    , m_javaResolver([] { return JavaDetector::detectJava24(); })
{
    m_allowedMaxMemoryMb = SystemMemory::allowedMaxMb();
    buildUi();
    loadSettings();
    loadStyleSheet();
    m_skinPreview->setAuthClient(m_authClient);
    updateAuthUi();
    attemptSessionRestore();
    // A first run has no instance: say so instead of showing an empty box with
    // a Play button that silently does nothing.
    refreshLaunchUi();
}

MainWindow::~MainWindow() = default;

void MainWindow::buildUi()
{
    // A small application shell: sidebar navigation on the left, one page at a
    // time on the right. This replaces the single long form where the account
    // fields, the memory slider and the Play button competed for the same
    // column.
    auto *central = new QWidget(this);
    central->setObjectName(QStringLiteral("centralWidget"));
    auto *root = new QHBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    m_pages = new QStackedWidget(central);
    m_pages->setObjectName(QStringLiteral("pageStack"));
    m_pages->addWidget(buildPlayPage());
    m_pages->addWidget(buildAccountPage());
    m_pages->addWidget(buildSettingsPage());
    m_pages->addWidget(buildToolsPage());

    root->addWidget(buildSidebar());
    root->addWidget(m_pages, 1);
    central->setLayout(root);
    setCentralWidget(central);

    m_statusLabel = new QLabel(tr("Kész"), this);
    m_statusLabel->setObjectName(QStringLiteral("statusLabel"));
    m_statusLabel->setWordWrap(true);
    statusBar()->addPermanentWidget(m_statusLabel);

    // Wiring that is not page-specific.
    connect(m_saveBackendButton, &QPushButton::clicked,
            this, &MainWindow::onSaveBackendUrl);
    connect(m_backendUrlEdit, &QLineEdit::returnPressed,
            this, &MainWindow::onSaveBackendUrl);
    connect(m_loginButton, &QPushButton::clicked,
            this, &MainWindow::onLoginClicked);
    connect(m_registerButton, &QPushButton::clicked,
            this, &MainWindow::onRegisterClicked);
    connect(m_logoutButton, &QPushButton::clicked,
            this, &MainWindow::onLogoutClicked);
    connect(m_skinPreview, &SkinPreviewWidget::skinUploadFinished,
            this, &MainWindow::onSkinUploadFinished);
    connect(m_ramSlider, &QSlider::valueChanged,
            this, &MainWindow::onRamSliderChanged);
    connect(m_newsButton, &QPushButton::clicked,
            this, &MainWindow::onNewsClicked);
    connect(m_crashButton, &QPushButton::clicked,
            this, &MainWindow::onCrashReportClicked);
    connect(m_importModpackButton, &QPushButton::clicked,
            this, &MainWindow::onImportModpackClicked);
    connect(m_playButton, &QPushButton::clicked,
            this, &MainWindow::onPlayClicked);
    connect(m_instanceView, &QListView::clicked,
            this, [this](const QModelIndex &) {
                // Picking another instance starts a new attempt: the previous
                // failure no longer describes what will happen.
                m_lastLaunchError.clear();
                refreshInstanceSelection();
                refreshLaunchUi();
            });

    connect(m_offlineModeCheckBox, &QCheckBox::toggled, this, [this](bool on) {
        if (m_busy)
            return; // never flip transport/auth state mid-request
        m_settings.offlineMode = on;
        (void)saveSettings();
        updateAuthUi();
        refreshLaunchUi();
        if (on) {
            const bool hadSession = m_sessions != nullptr && m_sessions->currentSession() != nullptr;
            showStatus(hadSession
                           ? tr("Offline mód bekapcsolva: a meglévő munkamenet inaktív, hálózati funkciók letiltva.")
                           : tr("Offline mód bekapcsolva: hálózati funkciók letiltva."));
        } else {
            showStatus(tr("Offline mód kikapcsolva."));
        }
    });

    showPage(Page::Play);
    setMinimumSize(900, 600);
}

QWidget *MainWindow::buildSidebar()
{
    auto *bar = new QWidget(this);
    bar->setObjectName(QStringLiteral("sidebar"));
    bar->setFixedWidth(196);
    auto *layout = new QVBoxLayout(bar);
    layout->setContentsMargins(16, 18, 16, 16);
    layout->setSpacing(4);

    auto *titleLabel = new QLabel(QStringLiteral("Minecraft"), bar);
    titleLabel->setObjectName(QStringLiteral("productTitleLabel"));
    auto *subtitleLabel = new QLabel(tr("privát szerver kliens"), bar);
    subtitleLabel->setObjectName(QStringLiteral("productSubtitleLabel"));
    layout->addWidget(titleLabel);
    layout->addWidget(subtitleLabel);
    layout->addSpacing(18);

    // One exclusive group, so exactly one page is ever marked as current.
    auto *group = new QButtonGroup(bar);
    group->setExclusive(true);

    const auto addNav = [&](Page page, const QString &text, const QString &name) {
        auto *button = new QPushButton(text, bar);
        button->setObjectName(name);
        button->setCheckable(true);
        button->setCursor(Qt::PointingHandCursor);
        button->setProperty("nav", true);
        group->addButton(button);
        layout->addWidget(button);
        m_navButtons.append(button);
        connect(button, &QPushButton::clicked, this, [this, page]() { showPage(page); });
        return button;
    };

    addNav(Page::Play, tr("Játék"), QStringLiteral("navPlayButton"));
    addNav(Page::Account, tr("Fiók"), QStringLiteral("navAccountButton"));
    addNav(Page::Settings, tr("Beállítások"), QStringLiteral("navSettingsButton"));
    addNav(Page::Tools, tr("Eszközök"), QStringLiteral("navToolsButton"));

    layout->addStretch(1);

    layout->addWidget(new QLabel(tr("Munkamenet"), bar));
    m_authStatusLabel = new QLabel(tr("Nincs bejelentkezve"), bar);
    m_authStatusLabel->setObjectName(QStringLiteral("authStatusLabel"));
    m_authStatusLabel->setWordWrap(true);
    m_authStatusLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_authStatusLabel);

    return bar;
}

QWidget *MainWindow::buildPlayPage()
{
    auto *page = new QWidget(this);
    page->setObjectName(QStringLiteral("playPage"));
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(24, 20, 24, 20);
    layout->setSpacing(12);

    auto *heading = new QLabel(tr("Játék"), page);
    heading->setObjectName(QStringLiteral("pageTitleLabel"));
    auto *subheading = new QLabel(tr("Válassz példányt, majd indítsd el a játékot."), page);
    subheading->setObjectName(QStringLiteral("pageSubtitleLabel"));
    layout->addWidget(heading);
    layout->addWidget(subheading);

    auto *playBox = new QGroupBox(tr("Példány"), page);
    playBox->setObjectName(QStringLiteral("playPanel"));
    auto *playLayout = new QVBoxLayout(playBox);
    playLayout->setSpacing(8);

    m_instanceView = new QListView(playBox);
    m_instanceView->setObjectName(QStringLiteral("instanceListView"));
    m_instanceView->setSelectionMode(QAbstractItemView::SingleSelection);
    m_instanceView->setUniformItemSizes(true);
    // The list is a picker, not the page: a bounded height keeps an empty or
    // short list from turning the page into a large void.
    m_instanceView->setMinimumHeight(132);
    m_instanceView->setMaximumHeight(248);

    m_instanceDetailLabel = new QLabel(playBox);
    m_instanceDetailLabel->setObjectName(QStringLiteral("instanceDetailLabel"));
    m_instanceDetailLabel->setWordWrap(true);
    m_instanceDetailLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);

    m_launchStatusLabel = new QLabel(playBox);
    m_launchStatusLabel->setObjectName(QStringLiteral("launchStatusLabel"));
    m_launchStatusLabel->setWordWrap(true);
    m_launchStatusLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    // The status label carries a state, not just text: the stylesheet keys the
    // error and running variants off this property.
    m_launchStatusLabel->setProperty("state", QStringLiteral("idle"));

    m_javaStatusLabel = new QLabel(playBox);
    m_javaStatusLabel->setObjectName(QStringLiteral("javaStatusLabel"));
    m_javaStatusLabel->setWordWrap(true);
    m_javaStatusLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);

    m_playButton = new QPushButton(tr("Játék indítása"), playBox);
    m_playButton->setObjectName(QStringLiteral("playButton"));
    m_playButton->setDefault(true);
    m_playButton->setMinimumHeight(44);
    m_playButton->setCursor(Qt::PointingHandCursor);
    m_playButton->setEnabled(false);
    // The primary action keeps its own width instead of spanning the window.
    m_playButton->setMaximumWidth(280);

    playLayout->addWidget(m_instanceView);
    playLayout->addWidget(m_instanceDetailLabel);
    playLayout->addWidget(m_launchStatusLabel);
    playLayout->addWidget(m_javaStatusLabel);
    playLayout->addWidget(m_playButton);

    auto *logBox = new QGroupBox(tr("Indítási napló"), page);
    logBox->setObjectName(QStringLiteral("launchLogPanel"));
    auto *logLayout = new QVBoxLayout(logBox);
    logLayout->setSpacing(8);
    m_launchLogView = new QPlainTextEdit(logBox);
    m_launchLogView->setObjectName(QStringLiteral("launchLogView"));
    m_launchLogView->setReadOnly(true);
    m_launchLogView->setPlaceholderText(tr("Az indítás lépései itt jelennek meg."));
    m_launchLogView->setMinimumHeight(120);
    logLayout->addWidget(m_launchLogView);

    // The log takes the remaining height: during a launch it is the part that
    // grows, while the instance panel stays a fixed, readable block.
    layout->addWidget(playBox);
    layout->addWidget(logBox, 1);
    return page;
}

QWidget *MainWindow::buildAccountPage()
{
    auto *page = new QWidget(this);
    page->setObjectName(QStringLiteral("accountPage"));
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(24, 20, 24, 20);
    layout->setSpacing(12);

    auto *heading = new QLabel(tr("Fiók"), page);
    heading->setObjectName(QStringLiteral("pageTitleLabel"));
    auto *subheading = new QLabel(tr("Jelentkezz be, regisztrálj, vagy kezeld a profilod."), page);
    subheading->setObjectName(QStringLiteral("pageSubtitleLabel"));
    layout->addWidget(heading);
    layout->addWidget(subheading);

    // Says why the forms are blocked when no backend is configured. A disabled
    // button with no explanation is a dead end.
    m_accountBackendHint = new QLabel(
        tr("A bejelentkezéshez előbb add meg a szerver címét a Beállítások oldalon."), page);
    m_accountBackendHint->setObjectName(QStringLiteral("accountBackendHint"));
    m_accountBackendHint->setWordWrap(true);
    layout->addWidget(m_accountBackendHint);

    // Shared feedback line for both forms: one place, so login and registration
    // cannot show two different errors at once.
    m_authMessageLabel = new QLabel(page);
    m_authMessageLabel->setObjectName(QStringLiteral("authMessageLabel"));
    m_authMessageLabel->setWordWrap(true);
    m_authMessageLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_authMessageLabel->hide();

    // The forms live in a fixed-width column instead of stretching across the
    // whole window: a 40-character text field on a 1600 px display is not a
    // form, it is a line. Left-aligned, so the eye follows one vertical axis.
    auto *column = new QWidget(page);
    column->setObjectName(QStringLiteral("accountColumn"));
    column->setMinimumWidth(420);
    column->setMaximumWidth(520);
    auto *columnLayout = new QVBoxLayout(column);
    columnLayout->setContentsMargins(0, 0, 0, 0);
    columnLayout->setSpacing(12);
    columnLayout->addWidget(m_authMessageLabel);

    m_accountStack = new QStackedWidget(page);
    m_accountStack->setObjectName(QStringLiteral("accountStack"));

    // --- page 0: login -------------------------------------------------------
    auto *loginPage = new QWidget(m_accountStack);
    auto *loginOuter = new QVBoxLayout(loginPage);
    loginOuter->setContentsMargins(0, 0, 0, 0);
    auto *loginBox = new QGroupBox(tr("Bejelentkezés"), loginPage);
    auto *loginLayout = new QFormLayout(loginBox);
    loginLayout->setSpacing(10);

    m_loginUserEdit = new QLineEdit(loginBox);
    m_loginUserEdit->setObjectName(QStringLiteral("loginUsernameEdit"));
    m_loginUserEdit->setPlaceholderText(tr("Felhasználónév"));
    m_loginUserEdit->setClearButtonEnabled(true);
    m_loginPassEdit = new QLineEdit(loginBox);
    m_loginPassEdit->setObjectName(QStringLiteral("loginPasswordEdit"));
    m_loginPassEdit->setEchoMode(QLineEdit::Password);
    m_loginPassEdit->setPlaceholderText(tr("Jelszó"));

    m_loginButton = new QPushButton(tr("Bejelentkezés"), loginBox);
    m_loginButton->setObjectName(QStringLiteral("loginButton"));
    m_loginButton->setDefault(true);
    m_loginButton->setMinimumHeight(36);
    // Not stretched over the whole field column: an action keeps the width of
    // its own label group.
    m_loginButton->setMaximumWidth(220);

    loginLayout->addRow(tr("Felhasználónév"), m_loginUserEdit);
    loginLayout->addRow(tr("Jelszó"), m_loginPassEdit);
    loginLayout->addRow(QString(), m_loginButton);

    auto *toRegister = new QPushButton(tr("Még nincs fiókod? Regisztráció"), loginBox);
    toRegister->setObjectName(QStringLiteral("showRegisterButton"));
    toRegister->setFlat(true);
    toRegister->setCursor(Qt::PointingHandCursor);
    toRegister->setProperty("link", true);
    connect(toRegister, &QPushButton::clicked, this, [this]() {
        clearAuthMessage();
        m_accountStack->setCurrentIndex(1);
        m_registerUserEdit->setFocus();
    });
    loginLayout->addRow(QString(), toRegister);
    loginOuter->addWidget(loginBox);
    loginOuter->addStretch(1);

    connect(m_loginPassEdit, &QLineEdit::returnPressed,
            this, &MainWindow::onLoginClicked);
    connect(m_loginUserEdit, &QLineEdit::returnPressed,
            this, [this]() { m_loginPassEdit->setFocus(); });

    // --- page 1: registration ------------------------------------------------
    auto *registerPage = new QWidget(m_accountStack);
    auto *registerOuter = new QVBoxLayout(registerPage);
    registerOuter->setContentsMargins(0, 0, 0, 0);
    auto *registerBox = new QGroupBox(tr("Regisztráció"), registerPage);
    auto *registerLayout = new QFormLayout(registerBox);
    registerLayout->setSpacing(10);

    m_registerUserEdit = new QLineEdit(registerBox);
    m_registerUserEdit->setObjectName(QStringLiteral("registerUsernameEdit"));
    m_registerUserEdit->setPlaceholderText(tr("pl. Steve_01"));
    m_registerUserEdit->setClearButtonEnabled(true);
    m_registerPassEdit = new QLineEdit(registerBox);
    m_registerPassEdit->setObjectName(QStringLiteral("registerPasswordEdit"));
    m_registerPassEdit->setEchoMode(QLineEdit::Password);
    m_registerPassEdit->setPlaceholderText(tr("Legalább 8 karakter"));
    m_registerPass2Edit = new QLineEdit(registerBox);
    m_registerPass2Edit->setObjectName(QStringLiteral("registerPasswordAgainEdit"));
    m_registerPass2Edit->setEchoMode(QLineEdit::Password);
    m_registerPass2Edit->setPlaceholderText(tr("Jelszó újra"));

    m_registerButton = new QPushButton(tr("Fiók létrehozása"), registerBox);
    m_registerButton->setObjectName(QStringLiteral("registerButton"));
    m_registerButton->setMinimumHeight(36);
    m_registerButton->setMaximumWidth(220);

    registerLayout->addRow(tr("Felhasználónév"), m_registerUserEdit);
    registerLayout->addRow(tr("Jelszó"), m_registerPassEdit);
    registerLayout->addRow(tr("Jelszó újra"), m_registerPass2Edit);
    registerLayout->addRow(QString(), m_registerButton);

    auto *toLogin = new QPushButton(tr("Már van fiókod? Bejelentkezés"), registerBox);
    toLogin->setObjectName(QStringLiteral("showLoginButton"));
    toLogin->setFlat(true);
    toLogin->setCursor(Qt::PointingHandCursor);
    toLogin->setProperty("link", true);
    connect(toLogin, &QPushButton::clicked, this, [this]() {
        clearAuthMessage();
        m_accountStack->setCurrentIndex(0);
        m_loginPassEdit->setFocus();
    });
    registerLayout->addRow(QString(), toLogin);
    registerOuter->addWidget(registerBox);
    registerOuter->addStretch(1);

    connect(m_registerPass2Edit, &QLineEdit::returnPressed,
            this, &MainWindow::onRegisterClicked);

    // --- page 2: profile -----------------------------------------------------
    auto *profilePage = new QWidget(m_accountStack);
    auto *profileLayout = new QVBoxLayout(profilePage);
    profileLayout->setContentsMargins(0, 0, 0, 0);
    profileLayout->setSpacing(12);

    auto *profileBox = new QGroupBox(tr("Profil"), profilePage);
    auto *profileBoxLayout = new QVBoxLayout(profileBox);
    profileBoxLayout->setSpacing(10);
    m_accountSummaryLabel = new QLabel(profileBox);
    m_accountSummaryLabel->setObjectName(QStringLiteral("accountSummaryLabel"));
    m_accountSummaryLabel->setWordWrap(true);
    m_accountSummaryLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_logoutButton = new QPushButton(tr("Kijelentkezés"), profileBox);
    m_logoutButton->setObjectName(QStringLiteral("logoutButton"));
    profileBoxLayout->addWidget(m_accountSummaryLabel);
    profileBoxLayout->addWidget(m_logoutButton);

    auto *skinBox = new QGroupBox(tr("Skin"), profilePage);
    auto *skinLayout = new QVBoxLayout(skinBox);
    m_skinPreview = new SkinPreviewWidget(skinBox);
    m_skinPreview->setObjectName(QStringLiteral("skinPreview"));
    skinLayout->addWidget(m_skinPreview);

    profileLayout->addWidget(profileBox);
    profileLayout->addWidget(skinBox, 1);

    m_accountStack->addWidget(loginPage);
    m_accountStack->addWidget(registerPage);
    m_accountStack->addWidget(profilePage);
    m_accountStack->setCurrentIndex(0);
    columnLayout->addWidget(m_accountStack, 1);

    // Left rail plus a stretch on the right: the column keeps its width on a
    // wide window instead of being centred in empty space.
    auto *row = new QHBoxLayout();
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);
    row->addWidget(column, 0);
    row->addStretch(1);
    layout->addLayout(row, 1);

    return page;
}

QWidget *MainWindow::buildSettingsPage()
{
    auto *page = new QWidget(this);
    page->setObjectName(QStringLiteral("settingsPage"));
    auto *outer = new QVBoxLayout(page);
    outer->setContentsMargins(24, 20, 24, 20);
    outer->setSpacing(12);

    auto *heading = new QLabel(tr("Beállítások"), page);
    heading->setObjectName(QStringLiteral("pageTitleLabel"));
    auto *subheading = new QLabel(tr("Szerver, memória és offline mód."), page);
    subheading->setObjectName(QStringLiteral("pageSubtitleLabel"));
    outer->addWidget(heading);
    outer->addWidget(subheading);

    // The settings page can be taller than a small window, so it scrolls
    // instead of squeezing the inputs.
    auto *scroll = new QScrollArea(page);
    scroll->setObjectName(QStringLiteral("settingsScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto *content = new QWidget(scroll);
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 8, 0);
    layout->setSpacing(12);

    // Settings are tall and narrow, like every preferences form: full-width
    // inputs and a slider stretched across a 1600 px window are unreadable.
    auto *column = new QWidget(content);
    column->setObjectName(QStringLiteral("settingsColumn"));
    // Minimum as well as maximum: with only a maximum the column collapses to
    // its content hint and the URL field is clipped to a few characters.
    column->setMinimumWidth(520);
    column->setMaximumWidth(620);
    auto *settingsLayout = new QVBoxLayout(column);
    settingsLayout->setContentsMargins(0, 0, 0, 0);
    settingsLayout->setSpacing(12);

    auto *backendBox = new QGroupBox(tr("Szerver"), content);
    backendBox->setObjectName(QStringLiteral("backendPanel"));
    auto *backendLayout = new QVBoxLayout(backendBox);
    backendLayout->setSpacing(8);
    auto *backendHint = new QLabel(
        tr("A backend címe, ahová a launcher bejelentkezik (https://…)."), backendBox);
    backendHint->setObjectName(QStringLiteral("fieldHintLabel"));
    backendHint->setWordWrap(true);
    m_backendUrlEdit = new QLineEdit(backendBox);
    m_backendUrlEdit->setObjectName(QStringLiteral("backendUrlEdit"));
    m_backendUrlEdit->setPlaceholderText(QStringLiteral("https://api.example.com"));
    m_backendUrlEdit->setClearButtonEnabled(true);
    m_saveBackendButton = new QPushButton(tr("Mentés"), backendBox);
    m_saveBackendButton->setObjectName(QStringLiteral("saveBackendButton"));
    auto *backendRow = new QHBoxLayout();
    backendRow->setSpacing(8);
    backendRow->addWidget(m_backendUrlEdit, 1);
    backendRow->addWidget(m_saveBackendButton);
    backendLayout->addWidget(backendHint);
    backendLayout->addLayout(backendRow);

    auto *ramBox = new QGroupBox(tr("Memória"), content);
    ramBox->setObjectName(QStringLiteral("memoryPanel"));
    auto *ramOuter = new QVBoxLayout(ramBox);
    ramOuter->setSpacing(8);
    auto *ramLayout = new QHBoxLayout();
    ramLayout->setSpacing(12);
    m_ramSlider = new QSlider(Qt::Horizontal, ramBox);
    m_ramSlider->setObjectName(QStringLiteral("ramSlider"));
    // The upper bound comes from the machine, not from a fixed 64 GB guess.
    m_ramSlider->setRange(SystemMemory::kMinMb, m_allowedMaxMemoryMb);
    m_ramSlider->setValue(m_settings.maxMemoryMb);
    m_ramSlider->setSingleStep(256);
    m_ramSlider->setPageStep(512);
    m_ramSlider->setToolTip(tr("A játéknak adott memória. A felső korlát a gép memóriája "
                               "mínusz %1, amit a rendszernek hagyunk.")
                                .arg(formatMb(SystemMemory::kReservedMb)));
    m_ramLabel = new QLabel(tr("4096"), ramBox);
    m_ramLabel->setObjectName(QStringLiteral("ramValueLabel"));
    m_ramLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_ramLabel->setMinimumWidth(64);
    ramLayout->addWidget(m_ramSlider, 1);
    ramLayout->addWidget(m_ramLabel);
    ramOuter->addLayout(ramLayout);

    // Short, plain-language statistics: what the machine has, what we allow.
    m_ramInfoLabel = new QLabel(ramBox);
    m_ramInfoLabel->setObjectName(QStringLiteral("ramInfoLabel"));
    m_ramInfoLabel->setWordWrap(true);
    m_ramInfoLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    ramOuter->addWidget(m_ramInfoLabel);
    updateRamInfo();

    auto *modeBox = new QGroupBox(tr("Kapcsolók"), content);
    auto *modeLayout = new QVBoxLayout(modeBox);
    modeLayout->setSpacing(8);
    m_offlineModeCheckBox = new QCheckBox(tr("Offline mód"), modeBox);
    m_offlineModeCheckBox->setObjectName(QStringLiteral("offlineModeCheckBox"));
    m_offlineModeCheckBox->setToolTip(
        tr("Hálózati funkciók (bejelentkezés, skin, hírek) kikapcsolása."));
    // A check box stretched across the panel puts its focus rectangle around
    // empty space; it keeps the width of its label.
    auto *offlineRow = new QHBoxLayout();
    offlineRow->setContentsMargins(0, 0, 0, 0);
    offlineRow->addWidget(m_offlineModeCheckBox, 0);
    offlineRow->addStretch(1);
    modeLayout->addLayout(offlineRow);

    settingsLayout->addWidget(backendBox);
    settingsLayout->addWidget(ramBox);
    settingsLayout->addWidget(modeBox);

    // Left-aligned with a trailing stretch, so the column keeps its width.
    auto *row = new QHBoxLayout();
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);
    row->addWidget(column, 0);
    row->addStretch(1);
    layout->addLayout(row);
    layout->addStretch(1);

    scroll->setWidget(content);
    outer->addWidget(scroll, 1);
    return page;
}

QWidget *MainWindow::buildToolsPage()
{
    auto *page = new QWidget(this);
    page->setObjectName(QStringLiteral("toolsPage"));
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(24, 20, 24, 20);
    layout->setSpacing(12);

    auto *heading = new QLabel(tr("Eszközök"), page);
    heading->setObjectName(QStringLiteral("pageTitleLabel"));
    auto *subheading = new QLabel(tr("Hírek, hibajelentés és modpack import."), page);
    subheading->setObjectName(QStringLiteral("pageSubtitleLabel"));
    layout->addWidget(heading);
    layout->addWidget(subheading);

    auto *actionBox = new QGroupBox(tr("Műveletek"), page);
    actionBox->setObjectName(QStringLiteral("toolsPanel"));
    // Panels size to their content; a group box stretched across the window
    // reads as an empty container, not as a tool.
    actionBox->setMaximumWidth(420);
    auto *actionLayout = new QVBoxLayout(actionBox);
    actionLayout->setSpacing(8);
    m_newsButton = new QPushButton(tr("Hírek"), actionBox);
    m_newsButton->setObjectName(QStringLiteral("newsButton"));
    m_crashButton = new QPushButton(tr("Crash jelentés"), actionBox);
    m_crashButton->setObjectName(QStringLiteral("crashButton"));
    m_importModpackButton = new QPushButton(tr("Modpack import"), actionBox);
    m_importModpackButton->setObjectName(QStringLiteral("importModpackButton"));
    // Action buttons sit on one vertical axis at a readable width.
    for (QPushButton *button : {m_newsButton, m_crashButton, m_importModpackButton})
        button->setMaximumWidth(280);
    actionLayout->addWidget(m_newsButton);
    actionLayout->addWidget(m_crashButton);
    actionLayout->addWidget(m_importModpackButton);

    auto *infoBox = new QGroupBox(tr("Névjegy"), page);
    infoBox->setObjectName(QStringLiteral("aboutPanel"));
    infoBox->setMaximumWidth(420);
    auto *infoLayout = new QVBoxLayout(infoBox);
    auto *versionLabel = new QLabel(
        tr("Verzió: %1 (%2)").arg(QLatin1String(LauncherVersion::kVersion),
                                  QLatin1String(LauncherVersion::kBuildInfo)),
        infoBox);
    versionLabel->setObjectName(QStringLiteral("aboutVersionLabel"));
    auto *deviceLabel = new QLabel(tr("Eszköz: %1").arg(deviceName()), infoBox);
    deviceLabel->setObjectName(QStringLiteral("aboutDeviceLabel"));
    deviceLabel->setWordWrap(true);
    infoLayout->addWidget(versionLabel);
    infoLayout->addWidget(deviceLabel);

    layout->addWidget(actionBox);
    layout->addWidget(infoBox);
    layout->addStretch(1);
    return page;
}

void MainWindow::showPage(Page page)
{
    if (m_pages == nullptr)
        return;
    const int index = static_cast<int>(page);
    if (index < 0 || index >= m_pages->count())
        return;
    m_pages->setCurrentIndex(index);
    for (int i = 0; i < m_navButtons.size(); ++i)
        m_navButtons.at(i)->setChecked(i == index);
}

MainWindow::Page MainWindow::currentPage() const
{
    if (m_pages == nullptr)
        return Page::Play;
    const int index = m_pages->currentIndex();
    if (index < 0 || index > static_cast<int>(Page::Tools))
        return Page::Play;
    return static_cast<Page>(index);
}

void MainWindow::setAuthMessage(const QString &message, bool isError)
{
    if (m_authMessageLabel == nullptr)
        return;
    m_authMessageLabel->setText(message);
    m_authMessageLabel->setProperty("state",
                                    isError ? QStringLiteral("error") : QStringLiteral("ok"));
    m_authMessageLabel->style()->unpolish(m_authMessageLabel);
    m_authMessageLabel->style()->polish(m_authMessageLabel);
    m_authMessageLabel->setVisible(!message.isEmpty());
}

void MainWindow::clearAuthMessage()
{
    setAuthMessage(QString(), false);
    if (m_authMessageLabel != nullptr)
        m_authMessageLabel->hide();
}

void MainWindow::loadSettings()
{
    SettingsStore::Settings loaded;
    if (SettingsStore::load(m_settingsPath, loaded))
        m_settings = loaded;
    else
        m_settings = SettingsStore::defaults();

    // A hand-edited launcher.json (or a settings file copied from a bigger
    // machine) must not ask for more memory than this computer has.
    const int requestedMemoryMb = m_settings.maxMemoryMb;
    m_settings.maxMemoryMb = SystemMemory::clampToAllowed(requestedMemoryMb, m_allowedMaxMemoryMb);
    if (m_settings.maxMemoryMb != requestedMemoryMb) {
        (void)saveSettings();
        const int totalMb = SystemMemory::totalPhysicalMb();
        if (totalMb > 0) {
            showStatus(tr("A mentett %1 memória-beállítás túl nagy ehhez a géphez: összesen %2 memória "
                          "van, ebből %3 a rendszernek van fenntartva, így legfeljebb %4 engedélyezett. "
                          "A beállítást a biztonságos maximumra állítottuk.")
                           .arg(formatMb(requestedMemoryMb), formatMb(totalMb),
                                formatMb(SystemMemory::kReservedMb),
                                formatMb(m_settings.maxMemoryMb)));
        } else {
            showStatus(tr("A mentett %1 memória-beállítás érvénytelen volt, ezért %2-re módosítottuk.")
                           .arg(formatMb(requestedMemoryMb), formatMb(m_settings.maxMemoryMb)));
        }
    }

    m_backendUrlEdit->setText(m_settings.backendUrl);
    // Remember the last account in the login form so a returning player does
    // not retype it. The password field is always empty.
    if (!m_settings.username.isEmpty() && m_loginUserEdit->text().isEmpty())
        m_loginUserEdit->setText(m_settings.username);
    if (m_ramSlider != nullptr)
        m_ramSlider->setValue(m_settings.maxMemoryMb);
    if (m_ramLabel != nullptr)
        m_ramLabel->setText(QString::number(m_settings.maxMemoryMb));
    updateRamInfo();
    if (m_offlineModeCheckBox != nullptr)
        m_offlineModeCheckBox->setChecked(m_settings.offlineMode);
    if (m_settings.backendUrl.isEmpty())
        return;

    m_authClient->setBackendUrl(m_settings.backendUrl);
    if (m_authClient->backendUrl().isEmpty()) {
        showStatus(tr("A mentett backend URL érvénytelen. Add meg újra."));
        return;
    }
    // Show the normalized URL (no trailing slash, no path).
    m_backendUrlEdit->setText(m_authClient->backendUrl());
}

bool MainWindow::saveSettings()
{
    return SettingsStore::save(m_settingsPath, m_settings);
}

void MainWindow::loadStyleSheet()
{
    // The stylesheet ships inside the binary as a Qt resource (see
    // launcher/resources/launcher.qss and launcher/resources.qrc), so there is
    // no runtime file to lose next to the executable.
    QFile styleFile(QStringLiteral(":/launcher/launcher.qss"));
    if (!styleFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "Launcher stylesheet resource is missing; the window will look unstyled";
        return;
    }
    setStyleSheet(QString::fromUtf8(styleFile.readAll()));
}

void MainWindow::updateAuthUi()
{
    const AuthSessionPtr session =
        m_sessions != nullptr ? m_sessions->currentSession() : AuthSessionPtr();
    const bool loggedIn = session != nullptr;

    m_authStatusLabel->setText(loggedIn
        ? tr("Bejelentkezve: %1").arg(session->username)
        : tr("Nincs bejelentkezve"));

    const bool hasBackend = m_authClient != nullptr && !m_authClient->backendUrl().isEmpty();
    const bool offline = m_settings.offlineMode;
    m_backendUrlEdit->setEnabled(!loggedIn && !m_busy && !offline);
    m_saveBackendButton->setEnabled(!loggedIn && !m_busy && !offline);

    // The account page shows one of three states: the login form, the
    // registration form, or the profile of the signed-in account. The decision
    // lives here so the sidebar caption and the page cannot disagree.
    if (m_accountStack != nullptr) {
        if (loggedIn)
            m_accountStack->setCurrentIndex(2);
        else if (m_accountStack->currentIndex() == 2)
            m_accountStack->setCurrentIndex(0);
    }

    m_loginButton->setEnabled(!loggedIn && !m_busy && hasBackend && !offline);
    m_registerButton->setEnabled(!loggedIn && !m_busy && hasBackend && !offline);
    if (m_accountBackendHint != nullptr)
        m_accountBackendHint->setVisible(!loggedIn && (!hasBackend || offline));
    m_logoutButton->setEnabled(loggedIn && !m_busy);
    m_loginUserEdit->setEnabled(!loggedIn && !m_busy && !offline);
    m_loginPassEdit->setEnabled(!loggedIn && !m_busy && !offline);
    m_registerUserEdit->setEnabled(!loggedIn && !m_busy && !offline);
    m_registerPassEdit->setEnabled(!loggedIn && !m_busy && !offline);
    m_registerPass2Edit->setEnabled(!loggedIn && !m_busy && !offline);
    if (loggedIn && m_accountSummaryLabel != nullptr)
        m_accountSummaryLabel->setText(tr("Bejelentkezve: %1").arg(session->username));

    // Offline mode must actually disable network-backed features, not just the
    // login button: skin upload requires a live backend session.
    m_skinPreview->setEnabled(loggedIn && !offline);
    if (m_offlineModeCheckBox != nullptr)
        m_offlineModeCheckBox->setEnabled(!m_busy);

    // The launch panel depends on the same session/offline state; refresh it
    // from this single place so the two panels cannot disagree.
    refreshLaunchUi();
}

void MainWindow::setBusy(bool busy)
{
    m_busy = busy;
    updateAuthUi();
}

void MainWindow::attemptSessionRestore()
{
    if (m_settings.offlineMode) {
        showStatus(tr("Offline mód: munkamenet-visszaállítás kihagyva."));
        return;
    }
    if (m_settings.username.isEmpty())
        return;
    if (m_authClient->backendUrl().isEmpty()) {
        showStatus(tr("A mentett munkamenethez nincs érvényes backend URL. Add meg a backend "
                      "URL-t, majd jelentkezz be újra."));
        return;
    }

    m_sessions->restore(m_settings.username, [this](bool ok, const QString &error) {
        if (!ok) {
            qWarning() << "Session restore failed:" << error;
            showStatus(tr("A munkamenet visszaállítása sikertelen: %1")
                           .arg(FriendlyError::explain(error)));
        } else {
            showStatus(tr("Munkamenet visszaállítva: %1").arg(m_settings.username));
        }
        updateAuthUi();
    });
}

void MainWindow::onSaveBackendUrl()
{
    if (m_sessions->currentSession() != nullptr) {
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
        showStatus(tr("Érvénytelen backend URL. HTTPS kötelező; http:// csak localhost/127.0.0.1 esetén engedett."));
        return;
    }

    m_settings.backendUrl = m_authClient->backendUrl();
    m_backendUrlEdit->setText(m_settings.backendUrl);
    if (!saveSettings()) {
        showStatus(tr("A backend URL érvényes, de a beállítások mentése sikertelen. Ellenőrizd, "
                      "hogy a launcher mappája írható-e."));
        return;
    }
    showStatus(tr("Backend URL mentve: %1").arg(m_settings.backendUrl));
    updateAuthUi();
}

void MainWindow::onLoginClicked()
{
    if (m_settings.offlineMode) {
        setAuthMessage(tr("Offline módban nem lehet bejelentkezni."), true);
        return;
    }
    if (m_authClient->backendUrl().isEmpty()) {
        setAuthMessage(tr("Előbb add meg és mentsd a backend URL-t a Beállítások oldalon."), true);
        return;
    }

    const QString username = m_loginUserEdit->text().trimmed();
    const QString password = m_loginPassEdit->text();
    if (!CredentialRules::isValidUsername(username)) {
        setAuthMessage(tr("A felhasználónév 3-32 karakter lehet (betű, szám, '-' vagy '_')."), true);
        return;
    }
    if (!CredentialRules::isValidPassword(password)) {
        setAuthMessage(tr("A jelszó legalább 8 karakter legyen."), true);
        return;
    }

    clearAuthMessage();
    setBusy(true);
    showStatus(tr("Bejelentkezés: %1...").arg(username));
    m_sessions->login(username, password, deviceId(), deviceName(),
                      [this, username](bool ok, const QString &error) {
                          setBusy(false);
                          if (!ok) {
                              qWarning() << "Login failed:" << error;
                              const QString message =
                                  tr("Bejelentkezés sikertelen: %1")
                                      .arg(FriendlyError::explain(error));
                              setAuthMessage(message, true);
                              showStatus(message);
                              return;
                          }
                          m_loginPassEdit->clear();
                          m_settings.username = username;
                          if (!saveSettings())
                              showStatus(tr("Bejelentkezve, de a beállítások mentése sikertelen. "
                                            "Ellenőrizd, hogy a launcher mappája írható-e."));
                          else
                              showStatus(tr("Bejelentkezve: %1").arg(username));
                          setAuthMessage(tr("Sikeres bejelentkezés: %1").arg(username), false);
                          updateAuthUi();
                      });
}

void MainWindow::onRegisterClicked()
{
    if (m_settings.offlineMode) {
        setAuthMessage(tr("Offline módban nem lehet fiókot létrehozni."), true);
        return;
    }
    if (m_authClient->backendUrl().isEmpty()) {
        setAuthMessage(tr("Előbb add meg és mentsd a backend URL-t a Beállítások oldalon."), true);
        return;
    }

    const QString username = m_registerUserEdit->text().trimmed();
    const QString password = m_registerPassEdit->text();
    const QString again = m_registerPass2Edit->text();
    if (!CredentialRules::isValidUsername(username)) {
        setAuthMessage(tr("A felhasználónév 3-32 karakter lehet (betű, szám, '-' vagy '_')."), true);
        return;
    }
    if (!CredentialRules::isValidPassword(password)) {
        setAuthMessage(tr("A jelszó legalább 8 karakter legyen."), true);
        return;
    }
    // Catching a typo here is cheaper than a failed registration request.
    if (password != again) {
        setAuthMessage(tr("A két jelszó nem egyezik. Írd be újra mindkettőt."), true);
        m_registerPass2Edit->clear();
        m_registerPass2Edit->setFocus();
        return;
    }

    clearAuthMessage();
    setBusy(true);
    showStatus(tr("Fiók létrehozása: %1...").arg(username));
    m_sessions->registerAccount(username, password, deviceId(), deviceName(),
                                [this, username](bool ok, const QString &error) {
                                    setBusy(false);
                                    if (!ok) {
                                        qWarning() << "Registration failed:" << error;
                                        const QString message =
                                            tr("Regisztráció sikertelen: %1")
                                                .arg(FriendlyError::explain(error));
                                        setAuthMessage(message, true);
                                        showStatus(message);
                                        return;
                                    }
                                    m_registerPassEdit->clear();
                                    m_registerPass2Edit->clear();
                                    m_settings.username = username;
                                    if (!saveSettings())
                                        showStatus(tr("Fiók létrehozva, de a beállítások mentése "
                                                      "sikertelen. Ellenőrizd, hogy a launcher "
                                                      "mappája írható-e."));
                                    else
                                        showStatus(tr("Fiók létrehozva: %1").arg(username));
                                    setAuthMessage(tr("Fiók létrehozva: %1").arg(username), false);
                                    updateAuthUi();
                                });
}


void MainWindow::onLogoutClicked()
{
    setBusy(true);
    m_sessions->logout([this](bool ok, const QString &error) {
        setBusy(false);
        m_settings.username.clear();
        if (!saveSettings())
            showStatus(tr("Kijelentkezve, de a beállítások mentése sikertelen. Ellenőrizd, hogy "
                          "a launcher mappája írható-e."));
        else if (ok)
            showStatus(tr("Kijelentkezve."));
        else {
            qWarning() << "Logout failed:" << error;
            showStatus(tr("A szerveroldali kijelentkezés nem sikerült; a helyi munkamenet "
                          "törölve (%1).")
                           .arg(FriendlyError::explain(error)));
        }
        updateAuthUi();
    });
}

void MainWindow::onSkinUploadFinished(bool success, const QString &skinId, const QString &error)
{
    if (success) {
        showStatus(tr("Skin sikeresen frissítve (ID: %1)").arg(skinId));
        statusBar()->showMessage(tr("Skin feltöltés sikeres"), 5000);
        return;
    }

    if (error.isEmpty()) {
        showStatus(tr("Skin feltöltés sikertelen: %1")
                       .arg(FriendlyError::explain(QStringLiteral("skin upload failed"))));
    } else {
        qWarning() << "Skin upload failed:" << error;
        showStatus(tr("Skin feltöltés sikertelen: %1").arg(FriendlyError::explain(error)));
    }
    statusBar()->showMessage(tr("Skin feltöltés sikertelen"), 5000);
}

QString MainWindow::formatMb(int mb)
{
    if (mb <= 0)
        return QStringLiteral("?");
    if (mb % 1024 == 0)
        return tr("%1 GB").arg(mb / 1024);
    return tr("%1 GB").arg(QLocale().toString(mb / 1024.0, 'f', 1));
}

void MainWindow::updateRamInfo()
{
    if (m_ramInfoLabel == nullptr)
        return;

    const int totalMb = SystemMemory::totalPhysicalMb();
    const int selectedMb = m_settings.maxMemoryMb;
    const int allowedMb = m_allowedMaxMemoryMb;

    if (totalMb > 0) {
        m_ramInfoLabel->setText(
            tr("Gép memóriája: %1 · ebből legfeljebb %2 engedélyezett (%3 a rendszernek fenntartva) "
               "· beállítva: %4")
                .arg(formatMb(totalMb), formatMb(allowedMb),
                     formatMb(SystemMemory::kReservedMb), formatMb(selectedMb)));
    } else {
        // Unknown machine: do not pretend to know the size, keep it honest.
        m_ramInfoLabel->setText(
            tr("A gép memóriája nem állapítható meg, ezért a biztonságos maximum %1 · beállítva: %2")
                .arg(formatMb(allowedMb), formatMb(selectedMb)));
    }
}

void MainWindow::onRamSliderChanged(int value)
{
    const int clamped = SystemMemory::clampToAllowed(value, m_allowedMaxMemoryMb);
    if (clamped != value) {
        QSignalBlocker blocker(m_ramSlider);
        m_ramSlider->setValue(clamped);
        const int totalMb = SystemMemory::totalPhysicalMb();
        if (totalMb > 0) {
            showStatus(tr("Legfeljebb %1 memória engedélyezett ezen a gépen: %2 rendszer memória, "
                          "ebből %3 a rendszernek van fenntartva. A beállítást a maximumra állítottuk.")
                           .arg(formatMb(clamped), formatMb(totalMb),
                                formatMb(SystemMemory::kReservedMb)));
        } else {
            showStatus(tr("Legfeljebb %1 memória engedélyezett. A beállítást a maximumra állítottuk.")
                           .arg(formatMb(clamped)));
        }
    }

    m_settings.maxMemoryMb = clamped;
    if (m_ramLabel != nullptr)
        m_ramLabel->setText(QString::number(clamped));
    updateRamInfo();
    (void)saveSettings();
}

void MainWindow::onNewsClicked()
{
    if (m_settings.offlineMode) {
        showStatus(tr("Offline módban a hírek nem tölthetők be."));
        return;
    }
    if (m_authClient == nullptr || m_authClient->backendUrl().isEmpty()) {
        showStatus(tr("Előbb add meg a backend URL-t."));
        return;
    }
    // Reentrancy guard.
    if (m_newsButton != nullptr && !m_newsButton->isEnabled())
        return;
    if (m_newsButton != nullptr)
        m_newsButton->setEnabled(false);

    auto *nam = new QNetworkAccessManager(this);
    QNetworkRequest req(QUrl(m_authClient->backendUrl() + QStringLiteral("/api/v1/news")));
    req.setTransferTimeout(15000);
    QNetworkReply *reply = nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, nam]() {
        if (reply->error() == QNetworkReply::NoError) {
            // Bound the response so a hostile/huge payload cannot hang the UI.
            constexpr qint64 kMaxNewsBytes = 512 * 1024;
            constexpr int kMaxItems = 20;
            constexpr int kMaxFieldChars = 500;
            const QByteArray payload = reply->read(kMaxNewsBytes);
            QJsonParseError parseError{};
            const QJsonDocument doc = QJsonDocument::fromJson(payload, &parseError);
            if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
                showStatus(tr("Hírek betöltése sikertelen: %1")
                               .arg(FriendlyError::explain(QStringLiteral("invalid response"))));
                if (m_newsButton != nullptr)
                    m_newsButton->setEnabled(true);
                reply->deleteLater();
                nam->deleteLater();
                return;
            }
            QString text;
            const QJsonArray items = doc.object().value(QStringLiteral("items")).toArray();
            for (const QJsonValue &v : items) {
                if (text.size() > kMaxNewsBytes || text.count(QChar('\n')) > kMaxItems * 3)
                    break;
                const QJsonObject o = v.toObject();
                QString title = o.value(QStringLiteral("title")).toString();
                QString body = o.value(QStringLiteral("body")).toString();
                title.truncate(kMaxFieldChars);
                body.truncate(kMaxFieldChars);
                text += QStringLiteral("• %1\n%2\n\n").arg(title, body);
            }
            if (text.isEmpty())
                text = tr("Nincs új hír.");
            // Render as plain text: a hostile title must not be interpreted as HTML.
            QMessageBox box(QMessageBox::Information, tr("Hírek"), text,
                            QMessageBox::Ok, this);
            box.setTextFormat(Qt::PlainText);
            (void)box.exec();
            showStatus(tr("Hírek betöltve."));
        } else {
            qWarning() << "News load failed:" << reply->errorString();
            showStatus(tr("Hírek betöltése sikertelen: %1")
                           .arg(FriendlyError::explain(reply->errorString())));
        }
        if (m_newsButton != nullptr)
            m_newsButton->setEnabled(true);
        reply->deleteLater();
        nam->deleteLater();
    });
}

void MainWindow::onCrashReportClicked()
{
    // Reentrancy guard.
    if (m_crashButton != nullptr && !m_crashButton->isEnabled())
        return;
    if (m_crashButton != nullptr)
        m_crashButton->setEnabled(false);

    CrashReportDialog dlg(m_authClient ? m_authClient->backendUrl() : QString(), this);
    // Best-effort: read a local crash log if present (bounded read).
    QString logPath = appDataDirectory() + QStringLiteral("/crash.log");
    QFile f(logPath);
    constexpr qint64 kMaxCrashLogBytes = 8 * 1024 * 1024;
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        dlg.setLogText(QString::fromUtf8(f.read(kMaxCrashLogBytes)));
        f.close();
    }
    connect(&dlg, &CrashReportDialog::sendRequested, this, [this](const QString &msg, const QString &logs) {
        if (m_settings.offlineMode) {
            showStatus(tr("Offline módban a crash jelentés nem küldhető el."));
            return;
        }
        if (m_authClient == nullptr || m_authClient->backendUrl().isEmpty()) {
            showStatus(tr("Crash jelentés nem küldhető el: nincs backend URL."));
            return;
        }
        if (m_sessions == nullptr || m_sessions->currentSession() == nullptr) {
            // The endpoint is authenticated by design; fail fast with a clear
            // message instead of a bare 401 from the backend.
            showStatus(tr("Crash jelentés küldéséhez jelentkezz be."));
            return;
        }
        auto *nam = new QNetworkAccessManager(this);
        QNetworkRequest req(QUrl(m_authClient->backendUrl() + QStringLiteral("/api/v1/crash-reports")));
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        req.setTransferTimeout(15000);
        req.setRawHeader("Authorization",
                         ("Bearer " + m_sessions->currentSession()->access_token).toUtf8());
        QJsonObject obj;
        // Truncate so a hostile/pasted blob cannot exceed the backend's 1 MiB
        // request limit (which would turn into an opaque 400).
        obj[QStringLiteral("message")] = msg.left(4000);
        obj[QStringLiteral("logs")] = logs.left(256 * 1024);
        obj[QStringLiteral("machine")] = QSysInfo::machineHostName();
        obj[QStringLiteral("os")] = QSysInfo::prettyProductName();
        QJsonDocument doc(obj);
        QNetworkReply *reply = nam->post(req, doc.toJson());
        connect(reply, &QNetworkReply::finished, this, [this, reply, nam]() {
            if (reply->error() == QNetworkReply::NoError)
                showStatus(tr("Crash jelentés elküldve."));
            else {
                qWarning() << "Crash report failed:" << reply->errorString();
                showStatus(tr("Crash jelentés küldése sikertelen: %1")
                               .arg(FriendlyError::explain(reply->errorString())));
            }
            if (m_crashButton != nullptr)
                m_crashButton->setEnabled(true);
            reply->deleteLater();
            nam->deleteLater();
        });
    });
    (void)dlg.exec();
    // Re-enable after dialog closes (covers cancel/no-send path).
    if (m_crashButton != nullptr)
        m_crashButton->setEnabled(true);
}

void MainWindow::onImportModpackClicked()
{
    // Reentrancy guard: prevent double-click launching two extractions.
    if (m_importModpackButton != nullptr && !m_importModpackButton->isEnabled())
        return;
    if (m_importModpackButton != nullptr)
        m_importModpackButton->setEnabled(false);

    // Single exit path: report the outcome and always re-enable the button so
    // an error cannot permanently lock the feature out.
    const auto finish = [this](const QString &message) {
        showStatus(message);
        if (m_importModpackButton != nullptr)
            m_importModpackButton->setEnabled(true);
    };

    QString file = QFileDialog::getOpenFileName(this, tr("Modpack importálása"), QString(), tr("Zip fájlok (*.zip)"));
    if (file.isEmpty()) {
        if (m_importModpackButton != nullptr)
            m_importModpackButton->setEnabled(true);
        return;
    }

    // Validate input file (empty data / missing file).
    QFileInfo fi(file);
    if (!fi.exists() || !fi.isFile() || fi.size() <= 0) {
        finish(tr("Modpack import sikertelen: üres vagy nem létező fájl."));
        return;
    }

    // Guard against path injection: reject paths containing quotes/newlines.
    if (file.contains(QChar('\'')) || file.contains(QChar('"')) || file.contains(QChar('\n')) ||
        file.contains(QChar('\r'))) {
        finish(tr("Modpack import sikertelen: érvénytelen fájlnév."));
        return;
    }

    // Choose a destination directory under the app data location.
    QString dest = appDataDirectory() + QStringLiteral("/modpacks/imported");
    QDir().mkpath(dest);
    if (dest.contains(QChar('\'')) || dest.contains(QChar('"')) || dest.contains(QChar('\n')) ||
        dest.contains(QChar('\r'))) {
        finish(tr("Modpack import sikertelen: érvénytelen célkönyvtár."));
        return;
    }

    // Pre-check the archive before extracting: path traversal (zip slip),
    // absurd uncompressed size (disk-fill DoS), entry-count bomb, and
    // unreadable/corrupt zips get distinct diagnostics.
    {
        const QString script = QStringLiteral(
                                   "$ErrorActionPreference='Stop';"
                                   "try {"
                                   "Add-Type -AssemblyName System.IO.Compression.FileSystem;"
                                   "$z=[System.IO.Compression.ZipFile]::OpenRead('%1');"
                                   "$e=$z.Entries;"
                                   "$bad=@($e | Where-Object {"
                                   "$_.FullName -match '\\.\\.' -or $_.FullName -match '^[/\\\\]' });"
                                   "$size=($e | Measure-Object -Property Length -Sum).Sum;"
                                   "$count=$e.Count;"
                                   "$z.Dispose();"
                                   "if ($bad.Count -gt 0) { exit 1 };"
                                   "if ($size -gt 4294967296) { exit 2 };"
                                   "if ($count -gt 200000) { exit 3 };"
                                   "exit 0"
                                   "} catch { exit 4 }")
                                   .arg(file);
        QProcess chk;
        chk.start(QStringLiteral("powershell"),
                  {QStringLiteral("-NoProfile"), QStringLiteral("-Command"), script});
        if (!chk.waitForFinished(30000)) {
            chk.kill();
            chk.waitForFinished(5000);
            finish(tr("Modpack ellenőrzés időtúllépés."));
            return;
        }
        switch (chk.exitCode()) {
        case 0:
            break;
        case 1:
            finish(tr("Modpack import sikertelen: gyanús (path traversal) bejegyzés a zipben."));
            return;
        case 2:
            finish(tr("Modpack import sikertelen: a kicsomagolt méret meghaladja a 4 GB-os limitet."));
            return;
        case 3:
            finish(tr("Modpack import sikertelen: túl sok fájl a zipben."));
            return;
        default:
            finish(tr("Modpack import sikertelen: a zip nem olvasható vagy sérült."));
            return;
        }
    }

    // Extract using PowerShell Expand-Archive (Windows). Run synchronously with
    // an argument list (no shell string interpolation) to avoid injection.
    const auto countFiles = [](const QString &dirPath) {
        int count = 0;
        QDirIterator it(dirPath, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            ++count;
        }
        return count;
    };
    const int filesBefore = countFiles(dest);

    QProcess proc;
    QStringList args;
    args << QStringLiteral("-NoProfile")
         << QStringLiteral("-Command")
         << QStringLiteral("Expand-Archive -LiteralPath '%1' -DestinationPath '%2' -Force")
                .arg(file, dest);
    proc.start(QStringLiteral("powershell"), args);
    if (!proc.waitForFinished(120000)) {
        proc.kill();
        proc.waitForFinished(5000);
        finish(tr("Modpack import időtúllépés."));
        return;
    }
    if (proc.exitCode() != 0) {
        const QString rawError = QString::fromLocal8Bit(proc.readAllStandardError()).trimmed();
        // The PowerShell text is technical; log it and show a plain explanation.
        qWarning() << "Modpack import failed:" << rawError;
        finish(tr("Modpack import sikertelen: %1")
                   .arg(FriendlyError::explain(rawError.isEmpty()
                                                   ? QStringLiteral("modpack import failed")
                                                   : rawError)));
        return;
    }

    // An archive with no entries "succeeds" silently; report it instead of
    // claiming a completed import.
    if (countFiles(dest) <= filesBefore) {
        finish(tr("Modpack import befejezve, de nem lett fájl kicsomagolva: %1").arg(dest));
        return;
    }
    finish(tr("Modpack importálva: %1").arg(dest));
}

void MainWindow::showStatus(const QString &message)
{
    if (m_statusLabel != nullptr)
        m_statusLabel->setText(message);
}

void MainWindow::showUpdateAvailable(const QString &version)
{
    // Deliberately not a modal: an update must not stand between the player and
    // the Play button at startup.
    showStatus(tr("Új verzió érhető el: %1. A frissítés a következő indításkor "
                  "települ.")
                   .arg(version));
    qInfo() << "update available:" << version;
}

void MainWindow::showUpdateCheckFailed(const QString &reason)
{
    // The technical reason belongs in the log; the status line says only that
    // the check did not run, so the player does not think the launcher is stale.
    showStatus(tr("A frissítés-ellenőrzés nem sikerült. A launcher ettől még "
                  "használható."));
    qWarning() << "update check failed:" << reason;
}

void MainWindow::setInstanceList(InstanceList *list)
{
    if (m_instanceList == list)
        return;
    if (m_instanceList != nullptr)
        disconnect(m_instanceList, nullptr, this, nullptr);
    m_instanceList = list;
    if (m_instanceView != nullptr)
        m_instanceView->setModel(list);
    if (m_instanceList != nullptr) {
        connect(m_instanceList, &InstanceList::instancesChanged, this, [this]() {
            refreshInstanceSelection();
            refreshLaunchUi();
        });
        connect(m_instanceList, &QAbstractItemModel::modelReset, this, [this]() {
            refreshInstanceSelection();
            refreshLaunchUi();
        });
    }
    refreshInstanceSelection();
    refreshJavaStatus();
    refreshLaunchUi();
}

InstanceList *MainWindow::instanceList() const
{
    return m_instanceList;
}

void MainWindow::setJavaResolver(std::function<QString()> resolver)
{
    m_javaResolver = std::move(resolver);
    m_javaResolved = false;
    m_javaPath.clear();
    refreshJavaStatus();
    refreshLaunchUi();
}

bool MainWindow::isLaunching() const
{
    return m_launching;
}

BaseInstance *MainWindow::selectedInstance() const
{
    if (m_instanceList == nullptr || m_instanceView == nullptr)
        return nullptr;
    const QModelIndex current = m_instanceView->currentIndex();
    if (!current.isValid())
        return nullptr;
    return m_instanceList->at(current.row());
}

void MainWindow::persistJavaPath(BaseInstance *instance, const QString &javaPath)
{
    // Only a Minecraft instance carries a Java path. Persisting it means the
    // next launch does not run detection again.
    auto *minecraft = qobject_cast<MinecraftInstance *>(instance);
    if (minecraft == nullptr || javaPath.isEmpty())
        return;
    minecraft->setJavaPath(javaPath);
    minecraft->saveNow();
}

void MainWindow::refreshJavaStatus()
{
    if (m_javaStatusLabel == nullptr)
        return;

    if (!m_javaResolved) {
        m_javaPath = m_javaResolver ? m_javaResolver() : QString();
        m_javaResolved = true;
    }

    m_javaStatusLabel->setProperty("state",
                                   m_javaPath.isEmpty() ? QStringLiteral("error")
                                                        : QStringLiteral("ok"));
    m_javaStatusLabel->setText(m_javaPath.isEmpty()
        ? tr("Nem található Java 21 vagy újabb. Telepíts egyet (pl. Eclipse Temurin 21), "
             "majd indítsd újra a launchert. Indítás csak Java nélkül nem lehetséges.")
        : tr("Java rendben: %1").arg(PathDisplay::withSoftBreaks(
              QDir::toNativeSeparators(m_javaPath))));
    // The full path stays available even when the label has to wrap it.
    m_javaStatusLabel->setToolTip(m_javaPath.isEmpty()
                                      ? QString()
                                      : QDir::toNativeSeparators(m_javaPath));
    // Re-polish so the property-based QSS rule takes effect immediately.
    m_javaStatusLabel->style()->unpolish(m_javaStatusLabel);
    m_javaStatusLabel->style()->polish(m_javaStatusLabel);
}

void MainWindow::refreshInstanceSelection()
{
    if (m_instanceDetailLabel == nullptr)
        return;

    const BaseInstance *instance = selectedInstance();
    if (instance == nullptr) {
        if (m_instanceList == nullptr || m_instanceList->count() == 0) {
            m_instanceDetailLabel->setText(
                tr("Nincs játék példány. Hozz létre egyet az instances mappában, majd indítsd "
                   "újra a launchert."));
        } else {
            m_instanceDetailLabel->setText(tr("Válassz példányt a listából."));
        }
        return;
    }

    m_instanceDetailLabel->setText(tr("%1 · %2").arg(instance->name(), instance->id()));
}

void MainWindow::refreshLaunchUi()
{
    if (m_playButton == nullptr || m_launchStatusLabel == nullptr)
        return;

    const BaseInstance *instance = selectedInstance();
    QString reason;
    QString state = QStringLiteral("idle");

    if (m_launching) {
        reason = tr("Indítás folyamatban…");
        state = QStringLiteral("running");
    } else if (m_settings.offlineMode) {
        reason = tr("Offline módban nem lehet elindítani a játékot: az indításhoz backend "
                    "munkamenet kell. Kapcsold ki az offline módot, majd jelentkezz be.");
        state = QStringLiteral("error");
    } else if (m_sessions == nullptr || m_sessions->currentSession() == nullptr) {
        reason = tr("Jelentkezz be az indításhoz: a játék a backend munkamenetet használja.");
        state = QStringLiteral("error");
    } else if (m_instanceList == nullptr || m_instanceList->count() == 0) {
        reason = tr("Nincs játék példány, ezért nincs mit elindítani.");
        state = QStringLiteral("error");
    } else if (instance == nullptr) {
        reason = tr("Válassz példányt a listából az indításhoz.");
    } else if (m_javaPath.isEmpty()) {
        reason = tr("Nem található Java 21 vagy újabb, ezért a játék nem indítható. "
                    "Telepíts Javát, majd indítsd újra a launchert.");
        state = QStringLiteral("error");
    } else if (!m_lastLaunchError.isEmpty()) {
        // A finished launch failed. Say so instead of overwriting it with
        // "ready to launch": the player has to know why the game did not start.
        reason = m_lastLaunchError;
        state = QStringLiteral("error");
    } else {
        reason = tr("Kész az indításra: %1").arg(instance->name());
    }

    m_playButton->setEnabled(!m_launching && !m_javaPath.isEmpty() && instance != nullptr
                             && m_instanceList != nullptr && m_instanceList->count() > 0
                             && m_sessions != nullptr && m_sessions->currentSession() != nullptr
                             && !m_settings.offlineMode);
    m_playButton->setText(m_launching ? tr("Indítás…") : tr("Játék indítása"));
    m_launchStatusLabel->setText(reason);
    m_launchStatusLabel->setProperty("state", state);
    m_launchStatusLabel->style()->unpolish(m_launchStatusLabel);
    m_launchStatusLabel->style()->polish(m_launchStatusLabel);
}

void MainWindow::appendLaunchLog(const QString &line)
{
    if (m_launchLogView == nullptr)
        return;
    m_launchLogView->appendPlainText(line);
    // Keep the newest line visible without stealing focus.
    m_launchLogView->verticalScrollBar()->setValue(m_launchLogView->verticalScrollBar()->maximum());
}

void MainWindow::showLaunchFailure(const QString &message)
{
    const QString friendly = FriendlyError::explain(message);
    // Remember it: finishLaunch() refreshes the panel a moment later and would
    // otherwise replace this message with "ready to launch".
    m_lastLaunchError = tr("Az indítás nem sikerült: %1").arg(friendly);
    m_launchStatusLabel->setText(m_lastLaunchError);
    m_launchStatusLabel->setProperty("state", QStringLiteral("error"));
    m_launchStatusLabel->style()->unpolish(m_launchStatusLabel);
    m_launchStatusLabel->style()->polish(m_launchStatusLabel);
    showStatus(m_lastLaunchError);
}

void MainWindow::finishLaunch()
{
    m_launching = false;
    if (m_launchTask != nullptr) {
        m_launchTask->deleteLater();
        m_launchTask = nullptr;
    }
    refreshLaunchUi();
}

void MainWindow::startLaunch(const AuthSessionPtr &session)
{
    BaseInstance *instance = selectedInstance();
    if (instance == nullptr || m_instanceList == nullptr)
        return;

    // Resolve Java once, before the pipeline exists, so a missing runtime is a
    // clear message instead of a failure inside VerifyJava.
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
    m_launchLogView->clear();
    refreshLaunchUi();
    appendLaunchLog(tr("Indítás: %1").arg(instance->name()));

    auto target = std::make_shared<MinecraftTarget>();
    std::unique_ptr<LaunchTask> task = instance->createLaunchTask(session, target);
    if (!task) {
        appendLaunchLog(tr("Az indítási feladat nem hozható létre."));
        showLaunchFailure(tr("Az indítási feladat nem hozható létre."));
        finishLaunch();
        return;
    }

    m_launchTask = task.release();
    m_launchTask->setParent(this);

    connect(m_launchTask, &LaunchTask::logLine, this, &MainWindow::appendLaunchLog);
    connect(m_launchTask, &LaunchTask::succeeded, this, [this]() {
        appendLaunchLog(tr("A játék elindult."));
        m_launchStatusLabel->setText(tr("A játék fut."));
        m_launchStatusLabel->setProperty("state", QStringLiteral("ok"));
        m_launchStatusLabel->style()->unpolish(m_launchStatusLabel);
        m_launchStatusLabel->style()->polish(m_launchStatusLabel);
        showStatus(tr("A játék elindult."));
        finishLaunch();
    });
    connect(m_launchTask, &LaunchTask::failed, this, [this](const QString &reason) {
        appendLaunchLog(reason);
        showLaunchFailure(reason);
        finishLaunch();
    });
    connect(m_launchTask, &LaunchTask::stateChanged, this, [this](LaunchTask::State state) {
        if (state == LaunchTask::State::Failed || state == LaunchTask::State::Aborted)
            finishLaunch();
    });

    m_launchTask->start();
}

void MainWindow::onPlayClicked()
{
    if (m_launching)
        return;
    if (m_settings.offlineMode) {
        showLaunchFailure(tr("Offline módban nem lehet elindítani a játékot."));
        return;
    }
    const AuthSessionPtr session = m_sessions != nullptr ? m_sessions->currentSession()
                                                        : AuthSessionPtr();
    if (session == nullptr) {
        showLaunchFailure(tr("Nincs bejelentkezve."));
        return;
    }
    if (selectedInstance() == nullptr) {
        showLaunchFailure(tr("Nincs kiválasztott példány."));
        return;
    }
    startLaunch(session);
}

bool MainWindow::isLoggedIn() const
{
    return m_sessions != nullptr && m_sessions->currentSession() != nullptr;
}

QString MainWindow::backendUrl() const
{
    return m_authClient != nullptr ? m_authClient->backendUrl() : QString();
}

QString MainWindow::settingsPath() const
{
    return m_settingsPath;
}

QString MainWindow::deviceId()
{
    const QByteArray unique = QSysInfo::machineUniqueId();
    if (!unique.isEmpty())
        return QString::fromUtf8(unique);
    return deviceName();
}

QString MainWindow::deviceName()
{
    const QString host = QSysInfo::machineHostName();
    return host.isEmpty() ? QStringLiteral("unknown-device") : host;
}
