// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QWidget>

#include "Theme.h"

class QFrame;
class QEvent;
class QLabel;
class QLayout;
class QLineEdit;
class QPushButton;
class QScrollArea;
class QStackedWidget;

// The launcher's entry screen (docs/LAUNCHER_GUI_DESIGN.md 7.1): a blurred
// backdrop, one centred card, and exactly one of the login and registration
// forms at a time. The card keeps its position when the view switches; only its
// content changes.
//
// The widget owns no network code. It validates what it can locally and emits
// the request; MainWindow performs it through SessionManager and calls back
// with setBusy()/setError().
class AuthView : public QWidget
{
    Q_OBJECT

public:
    enum class View { Login, Register };
    enum class Field { DisplayName, Username, Email, Password, PasswordAgain };

    explicit AuthView(QWidget *parent = nullptr);

    [[nodiscard]] View currentView() const;
    void setView(View view);

    void setBusy(bool busy);
    void setBackendAvailable(bool available);
    void setSubtitle(const QString &subtitle);
    void setVersionLabel(const QString &version);
    void setRememberedIdentifier(const QString &identifier);
    void setThemeMode(Theme::Mode mode);
    // Damped window scale (docs/LAUNCHER_GUI_DESIGN.md 6.6): the card width and
    // its inner paddings follow it, so a bigger window gives a slightly bigger
    // card instead of a stretched one with empty filler.
    void setUiScale(qreal scale);

    // Card-level message shown above the primary button. Empty hides the bar.
    void setError(const QString &message);
    void clearError();

    // Local rules of 7.1, also used by the tests.
    [[nodiscard]] static bool isValidDisplayName(const QString &name);
    [[nodiscard]] static bool isValidUsername(const QString &username);
    [[nodiscard]] static bool isValidEmail(const QString &email);
    [[nodiscard]] static bool isDisposableEmail(const QString &email);
    // Five criteria, one point each: >=8, digit, uppercase, >=10, special.
    [[nodiscard]] static int passwordScore(const QString &password);
    [[nodiscard]] static QString strengthLabel(int score);
    // Acceptance is the user's rule: >= 8 characters with an uppercase letter
    // and a digit (at least three points).
    [[nodiscard]] static bool isAcceptablePassword(const QString &password);

    // Field-level errors, keyed by the field they belong to.
    [[nodiscard]] QLabel *errorLabelFor(Field field) const;

signals:
    void loginRequested(const QString &identifier, const QString &password);
    void registerRequested(const QString &displayName, const QString &username,
                           const QString &email, const QString &password);
    // The launcher settings are reachable before sign-in too: the backend URL
    // and offline mode live there, and the auth screen is exactly where a
    // first-run player needs them.
    void settingsRequested();
    // The quick light/dark switch, mirrored from the hub so the theme can be
    // flipped from the sign-in and registration pages too.
    void themeToggleRequested();

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    bool event(QEvent *event) override;

private:
    void buildUi();
    QWidget *buildLoginPage();
    QWidget *buildRegisterPage();
    QWidget *buildPasswordField(QLineEdit *edit, const QString &objectPrefix);
    // Card width and paddings for the current uiScale and window size.
    void updateCardMetrics();
    // Re-ask the scroll area and the card for their size hints after the
    // visible page or one of its error labels changed height.
    void refreshPageGeometry();
    void refreshChromeIcons();

    void submitLogin();
    void submitRegistration();
    void updateStrength();
    void updateRegistrationState();
    void validateRegisterField(QLineEdit *edit);
    void setFieldError(QLineEdit *edit, QLabel *label, const QString &message);
    void clearFieldErrors();
    QLineEdit *fieldFor(Field field) const;
    [[nodiscard]] QString fieldErrorText(Field field) const;

    QFrame *m_card = nullptr;
    QLabel *m_title = nullptr;
    QLabel *m_subtitle = nullptr;
    QLabel *m_errorBar = nullptr;
    QLabel *m_backendHint = nullptr;
    QLabel *m_versionLabel = nullptr;
    QPushButton *m_settingsButton = nullptr;
    QPushButton *m_themeButton = nullptr;
    QLayout *m_cardLayout = nullptr;
    QScrollArea *m_scroll = nullptr;
    QStackedWidget *m_stack = nullptr;

    QLineEdit *m_loginIdentifier = nullptr;
    QLineEdit *m_loginPassword = nullptr;
    QPushButton *m_loginButton = nullptr;

    QLineEdit *m_registerName = nullptr;
    QLineEdit *m_registerUsername = nullptr;
    QLineEdit *m_registerEmail = nullptr;
    QLineEdit *m_registerPassword = nullptr;
    QLineEdit *m_registerPasswordAgain = nullptr;
    QPushButton *m_registerButton = nullptr;

    QList<QFrame *> m_strengthSegments;
    QList<QPushButton *> m_eyeButtons;
    QLabel *m_strengthLabel = nullptr;
    QLabel *m_criteriaLabels[6] = {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
    QLabel *m_registerNudge = nullptr;
    int m_lastStrengthScore = -1;

    QLabel *m_loginIdentifierError = nullptr;
    QLabel *m_loginPasswordError = nullptr;
    QLabel *m_registerNameError = nullptr;
    QLabel *m_registerUsernameError = nullptr;
    QLabel *m_registerEmailError = nullptr;
    QLabel *m_registerPasswordError = nullptr;
    QLabel *m_registerPasswordAgainError = nullptr;

    bool m_busy = false;
    bool m_backendAvailable = false;
    qreal m_uiScale = 1.0;
    Theme::Mode m_mode = Theme::Mode::Dark;
};
