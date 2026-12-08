// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QString>
#include <QWidget>

class QFrame;
class QLabel;
class QLineEdit;
class QPushButton;
class QTimer;

// The one modal for destructive actions (design 7.3.4): 480 lp card, scrim on
// top of the overlay scrim, header + body + footer (Mégse / destructive
// confirm). It is an in-window overlay instead of a QDialog window so the scrim
// really stacks on the settings scrim, and so the card follows the launcher
// theme and the damped uiScale.
//
// Two optional guards come from the design table:
//   * a typed confirmation (the player types the username, or "TÖRLÉS"),
//   * a short arm delay during which the destructive button is disabled.
class ConfirmDialog : public QWidget
{
    Q_OBJECT

public:
    explicit ConfirmDialog(QWidget *parent = nullptr);

    void setTitle(const QString &title);
    void setBody(const QString &body);
    void setConfirmText(const QString &text);
    // Exact text the player must type before the destructive button unlocks.
    // An empty value removes the requirement.
    void setRequiredText(const QString &required);
    // The destructive button stays disabled for this many milliseconds after
    // the dialog appears (design: profile deletion waits 3 s).
    void setArmDelayMs(int ms);
    void setUiScale(qreal scale);

    [[nodiscard]] QPushButton *confirmButton() const;
    [[nodiscard]] QPushButton *cancelButton() const;
    [[nodiscard]] QLineEdit *input() const;

    // Shows the overlay and blocks in a local event loop until the player
    // confirms or cancels. `host` is the widget the overlay covers; while the
    // settings overlay is open it is passed as the host so the scrims stack.
    // `uiScale` mirrors the launcher's damped scale, so the card grows with the
    // settings card at 125-200% instead of staying a narrow fixed width.
    static bool ask(QWidget *host, const QString &title, const QString &body,
                    const QString &confirmText, const QString &requiredText = QString(),
                    int armDelayMs = 0, qreal uiScale = 1.0);

    void open();
    void reject();
    void accept();

signals:
    void confirmed();
    void cancelled();

protected:
    void showEvent(QShowEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void updateAcceptEnabled();
    void updateCountdown();
    void updateCardGeometry();
    void cycleFocus(bool forward);
    [[nodiscard]] QString armedHintText() const;

    QString m_requiredText;
    int m_armDelayMs = 0;
    int m_secondsLeft = 0;
    bool m_armed = true;
    bool m_accepted = false;
    qreal m_uiScale = 1.0;

    QFrame *m_card = nullptr;
    QLabel *m_title = nullptr;
    QLabel *m_body = nullptr;
    QLabel *m_hint = nullptr;
    QLineEdit *m_input = nullptr;
    QPushButton *m_acceptButton = nullptr;
    QPushButton *m_cancelButton = nullptr;
    QTimer *m_armTimer = nullptr;
    QTimer *m_countdownTimer = nullptr;
};
