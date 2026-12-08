// SPDX-License-Identifier: GPL-3.0-only
#include "ConfirmDialog.h"

#include <QApplication>
#include <QEventLoop>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPointer>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

namespace {

constexpr int kCardWidth = 480;
constexpr int kOuterMargin = 24;

} // namespace

ConfirmDialog::ConfirmDialog(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("confirmDialog"));
    setAttribute(Qt::WA_StyledBackground, true);
    setFocusPolicy(Qt::StrongFocus);
    hide();

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(kOuterMargin, kOuterMargin, kOuterMargin, kOuterMargin);
    outer->setAlignment(Qt::AlignCenter);

    m_card = new QFrame(this);
    m_card->setObjectName(QStringLiteral("confirmCard"));
    auto *cardLayout = new QVBoxLayout(m_card);
    cardLayout->setContentsMargins(24, 20, 24, 20);
    cardLayout->setSpacing(12);

    m_title = new QLabel(m_card);
    m_title->setObjectName(QStringLiteral("confirmTitle"));
    m_body = new QLabel(m_card);
    m_body->setObjectName(QStringLiteral("confirmBody"));
    m_body->setTextFormat(Qt::PlainText);
    m_body->setWordWrap(true);
    m_input = new QLineEdit(m_card);
    m_input->setObjectName(QStringLiteral("confirmInput"));
    m_input->setClearButtonEnabled(true);
    m_input->hide();
    m_hint = new QLabel(m_card);
    m_hint->setObjectName(QStringLiteral("confirmHint"));
    m_hint->setWordWrap(true);
    m_hint->hide();

    cardLayout->addWidget(m_title);
    cardLayout->addWidget(m_body);
    cardLayout->addWidget(m_input);
    cardLayout->addWidget(m_hint);

    auto *footer = new QHBoxLayout();
    footer->addStretch(1);
    m_cancelButton = new QPushButton(tr("Mégse"), m_card);
    m_cancelButton->setObjectName(QStringLiteral("confirmCancelButton"));
    m_cancelButton->setProperty("secondary", true);
    m_cancelButton->setCursor(Qt::PointingHandCursor);
    m_acceptButton = new QPushButton(tr("Megerősítés"), m_card);
    m_acceptButton->setObjectName(QStringLiteral("confirmAcceptButton"));
    m_acceptButton->setProperty("destructive", true);
    m_acceptButton->setCursor(Qt::PointingHandCursor);
    footer->addWidget(m_cancelButton);
    footer->addWidget(m_acceptButton);
    cardLayout->addLayout(footer);

    outer->addWidget(m_card, 0, Qt::AlignCenter);

    m_armTimer = new QTimer(this);
    m_armTimer->setSingleShot(true);
    connect(m_armTimer, &QTimer::timeout, this, [this]() {
        m_armed = true;
        m_countdownTimer->stop();
        // Keep the hint line instead of hiding it: the card must not change
        // height under the pointer when the delay ends.
        updateCountdown();
        updateAcceptEnabled();
    });

    m_countdownTimer = new QTimer(this);
    m_countdownTimer->setInterval(1000);
    connect(m_countdownTimer, &QTimer::timeout, this, [this]() { updateCountdown(); });

    connect(m_cancelButton, &QPushButton::clicked, this, &ConfirmDialog::reject);
    connect(m_acceptButton, &QPushButton::clicked, this, &ConfirmDialog::accept);
    connect(m_input, &QLineEdit::textChanged, this,
            [this](const QString &) { updateAcceptEnabled(); });
    // Enter in the field confirms once the guards allow it; otherwise it does
    // nothing instead of bypassing the typed confirmation.
    connect(m_input, &QLineEdit::returnPressed, this, [this]() {
        if (m_acceptButton->isEnabled())
            accept();
    });

    // Tab must stay inside the modal. The dialog is an in-window overlay, so
    // without this the focus chain would walk into the widgets behind the scrim.
    m_input->installEventFilter(this);
    m_cancelButton->installEventFilter(this);
    m_acceptButton->installEventFilter(this);

    updateAcceptEnabled();
}

void ConfirmDialog::setTitle(const QString &title)
{
    m_title->setText(title);
}

void ConfirmDialog::setBody(const QString &body)
{
    m_body->setText(body);
}

void ConfirmDialog::setConfirmText(const QString &text)
{
    m_acceptButton->setText(text);
}

void ConfirmDialog::setRequiredText(const QString &required)
{
    m_requiredText = required;
    if (m_requiredText.isEmpty()) {
        m_input->clear();
        m_input->hide();
    } else {
        m_input->setPlaceholderText(m_requiredText);
        m_input->show();
    }
    updateAcceptEnabled();
}

void ConfirmDialog::setArmDelayMs(int ms)
{
    m_armDelayMs = qMax(0, ms);
}

void ConfirmDialog::setUiScale(qreal scale)
{
    m_uiScale = qBound(0.85, scale, 1.5);
    updateCardGeometry();
}

QPushButton *ConfirmDialog::confirmButton() const
{
    return m_acceptButton;
}

QPushButton *ConfirmDialog::cancelButton() const
{
    return m_cancelButton;
}

QLineEdit *ConfirmDialog::input() const
{
    return m_input->isVisible() ? m_input : nullptr;
}

bool ConfirmDialog::ask(QWidget *host, const QString &title, const QString &body,
                        const QString &confirmText, const QString &requiredText,
                        int armDelayMs, qreal uiScale)
{
    if (host == nullptr)
        return false;

    QPointer<ConfirmDialog> dialog = new ConfirmDialog(host);
    dialog->setTitle(title);
    dialog->setBody(body);
    dialog->setConfirmText(confirmText);
    dialog->setRequiredText(requiredText);
    dialog->setArmDelayMs(armDelayMs);
    dialog->setUiScale(uiScale);

    QEventLoop loop;
    bool accepted = false;
    QObject::connect(dialog, &ConfirmDialog::confirmed, &loop, [&accepted, &loop]() {
        accepted = true;
        loop.quit();
    });
    QObject::connect(dialog, &ConfirmDialog::cancelled, &loop, &QEventLoop::quit);
    // Closing the window while the modal is up must not leave the nested loop
    // running with no visible window: the dialog dies with its host, so bail out.
    QObject::connect(dialog, &QObject::destroyed, &loop, &QEventLoop::quit);
    dialog->open();
    loop.exec();
    if (dialog != nullptr)
        dialog->deleteLater();
    return accepted;
}

void ConfirmDialog::open()
{
    m_accepted = false;
    // Every opening starts from the safe state: the delay and the typed match
    // apply again, so a reopened dialog cannot inherit an unlocked button.
    m_armed = m_armDelayMs <= 0;
    m_secondsLeft = m_armed ? 0 : qMax(1, (m_armDelayMs + 999) / 1000);
    if (m_input->isVisible())
        m_input->clear();
    m_hint->hide();
    updateAcceptEnabled();

    if (parentWidget() != nullptr)
        setGeometry(parentWidget()->rect());
    updateCardGeometry();
    show();
    raise();
    setFocus(Qt::OtherFocusReason);
    if (m_input->isVisible())
        m_input->setFocus(Qt::OtherFocusReason);
    else
        m_cancelButton->setFocus(Qt::OtherFocusReason);

    if (!m_armed) {
        // Show the full delay first; the countdown ticks once per second.
        m_hint->setText(
            tr("A megerősítés %1 másodperc múlva engedélyezett.").arg(m_secondsLeft));
        m_hint->show();
        updateCardGeometry();
        m_countdownTimer->start();
        m_armTimer->start(qMax(0, m_armDelayMs));
    }
}

void ConfirmDialog::reject()
{
    if (!isVisible())
        return;
    hide();
    m_armTimer->stop();
    m_countdownTimer->stop();
    emit cancelled();
}

void ConfirmDialog::accept()
{
    if (!isVisible() || !m_acceptButton->isEnabled())
        return;
    m_accepted = true;
    hide();
    m_armTimer->stop();
    m_countdownTimer->stop();
    emit confirmed();
}

void ConfirmDialog::updateAcceptEnabled()
{
    const bool typed = m_requiredText.isEmpty()
                       || m_input->text().trimmed() == m_requiredText;
    m_acceptButton->setEnabled(m_armed && typed);
    if (!m_armed) {
        m_acceptButton->setToolTip(
            tr("A megerősítés %1 másodperc után engedélyezett.").arg(m_secondsLeft));
    } else if (!typed) {
        m_acceptButton->setToolTip(tr("Írd be a kért szöveget a megerősítéshez."));
    } else {
        m_acceptButton->setToolTip(QString());
    }
    // Once the delay is over the hint stays visible (the card must not resize),
    // but it only claims "enabled" when the typed guard is actually satisfied.
    if (m_armed && m_hint->isVisible())
        m_hint->setText(armedHintText());
}

QString ConfirmDialog::armedHintText() const
{
    const bool typed = m_requiredText.isEmpty()
                       || m_input->text().trimmed() == m_requiredText;
    return typed ? tr("A megerősítés engedélyezett.")
                 : tr("A késleltetés letelt; írd be a kért szöveget.");
}

void ConfirmDialog::updateCountdown()
{
    m_secondsLeft = qMax(0, m_secondsLeft - 1);
    if (m_secondsLeft > 0) {
        m_hint->setText(tr("A megerősítés %1 másodperc múlva engedélyezett.")
                            .arg(m_secondsLeft));
    } else {
        m_hint->setText(armedHintText());
    }
    m_hint->show();
    updateAcceptEnabled();
    updateCardGeometry();
}

void ConfirmDialog::updateCardGeometry()
{
    if (m_card == nullptr)
        return;
    const int available = qMax(320, width() - 2 * kOuterMargin);
    m_card->setFixedWidth(qMin(qRound(kCardWidth * m_uiScale), available));
    m_card->setMaximumHeight(qMax(200, height() - 2 * kOuterMargin));
}

void ConfirmDialog::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (parentWidget() != nullptr && parentWidget()->isVisible())
        setGeometry(parentWidget()->rect());
    updateCardGeometry();
}

void ConfirmDialog::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    updateCardGeometry();
}

void ConfirmDialog::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        reject();
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        if (m_acceptButton->isEnabled()) {
            accept();
            event->accept();
            return;
        }
    }
    QWidget::keyPressEvent(event);
}

void ConfirmDialog::mousePressEvent(QMouseEvent *event)
{
    // Only the veil reacts. Clicking outside the card cancels, which is the safe
    // direction for a destructive action.
    if (m_card != nullptr && !m_card->geometry().contains(event->pos())) {
        reject();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

bool ConfirmDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::KeyPress) {
        auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Tab || key->key() == Qt::Key_Backtab) {
            cycleFocus(key->key() == Qt::Key_Tab);
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void ConfirmDialog::cycleFocus(bool forward)
{
    // Keyboard focus stays inside the modal: input -> cancel -> accept -> input.
    QWidget *order[3] = {m_input->isVisible() ? static_cast<QWidget *>(m_input) : nullptr,
                         m_cancelButton, m_acceptButton};
    QWidget *current = QApplication::focusWidget();
    int index = -1;
    for (int i = 0; i < 3; ++i) {
        if (order[i] == current) {
            index = i;
            break;
        }
    }
    for (int step = 1; step <= 3; ++step) {
        const int candidate = forward ? (index + step + 3) % 3 : (index - step + 6) % 3;
        if (order[candidate] != nullptr && order[candidate]->isEnabled()) {
            order[candidate]->setFocus(Qt::TabFocusReason);
            return;
        }
    }
}
