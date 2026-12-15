// SPDX-License-Identifier: GPL-3.0-only
#include "CrashReportDialog.h"

#include "core/LogSafetyScanner.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QStyle>
#include <QTextEdit>
#include <QVBoxLayout>

CrashReportDialog::CrashReportDialog(const QString &backendUrl, QWidget *parent)
    : QDialog(parent), m_backendUrl(backendUrl)
{
    setWindowTitle(tr("Crash jelentés"));
    // The launcher stylesheet is applied per window, so a top-level dialog would
    // otherwise keep the native light palette over the dark launcher.
    setObjectName(QStringLiteral("crashDialog"));
    setAttribute(Qt::WA_StyledBackground, true);
    buildUi();
}

void CrashReportDialog::buildUi()
{
    auto *layout = new QVBoxLayout(this);

    auto *info = new QLabel(tr("A launcher összeomlott. Küldj jelentést a fejlesztőknek?"), this);
    info->setWordWrap(true);
    layout->addWidget(info);

    // Design 7.3.4: what is sent must be visible before sending. The values are
    // the exact strings the request carries, not a generic description.
    m_disclosure = new QLabel(this);
    m_disclosure->setObjectName(QStringLiteral("crashReportDisclosure"));
    m_disclosure->setWordWrap(true);
    m_disclosure->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_disclosure);

    m_messageEdit = new QLineEdit(this);
    m_messageEdit->setObjectName(QStringLiteral("crashMessageEdit"));
    m_messageEdit->setPlaceholderText(tr("Opcionális üzenet (mit csináltál?)"));
    layout->addWidget(m_messageEdit);

    m_includeLog = new QCheckBox(tr("A napló csatolása"), this);
    m_includeLog->setObjectName(QStringLiteral("crashLogIncludeCheck"));
    m_includeLog->setChecked(true);
    m_includeLog->setToolTip(
        tr("Ha kikapcsolod, a jelentés csak a gépnevet, az operációs rendszert és "
           "az üzenetedet tartalmazza."));
    layout->addWidget(m_includeLog);

    // The viewer starts collapsed. "Napló megtekintése" reveals it; there is no
    // file picker, because the report can only carry this machine's own log.
    m_logView = new QTextEdit(this);
    m_logView->setObjectName(QStringLiteral("crashLogView"));
    m_logView->setReadOnly(true);
    m_logView->setMaximumHeight(160);
    m_logView->hide();
    layout->addWidget(m_logView);

    m_logHint = new QLabel(this);
    m_logHint->setObjectName(QStringLiteral("crashLogHint"));
    m_logHint->setWordWrap(true);
    m_logHint->hide();
    layout->addWidget(m_logHint);

    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("crashStatus"));
    m_status->setWordWrap(true);
    m_status->hide();
    layout->addWidget(m_status);

    auto *btnRow = new QHBoxLayout();
    m_viewLogsButton = new QPushButton(tr("Napló megtekintése"), this);
    m_viewLogsButton->setObjectName(QStringLiteral("viewLogButton"));
    m_viewLogsButton->setProperty("secondary", true);
    m_closeButton = new QPushButton(tr("Bezárás"), this);
    m_closeButton->setObjectName(QStringLiteral("crashCloseButton"));
    m_sendButton = new QPushButton(tr("Küldés"), this);
    m_sendButton->setObjectName(QStringLiteral("crashSendButton"));
    m_sendButton->setProperty("primary", true);
    btnRow->addWidget(m_viewLogsButton);
    btnRow->addStretch();
    btnRow->addWidget(m_closeButton);
    btnRow->addWidget(m_sendButton);
    layout->addLayout(btnRow);

    connect(m_viewLogsButton, &QPushButton::clicked, this, &CrashReportDialog::onToggleLog);
    connect(m_closeButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_sendButton, &QPushButton::clicked, this, &CrashReportDialog::onSend);
    connect(m_messageEdit, &QLineEdit::textChanged, this,
            [this]() { updateSendState(); });
    connect(m_includeLog, &QCheckBox::toggled, this, [this](bool on) {
        m_logView->setEnabled(on);
        m_viewLogsButton->setEnabled(on);
        m_logHint->hide();
        if (!on)
            m_logView->hide();
        if (!on)
            m_viewLogsButton->setText(tr("Napló megtekintése"));
        updateDisclosure();
        updateSendState();
    });
    updateDisclosure();
    updateSendState();
}

void CrashReportDialog::setMachineInfo(const QString &machine, const QString &os)
{
    m_machine = machine.trimmed();
    m_os = os.trimmed();
    updateDisclosure();
}

void CrashReportDialog::updateDisclosure()
{
    if (m_disclosure == nullptr)
        return;
    const QString machine = m_machine.isEmpty() ? tr("(a gépnév nem olvasható)")
                                                : m_machine;
    const QString os = m_os.isEmpty() ? tr("(az operációs rendszer neve nem olvasható)")
                                      : m_os;
    QString text = tr("A jelentés elküldi: a gép nevét (%1), az operációs rendszer "
                      "nevét (%2), az alábbi üzenetet, ha írtál")
                       .arg(machine, os);
    if (m_includeLog != nullptr && m_includeLog->isChecked())
        text += tr(", és az itt látható naplót (a launcher indítási naplójával együtt).");
    else
        text += tr(". Napló nélkül küldöd el.");
    m_disclosure->setText(text);
}

bool CrashReportDialog::hasLog() const
{
    return m_logView != nullptr && !m_logView->toPlainText().trimmed().isEmpty();
}

QString CrashReportDialog::userMessage() const
{
    return m_messageEdit ? m_messageEdit->text() : QString();
}

QString CrashReportDialog::logText() const
{
    // Unchecked means the log is not sent at all, not merely hidden.
    if (m_includeLog != nullptr && !m_includeLog->isChecked())
        return QString();
    return m_logView ? m_logView->toPlainText() : QString();
}

void CrashReportDialog::setLogText(const QString &text)
{
    if (!m_logView)
        return;
    // Hard cap so a multi-gigabyte log cannot freeze the UI or blow up the
    // report payload. Only the tail is relevant for a crash.
    constexpr int kMaxLogChars = 256 * 1024;
    if (text.size() > kMaxLogChars) {
        m_logView->setPlainText(tr("[A napló csonkolva, teljes hossz: %1 karakter]\n%2")
                                    .arg(QString::number(static_cast<qlonglong>(text.size())),
                                         text.right(kMaxLogChars)));
    } else {
        m_logView->setPlainText(text);
    }
    // Without a log there is nothing to reveal: say that instead of opening an
    // empty viewer or a file dialog.
    const bool available = hasLog();
    m_viewLogsButton->setEnabled(available && m_includeLog->isChecked());
    m_viewLogsButton->setToolTip(available ? tr("A napló megjelenítése a jelentésben.")
                                           : tr("Ezen a gépen még nincs napló."));
    if (!available) {
        m_logView->hide();
        m_viewLogsButton->setText(tr("Napló megtekintése"));
        m_logHint->setText(tr("Még nincs napló ezen a gépen. A jelentés így csak az "
                              "üzenetedet és az alapvető rendszeradatokat tartalmazza."));
        m_logHint->show();
    } else {
        m_logHint->hide();
    }
    updateSendState();
}

void CrashReportDialog::setStatus(const QString &text, bool error)
{
    if (m_status == nullptr)
        return;
    m_status->setText(text);
    m_status->setProperty("error", error);
    m_status->style()->unpolish(m_status);
    m_status->style()->polish(m_status);
    m_status->setVisible(!text.isEmpty());
}

void CrashReportDialog::updateSendState()
{
    if (m_sendButton == nullptr)
        return;
    const bool hasMessage = m_messageEdit != nullptr && !m_messageEdit->text().trimmed().isEmpty();
    const bool includeLog = m_includeLog != nullptr && m_includeLog->isChecked();
    const bool hasLogText = includeLog && hasLog();
    // A report with neither text nor log has nothing to work with, so the send
    // button stays disabled instead of uploading an empty row.
    m_sendButton->setEnabled(hasMessage || hasLogText);
    m_sendButton->setToolTip(m_sendButton->isEnabled()
                                 ? QString()
                                 : tr("Írj pár szót arról, mi történt, vagy csatold a naplót."));
}

void CrashReportDialog::onSend()
{
    const QString message = userMessage();
    const QString logs = logText();
    if (message.trimmed().isEmpty() && logs.trimmed().isEmpty()) {
        setStatus(tr("Üres jelentést nem lehet elküldeni. Írj egy üzenetet, vagy "
                     "csatold a naplót."),
                  true);
        updateSendState();
        return;
    }

    // Local pre-flight: a log that looks like an attack payload is not uploaded.
    // The server repeats this; here it protects the receiving system and the
    // report reader from a malicious log line.
    const LogSafetyScanner::Result scan = LogSafetyScanner::scan(logs);
    if (!scan.safe) {
        setStatus(tr("A napló veszélyesnek tűnő tartalmat tartalmaz (%1), ezért nem "
                     "küldjük el. A jelentést üzenettel, napló nélkül is elküldheted.")
                      .arg(scan.reason),
                  true);
        if (m_includeLog != nullptr && m_includeLog->isChecked()) {
            m_includeLog->setChecked(false); // keeps the button usable without the log
        }
        return;
    }

    if (m_sendButton != nullptr)
        m_sendButton->setEnabled(false);
    emit sendRequested(message, logs);
    accept();
}

void CrashReportDialog::onToggleLog()
{
    if (m_logView == nullptr || m_viewLogsButton == nullptr)
        return;
    if (!hasLog()) {
        // Nothing to show: keep the hint, never a file picker.
        m_logHint->setText(tr("Még nincs napló ezen a gépen."));
        m_logHint->show();
        return;
    }
    const bool show = m_logView->isHidden();
    m_logView->setVisible(show);
    m_viewLogsButton->setText(show ? tr("Napló elrejtése") : tr("Napló megtekintése"));
    if (show)
        m_logView->verticalScrollBar()->setValue(m_logView->verticalScrollBar()->maximum());
}
