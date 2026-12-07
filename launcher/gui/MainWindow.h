// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QMainWindow>
#include <QString>

#include <functional>
#include <memory>

#include "core/InstanceTypes.h"
#include "core/SettingsStore.h"

class BackendAuthClient;
class BaseInstance;
class InstanceList;
class LaunchTask;
class SessionManager;
class SkinPreviewWidget;
class TokenStorage;

class QCheckBox;
class QLabel;
class QLineEdit;
class QListView;
class QPlainTextEdit;
class QPushButton;
class QSlider;
class QStackedWidget;

// The launcher window is a small application shell, not one long form: a
// sidebar switches between pages (Play, Account, Settings, Tools), the same way
// a desktop launcher or a settings-driven client is organised. Each page owns
// one job, so the Play page stays about playing and the account forms do not
// sit under the launch button.
//
// MainWindow owns the launcher's backend session:
//  - the backend URL is edited on the Settings page and persisted here,
//  - login, registration and logout go through SessionManager (tokens are
//    stored with DPAPI on Windows via TokenStorage),
//  - the authenticated BackendAuthClient is handed to SkinPreviewWidget, so
//    skin uploads work from the Account page.
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    [[nodiscard]] bool isLoggedIn() const;
    [[nodiscard]] QString backendUrl() const;

    // The instance list is injected: the window never owns or reloads it, it
    // only shows what main.cpp (or a test) loaded. Passing nullptr detaches the
    // list and disables Play.
    void setInstanceList(InstanceList *list);
    [[nodiscard]] InstanceList *instanceList() const;

    // Java discovery seam. Production uses JavaDetector (the default); tests
    // replace it so a machine with or without a JDK behaves the same.
    void setJavaResolver(std::function<QString()> resolver);

    // True while a LaunchTask is in flight. Play is disabled during that time.
    [[nodiscard]] bool isLaunching() const;

    // Location of launcher.json (also used by tests to isolate state).
    [[nodiscard]] QString settingsPath() const;
    [[nodiscard]] static QString defaultSettingsPath();

    // Pages of the shell, in sidebar order. Exposed so the navigation can be
    // tested by name instead of by an opaque index.
    enum class Page { Play = 0, Account = 1, Settings = 2, Tools = 3 };

    // Switches the visible page and updates the sidebar selection.
    void showPage(Page page);
    [[nodiscard]] Page currentPage() const;

public slots:
    // Starts the selected instance. Also reachable from a test through
    // QMetaObject::invokeMethod, which is how the offscreen tests "click" Play.
    void onPlayClicked();

    // Startup update check results. Shown in the status line, never as a modal
    // during startup: a failed check must not block or interrupt the window.
    void showUpdateAvailable(const QString &version);
    void showUpdateCheckFailed(const QString &reason);

private slots:
    void onSaveBackendUrl();
    void onLoginClicked();
    void onRegisterClicked();
    void onLogoutClicked();
    void onSkinUploadFinished(bool success, const QString &skinId, const QString &error);
    void onNewsClicked();
    void onCrashReportClicked();
    void onImportModpackClicked();
    void onRamSliderChanged(int value);

private:
    void buildUi();
    // One page each; called from buildUi so the shell stays readable.
    QWidget *buildPlayPage();
    QWidget *buildAccountPage();
    QWidget *buildSettingsPage();
    QWidget *buildToolsPage();
    QWidget *buildSidebar();

    void loadSettings();
    [[nodiscard]] bool saveSettings();
    // Applies the compiled-in stylesheet. The QSS is the single source of the
    // window's visual design; no per-widget inline styles.
    void loadStyleSheet();
    void updateAuthUi();
    void setBusy(bool busy);
    void attemptSessionRestore();
    void showStatus(const QString &message);
    // Refresh the "installed RAM / allowed maximum" hint under the slider.
    void updateRamInfo();
    // "6 GB" / "6,5 GB" style formatting for the memory hint.
    [[nodiscard]] static QString formatMb(int mb);
    [[nodiscard]] static QString deviceId();
    [[nodiscard]] static QString deviceName();

    // Launch panel state machine. refreshLaunchUi() is the single place that
    // decides whether Play is enabled and what the panel says, so the reason a
    // launch is blocked is always visible instead of failing mid-pipeline.
    void refreshLaunchUi();
    void refreshJavaStatus();
    void refreshInstanceSelection();
    void appendLaunchLog(const QString &line);
    void startLaunch(const AuthSessionPtr &session);
    void finishLaunch();
    void showLaunchFailure(const QString &message);
    // The instance selected in the list, or nullptr when none is selected.
    [[nodiscard]] BaseInstance *selectedInstance() const;
    // Persist a detected Java path on the instance so the next launch does not
    // re-detect it. Only MinecraftInstance has a Java path.
    static void persistJavaPath(BaseInstance *instance, const QString &javaPath);

    // Inline feedback for the account forms. Plain text, never HTML: the
    // message may echo a server response.
    void setAuthMessage(const QString &message, bool isError);
    void clearAuthMessage();

    QString m_settingsPath;
    SettingsStore::Settings m_settings;
    std::unique_ptr<TokenStorage> m_tokenStorage;
    BackendAuthClient *m_authClient = nullptr;
    SessionManager *m_sessions = nullptr;

    // --- shell ---------------------------------------------------------------
    QStackedWidget *m_pages = nullptr;
    QList<QPushButton *> m_navButtons;

    // --- account page --------------------------------------------------------
    QStackedWidget *m_accountStack = nullptr;
    QLineEdit *m_loginUserEdit = nullptr;
    QLineEdit *m_loginPassEdit = nullptr;
    QLineEdit *m_registerUserEdit = nullptr;
    QLineEdit *m_registerPassEdit = nullptr;
    QLineEdit *m_registerPass2Edit = nullptr;
    QLabel *m_authMessageLabel = nullptr;
    QLabel *m_accountSummaryLabel = nullptr;
    QLabel *m_accountBackendHint = nullptr;

    // --- play page -----------------------------------------------------------
    SkinPreviewWidget *m_skinPreview = nullptr;

    // --- settings page -------------------------------------------------------
    QSlider *m_ramSlider = nullptr;
    QLabel *m_ramLabel = nullptr;
    QLabel *m_ramInfoLabel = nullptr;
    // Ceiling derived from installed RAM (total - reserve for the OS).
    int m_allowedMaxMemoryMb = 0;
    QCheckBox *m_offlineModeCheckBox = nullptr;
    QLineEdit *m_backendUrlEdit = nullptr;
    QPushButton *m_saveBackendButton = nullptr;

    // --- tools page ----------------------------------------------------------
    QPushButton *m_newsButton = nullptr;
    QPushButton *m_crashButton = nullptr;
    QPushButton *m_importModpackButton = nullptr;

    QPushButton *m_loginButton = nullptr;
    QPushButton *m_registerButton = nullptr;
    QPushButton *m_logoutButton = nullptr;
    QLabel *m_authStatusLabel = nullptr;
    QLabel *m_statusLabel = nullptr;
    bool m_busy = false;

    // Launch panel: instance list (injected, not owned), selector, Play button,
    // step log, and the two state labels that explain why Play is blocked.
    InstanceList *m_instanceList = nullptr;
    QListView *m_instanceView = nullptr;
    QPushButton *m_playButton = nullptr;
    QLabel *m_launchStatusLabel = nullptr;
    QLabel *m_javaStatusLabel = nullptr;
    QLabel *m_instanceDetailLabel = nullptr;
    QPlainTextEdit *m_launchLogView = nullptr;
    std::function<QString()> m_javaResolver;

    // Owned by the window while it runs; reset when the launch ends so a failed
    // task cannot keep the panel in a "launching" state forever.
    LaunchTask *m_launchTask = nullptr;
    QString m_javaPath;
    bool m_javaResolved = false;
    bool m_launching = false;

    // The last launch failure. refreshLaunchUi() is called again by
    // finishLaunch(), which used to overwrite the error message with "ready to
    // launch" a moment after the failure, so the player never saw why the game
    // did not start. Keeping the message here makes it survive that refresh.
    // It is cleared when a new launch starts or another instance is selected.
    QString m_lastLaunchError;
};
