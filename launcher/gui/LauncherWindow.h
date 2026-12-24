// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QImage>
#include <QDateTime>
#include <QList>
#include <QMainWindow>
#include <QPair>
#include <QPoint>
#include <QString>

#include <functional>
#include <memory>

#include "ServerConfig.h"
#include "Theme.h"
#include "core/InstanceTypes.h"
#include "core/ServerStatus.h"
#include "core/SettingsStore.h"

class AuthView;
class BackendAuthClient;
class BaseInstance;
class DownloadAsset;
class HubBackdrop;
class InstanceContentSync;
class InstanceList;
class InstanceProvisioner;
class JavaProvisioner;
class LaunchTask;
class SessionManager;
class SkinClient;
class SkinEditOverlay;
class SkinPreviewWidget;
class SkinView;
class TitleBar;
class TokenStorage;

class QCheckBox;
class QFrame;
class QLabel;
class QLineEdit;
class QMenu;
class QNetworkAccessManager;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QScrollArea;
class QSlider;
class QStackedWidget;
class QTimer;
class QVBoxLayout;
class QWidget;

// The launcher's application shell, following docs/LAUNCHER_GUI_DESIGN.md:
// a frameless window with its own 32 lp title bar (5.2), one entry screen (7.1),
// one hub composition (7.2) and settings as an overlay above it (7.3). There
// are no pages and no sidebar: the hub is the product, and everything else is a
// state or an overlay.
class LauncherWindow : public QMainWindow
{
    Q_OBJECT

public:
    enum class Screen { Auth, Hub };
    enum class Tier { Compact, Regular, Wide };

    explicit LauncherWindow(QWidget *parent = nullptr);
    ~LauncherWindow() override;

    [[nodiscard]] bool isLoggedIn() const;
    [[nodiscard]] QString backendUrl() const;

    void setInstanceList(InstanceList *list);
    [[nodiscard]] InstanceList *instanceList() const;
    void setJavaResolver(std::function<QString()> resolver);
    [[nodiscard]] bool isLaunching() const;

    // True when the build has a signing key and the check can reach a real
    // update source. main.cpp sets this before the window is shown.
    void setUpdateCheckAvailable(bool available);

    // Test hook: replaces the modal "new version available" question with a
    // plain callback (return true to accept the install). Offscreen tests
    // cannot answer a QMessageBox without blocking.
    void setUpdatePromptAskerForTesting(std::function<bool(const QString &version)> asker);

    // Test hook: replaces the real installer download with a callback so a
    // play-gated update check does not touch the network in offscreen tests.
    void setUpdateDownloadHandlerForTesting(
        std::function<void(const QString &version, bool pendingLaunch)> handler);

    // Test hook: lets a test control when the game window is considered
    // visible, and enter the waiting phase directly without a JVM.
    void setGameWindowProbeForTesting(std::function<bool(qint64 pid)> probe);
    void enterGameWindowWaitForTesting(qint64 pid);

    // Test hook: points the right-rail server status at a local SLP endpoint
    // immediately, independent of the auth/hub screen state.
    void setServerStatusAddressForTesting(const QString &address, int pollIntervalMs = 60000);

    [[nodiscard]] QString settingsPath() const;
    [[nodiscard]] static QString defaultSettingsPath();

    // Win32 hit testing (WM_NCHITTEST lParam, ScreenToClient) works in physical
    // pixels, while Qt widgets live in logical (device-independent) pixels.
    // Comparing the two directly lets the resize border grow with the display
    // scale: at 125% the right ~24% and bottom ~20% of the window answered as
    // the window edge and swallowed clicks meant for buttons there. This turns
    // a physical client-area point into Qt logical widget coordinates.
    [[nodiscard]] static QPoint physicalClientToLogical(const QPoint &clientPhysical,
                                                        qreal devicePixelRatio);

    [[nodiscard]] Screen currentScreen() const;
    void showSettings(bool open);
    [[nodiscard]] bool isSettingsOpen() const;
    [[nodiscard]] Tier hubTier() const;
    [[nodiscard]] Theme::Mode themeMode() const;
    void setThemeMode(Theme::Mode mode);

    // Design 6.7: reduced motion. Until the player flips the Megjelenés switch
    // the launcher follows the OS preference; an explicit choice is persisted
    // in launcher.json and wins on the next start.
    [[nodiscard]] bool isReducedMotion() const;
    void setReducedMotion(bool reduced);

    // Damped responsive scale (design 6.6): 1.0 at the 1024x576 base size, then
    // a fraction (k = 0.42) of the window growth, clamped to [0.92, 1.45]. The
    // play button, the skin stage, the settings cards, the typography and the
    // skin editor all read this single value so they cannot drift apart.
    [[nodiscard]] qreal uiScale() const;

    // The settings overlay exposes the developer card only in alpha builds or
    // when the backend profile says the account is an admin. Tests use this to
    // pin the "no admin card without permission" rule.
    [[nodiscard]] bool adminCardExists() const;

    void setAdminForTesting(bool admin);

    // True when the active server's min_launcher_version is above the running
    // version. The hub then shows the update screen instead of the launch UI.
    [[nodiscard]] bool isUpdateRequired() const;

    // Deterministic config injection for offscreen tests: parses the payload
    // and applies identity without starting any asset download.
    void applyLauncherConfigForTesting(const QByteArray &payload);

    // Skin editor overlay (7.2.5): same scrim/card/focus pattern as settings,
    // created lazily on first use.
    [[nodiscard]] bool isSkinEditorOpen() const;
    void showSkinEditor(bool open);
    void openSkinEditorForTesting();

    // The local five-slot skin shelf under the app data directory.
    [[nodiscard]] QString skinSlotDirectory() const;

    // The Launcher card's offline switch; the value is persisted and drives the
    // auth screen, the launch reasons and the skin upload gate.
    [[nodiscard]] bool isOfflineMode() const;
    void setOfflineModeForTesting(bool offline);

    // Test hook for the launch phases: LaunchTask has no progress signals, so a
    // test needs to enter the "checking", "running" or "failed" state without
    // starting a JVM. Real launches reach the same states through the task.
    void setLaunchStateForTesting(bool launching, bool succeeded = false,
                                  const QString &error = QString());

public slots:
    void onPlayClicked();
    void showUpdateAvailable(const QString &version, const QString &url = QString(),
                             const QString &sha256 = QString(), bool mandatory = false);
    void showUpdateCheckFailed(const QString &reason);

signals:
    void updateCheckRequested();

protected:
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;
    void closeEvent(QCloseEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private slots:
    void onLoginRequested(const QString &identifier, const QString &password);
    void onRegisterRequested(const QString &displayName, const QString &username,
                             const QString &email, const QString &password);
    void onLogoutClicked();
    void onSaveBackendUrl();
    void onRamSliderChanged(int value);
    void onAutoRamClicked();
    void onSkinUploadFinished(bool success, const QString &skinId, const QString &error);
    void onNewsClicked();
    void onCrashReportClicked();
    void onOpenLogClicked();
    void onOpenAdminClicked();
    void onWindowMaximizeRequested();
    void onOfflineModeToggled(bool offline);
    void onSkinEditorChanged(const QImage &image);
    void onLaunchSlow();
    void onDeleteProfileClicked();
    void onDeleteLauncherClicked();

private:
    void buildUi();
    QWidget *buildHub();
    void buildSettingsOverlay();
    QWidget *makeSettingsCard(const QString &title, QVBoxLayout **bodyOut, QWidget *parent);

    void ensureSkinEditor();
    void loadCachedSkin();
    void applyOfflineMode(bool offline);
    void buildNewsOverlay();
    void showNewsOverlay(bool open);
    void updateNewsHtml();
    // Fast, reduced-motion aware transitions. The overlays fade in as a whole;
    // a theme switch crossfades the old frame over the new one, so both the
    // backdrop art and the cards change in one smooth dissolve.
    void fadeOverlayIn(QWidget *overlay);
    void fadeOverlayOut(QWidget *overlay);
    void fadeOutAndDelete(QWidget *widget, int milliseconds);
    void onCheckUpdateClicked();
    void setUpdateCheckState(const QString &text, const QString &state);
    void startUpdateCooldown();
    // Downloads and launches the installer. pendingLaunch remembers that the
    // player pressed Play before the update, so the new launcher resumes it.
    bool startUpdateDownload(bool pendingLaunch = false);
    void proceedPlayFlow();
    void launchAfterContentSync();
    QString pendingLaunchMarkerPath() const;
    bool writePendingLaunchMarker(const QString &version);
    void readPendingLaunchMarker();
    void maybeRunPendingLaunch();
    void beginGameWindowWait(qint64 pid);
    void finishGameWindowWait();
    void resetGameWindowWait();
    // Offers the stored update (question + optional download). Called directly
    // when no game is running, or after gameStopped/failed for a deferred one.
    void promptUpdateInstall();
    void maybeShowDeferredUpdatePrompt();

    void loadSettings();
    bool saveSettings();
    void applyTheme();
    void applyReducedMotion();
    void removeLocalProfileData();
    void removeLauncherData();
    void updateAuthUi();
    void setBusy(bool busy);
    void attemptSessionRestore();
    void fetchProfile();
    void showStatus(const QString &message);
    void showScreen(Screen screen);

    // Hub state.
    void populateServerMenu();
    void refreshHub();
    void refreshLaunchUi();
    void refreshJavaStatus();
    // Creates the per-server instance when the hub selects a server, then
    // prepares its launch manifest. Idempotent; a prepared instance makes no
    // network request.
    void ensureServerInstance(const ServerConfig::Server &server);
    void startProvisioning(const QString &serverId);
    bool startContentSync(const QString &serverId);
    void startJavaProvisioning(const BaseInstance *instance);
    [[nodiscard]] int activeJavaMajor() const;
    [[nodiscard]] QString activeMinecraftVersion() const;
    [[nodiscard]] QString activeFabricLoaderVersion() const;
    void reloadInstancesForServer(const QString &serverId);
    [[nodiscard]] QString effectiveJavaPath(const BaseInstance *instance) const;
    [[nodiscard]] BaseInstance *selectedInstance() const;
    [[nodiscard]] const ServerConfig::Server *activeServer() const;
    // Right-rail server status: polls the active server while the hub is on
    // screen and renders "Online · N/M játékos" or "Offline" into the rail.
    void refreshServerStatus();
    void updateRailStatus(const ServerStatus::Result &result);
    void fetchLauncherConfig();
    void applyLauncherConfig(const QByteArray &payload, bool loadAssets);
    void applyServerIdentity(bool loadAssets);
    void selectServer(int index);
    void loadBanner(const QString &url);
    void updateBannerPixmap();
    // Top-left brand lockup on the hub: the light or dark kit variant follows
    // the theme, and the height follows the tier and the damped UI scale.
    void updateBrandLogo();
    void rebuildExtraButtons();
    void positionNewDots();
    void updateServerSettingsCard();
    void applyUpdateGate();
    void syncHubOverlays();
    void persistJavaPath(BaseInstance *instance, const QString &javaPath);
    void startLaunch(const AuthSessionPtr &session);
    // Runs the pipeline once the launcher has a join ticket (or decided it
    // does not need one). Split out so the ticket request can be async.
    void beginLaunchTask(const AuthSessionPtr &session, BaseInstance *instance);
    void finishLaunch();
    void showLaunchFailure(const QString &message);
    void appendLaunchLog(const QString &line);
    void applyTier();
    void applyUiScale();
    // Settings overlay: width per design 7.3 and a content-driven height, since
    // QScrollArea::sizeHint() caps itself and would leave the card small.
    void updateSettingsCardGeometry();
    [[nodiscard]] qreal computeUiScale() const;
    [[nodiscard]] static QString formatMb(int mb);
    [[nodiscard]] static QString deviceId();
    [[nodiscard]] static QString deviceName();

    void restoreWindowGeometry();
    void rememberWindowGeometry();

    QString m_settingsPath;
    SettingsStore::Settings m_settings;
    std::unique_ptr<TokenStorage> m_tokenStorage;
    BackendAuthClient *m_authClient = nullptr;
    SessionManager *m_sessions = nullptr;

    TitleBar *m_titleBar = nullptr;
    QStackedWidget *m_screens = nullptr;
    AuthView *m_authView = nullptr;
    QWidget *m_hub = nullptr;

    // Hub.
    HubBackdrop *m_backdrop = nullptr;
    QLabel *m_brandLogoLabel = nullptr;
    QLabel *m_bannerLabel = nullptr;
    QLabel *m_bannerImageLabel = nullptr;
    QImage m_bannerSource;
    quint64 m_bannerGeneration = 0;
    QNetworkAccessManager *m_assetManager = nullptr;
    QPushButton *m_serverButton = nullptr;
    QMenu *m_serverMenu = nullptr;
    QLabel *m_serverDetailLabel = nullptr;
    SkinView *m_skinStage = nullptr;
    QLabel *m_nameTag = nullptr;
    QPushButton *m_skinEditButton = nullptr;
    QProgressBar *m_playProgress = nullptr;
    QLabel *m_launchHintLabel = nullptr;
    QPushButton *m_playButton = nullptr;
    QLabel *m_launchStatusLabel = nullptr;
    QLabel *m_javaStatusLabel = nullptr;
    QWidget *m_rail = nullptr;
    QLabel *m_railStatusLabel = nullptr;
    QLabel *m_railNewsLabel = nullptr;
    ServerStatus *m_serverStatus = nullptr;
    bool m_serverStatusForcedForTesting = false;
    QPushButton *m_settingsButton = nullptr;
    QPushButton *m_themeToggleButton = nullptr;
    QWidget *m_extraButtonsRow = nullptr;
    QList<QPair<QWidget *, QWidget *>> m_linkDots;
    QWidget *m_updateGate = nullptr;
    QLabel *m_updateGateBody = nullptr;
    QPushButton *m_updateGateButton = nullptr;
    Tier m_tier = Tier::Regular;

    // Central damped scale. m_uiScale is the value in use; m_styledScale is the
    // scale the last stylesheet was generated with, so a resize only rebuilds
    // the sheet when the change is actually visible (>= 0.04).
    qreal m_uiScale = 1.0;
    qreal m_styledScale = 1.0;

    // Server config state: the last good parse wins, a failed refresh never
    // erases it. m_activeServer indexes m_servers.
    QList<ServerConfig::Server> m_servers;
    int m_activeServer = -1;
    bool m_configLoaded = false;
    bool m_configFailed = false;

    // News overlay: the in-app reader for GET /api/v1/news, same scrim/card
    // pattern as settings instead of a Windows message box.
    QWidget *m_newsOverlay = nullptr;
    QFrame *m_newsCard = nullptr;
    QScrollArea *m_newsScroll = nullptr;
    QWidget *m_newsList = nullptr;
    QVBoxLayout *m_newsListLayout = nullptr;
    struct NewsEntry
    {
        QString title;
        QDateTime published;
        QString body;
    };
    QList<NewsEntry> m_news;
    QString m_newsEmptyText;

    // Settings overlay.
    QWidget *m_overlay = nullptr;
    QFrame *m_settingsCard = nullptr;
    QScrollArea *m_settingsScroll = nullptr;
    QWidget *m_settingsContent = nullptr;
    QPushButton *m_settingsCloseButton = nullptr;
    QPushButton *m_themeDarkButton = nullptr;
    QPushButton *m_themeLightButton = nullptr;
    QCheckBox *m_reducedMotionCheck = nullptr;
    QSlider *m_uiScaleSlider = nullptr;
    QLabel *m_uiScaleValueLabel = nullptr;
    QSlider *m_ramSlider = nullptr;
    QLabel *m_ramValueLabel = nullptr;
    QLabel *m_ramInfoLabel = nullptr;
    QPushButton *m_autoRamButton = nullptr;
    QLabel *m_accountLabel = nullptr;
    QPushButton *m_logoutButton = nullptr;
    QPushButton *m_changePasswordButton = nullptr;
    QPushButton *m_openSkinEditorButton = nullptr;
    SkinPreviewWidget *m_skinPreview = nullptr;
    QPushButton *m_deleteProfileButton = nullptr;
    QLabel *m_versionLabel = nullptr;
    QPushButton *m_checkUpdateButton = nullptr;
    QLabel *m_updateCheckLabel = nullptr;
    QTimer *m_updateCooldownTimer = nullptr;
    QTimer *m_updateResultTimeout = nullptr;
    int m_updateCooldownSeconds = 0;
    bool m_updateCheckPending = false;
    bool m_updateCheckAvailable = false;
    bool m_updateDownloading = false;
    DownloadAsset *m_updateDownloader = nullptr;
    QString m_updateVersion;
    QString m_updateUrl;
    QString m_updateSha256;
    QString m_updatePromptedFor;
    bool m_updatePromptDeferred = false;
    std::function<bool(const QString &)> m_updatePromptAsker;
    // Logical state, not visibility: a closing overlay is still visible for the
    // 120 ms fade, but it is already closed for Esc / focus / test purposes.
    bool m_settingsOpen = false;
    // Bumped by every overlay open/close so a stale fade cannot hide a widget
    // that was reopened in the meantime.
    quint64 m_overlayFadeToken = 0;
    QPushButton *m_crashButton = nullptr;
    QPushButton *m_openLogButton = nullptr;
    QPushButton *m_deleteLauncherButton = nullptr;
    QCheckBox *m_offlineCheck = nullptr;
    QLabel *m_serverSettingsLabel = nullptr;
    QLabel *m_serverConfigLabel = nullptr;
    QLabel *m_serverLinksLabel = nullptr;
    QLabel *m_backgroundErrorLabel = nullptr;
    QLabel *m_capabilitiesLabel = nullptr;
    QWidget *m_adminCard = nullptr;
    QPushButton *m_adminButton = nullptr;
    QLineEdit *m_backendUrlEdit = nullptr;
    QPushButton *m_saveBackendButton = nullptr;

    // Account/session state.
    QString m_displayName;
    bool m_admin = false;
    bool m_busy = false;
    bool m_offline = false;

    // Launch state.
    InstanceList *m_instanceList = nullptr;
    LaunchTask *m_launchTask = nullptr;
    std::function<QString()> m_javaResolver;
    mutable QString m_javaPath;
    mutable bool m_javaResolved = false;
    bool m_launching = false;
    QString m_lastLaunchError;
    QString m_launchLog;
    int m_selectedInstance = -1;
    // One provisioning step at a time: switching servers cancels the previous
    // one instead of stacking requests.
    InstanceProvisioner *m_provisioner = nullptr;
    QString m_provisioningServer;
    QString m_provisioningError;
    InstanceContentSync *m_contentSync = nullptr;
    QString m_contentSyncingServer;
    QString m_contentError;
    JavaProvisioner *m_javaProvisioner = nullptr;
    QString m_javaProvisioningRoot;
    QString m_javaProvisioningError;

    QPlainTextEdit *m_hiddenLog = nullptr;
    Theme::Mode m_theme = Theme::Mode::Dark;
    bool m_geometryRestored = false;

    // Skin editor overlay, created on first use. The client is shared by the
    // overlay and never stores a token itself.
    SkinEditOverlay *m_skinEditor = nullptr;
    SkinClient *m_skinClient = nullptr;
    // The decoded skin currently on the stage, so the editor preview opens on
    // the same image and a cached slot can be re-applied without a download.
    QImage m_skinImage;

    // Launch phases (8.4): the slow-launch hint starts when the task starts and
    // is cancelled on success or failure.
    QTimer *m_slowLaunchTimer = nullptr;
    bool m_launchSucceeded = false;
    bool m_launchSlow = false;
    // Phase text from the running launch step (download progress etc.).
    QString m_launchProgressText;

    // Play-gated update check: Play waits for the answer and installs a newer
    // version instead of starting the game. The timeout fails open so an
    // unreachable update server cannot block launching forever.
    bool m_playFlowActive = false;
    bool m_launchUpdateCheckPending = false;
    QTimer *m_launchUpdateTimeout = nullptr;
    bool m_contentSyncBeforeLaunch = false;
    // Set after an update installed from Play brought a new launcher up.
    bool m_autoPlayPending = false;
    bool m_autoPlayScheduled = false;
    std::function<void(const QString &version, bool pendingLaunch)> m_updateDownloadHandler;
    bool m_updateDownloadPendingLaunch = false;

    // The game process exists as soon as the JVM starts, but the window needs
    // a few seconds. "JÁTÉK FUT" appears only after the window is visible.
    bool m_gameStarting = false;
    qint64 m_gameProcessPid = 0;
    QTimer *m_gameWindowTimer = nullptr;
    std::function<bool(qint64 pid)> m_gameWindowProbe;
};
