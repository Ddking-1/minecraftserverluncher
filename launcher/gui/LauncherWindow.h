// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QMainWindow>
#include <QString>

#include <functional>
#include <memory>

#include "Theme.h"
#include "core/InstanceTypes.h"
#include "core/SettingsStore.h"

class AuthView;
class BackendAuthClient;
class BaseInstance;
class InstanceList;
class LaunchTask;
class SessionManager;
class SkinPreviewWidget;
class SkinView;
class TitleBar;
class TokenStorage;

class QFrame;
class QLabel;
class QLineEdit;
class QMenu;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QScrollArea;
class QSlider;
class QStackedWidget;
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

    [[nodiscard]] QString settingsPath() const;
    [[nodiscard]] static QString defaultSettingsPath();

    [[nodiscard]] Screen currentScreen() const;
    void showSettings(bool open);
    [[nodiscard]] bool isSettingsOpen() const;
    [[nodiscard]] Tier hubTier() const;
    [[nodiscard]] Theme::Mode themeMode() const;
    void setThemeMode(Theme::Mode mode);

    // The settings overlay exposes the developer card only in alpha builds or
    // when the backend profile says the account is an admin. Tests use this to
    // pin the "no admin card without permission" rule.
    [[nodiscard]] bool adminCardExists() const;

    void setAdminForTesting(bool admin);

public slots:
    void onPlayClicked();
    void showUpdateAvailable(const QString &version);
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

private:
    void buildUi();
    QWidget *buildHub();
    void buildSettingsOverlay();
    QWidget *makeSettingsCard(const QString &title, QVBoxLayout **bodyOut, QWidget *parent);

    void loadSettings();
    bool saveSettings();
    void applyTheme();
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
    [[nodiscard]] BaseInstance *selectedInstance() const;
    void persistJavaPath(BaseInstance *instance, const QString &javaPath);
    void startLaunch(const AuthSessionPtr &session);
    void finishLaunch();
    void showLaunchFailure(const QString &message);
    void appendLaunchLog(const QString &line);
    void applyTier();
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
    QLabel *m_bannerLabel = nullptr;
    QPushButton *m_serverButton = nullptr;
    QMenu *m_serverMenu = nullptr;
    QLabel *m_serverDetailLabel = nullptr;
    SkinView *m_skinStage = nullptr;
    QLabel *m_nameTag = nullptr;
    QPushButton *m_skinEditButton = nullptr;
    QProgressBar *m_playProgress = nullptr;
    QPushButton *m_playButton = nullptr;
    QLabel *m_launchStatusLabel = nullptr;
    QLabel *m_javaStatusLabel = nullptr;
    QWidget *m_rail = nullptr;
    QLabel *m_railStatusLabel = nullptr;
    QLabel *m_railNewsLabel = nullptr;
    QPushButton *m_settingsButton = nullptr;
    QWidget *m_extraButtonsRow = nullptr;
    Tier m_tier = Tier::Regular;

    // Settings overlay.
    QWidget *m_overlay = nullptr;
    QFrame *m_settingsCard = nullptr;
    QPushButton *m_settingsCloseButton = nullptr;
    QPushButton *m_themeDarkButton = nullptr;
    QPushButton *m_themeLightButton = nullptr;
    QSlider *m_ramSlider = nullptr;
    QLabel *m_ramValueLabel = nullptr;
    QLabel *m_ramInfoLabel = nullptr;
    QPushButton *m_autoRamButton = nullptr;
    QLabel *m_accountLabel = nullptr;
    QPushButton *m_logoutButton = nullptr;
    QPushButton *m_changePasswordButton = nullptr;
    SkinPreviewWidget *m_skinPreview = nullptr;
    QLabel *m_versionLabel = nullptr;
    QPushButton *m_checkUpdateButton = nullptr;
    QPushButton *m_crashButton = nullptr;
    QPushButton *m_openLogButton = nullptr;
    QLabel *m_serverSettingsLabel = nullptr;
    QLabel *m_capabilitiesLabel = nullptr;
    QWidget *m_adminCard = nullptr;
    QPushButton *m_adminButton = nullptr;
    QLineEdit *m_backendUrlEdit = nullptr;
    QPushButton *m_saveBackendButton = nullptr;
    QLabel *m_statusLabel = nullptr;

    // Account/session state.
    QString m_displayName;
    bool m_admin = false;
    bool m_busy = false;
    bool m_offline = false;

    // Launch state.
    InstanceList *m_instanceList = nullptr;
    LaunchTask *m_launchTask = nullptr;
    std::function<QString()> m_javaResolver;
    QString m_javaPath;
    bool m_javaResolved = false;
    bool m_launching = false;
    QString m_lastLaunchError;
    QString m_launchLog;
    int m_selectedInstance = -1;

    QPlainTextEdit *m_hiddenLog = nullptr;
    Theme::Mode m_theme = Theme::Mode::Dark;
    bool m_geometryRestored = false;
};
