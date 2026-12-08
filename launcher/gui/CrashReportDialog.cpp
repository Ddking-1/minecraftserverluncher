// SPDX-License-Identifier: GPL-3.0-only
#include "CrashReportDialog.h"

#include "core/FriendlyError.h"

#include <QDebug>
#include <QCheckBox>
#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QLineEdit>
#include <QPushButton>
#include <QTextEdit>
#include <QVBoxLayout>

CrashReportDialog::CrashReportDialog(const QString &backendUrl, QWidget *parent)
    : QDialog(parent), m_backendUrl(backendUrl)
{
    setWindowTitle(tr("Crash jelentés"));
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
    m_messageEdit->setPlaceholderText(tr("Opcionális üzenet (mit csináltál?)"));
    layout->addWidget(m_messageEdit);

    m_includeLog = new QCheckBox(tr("A napló csatolása"), this);
    m_includeLog->setObjectName(QStringLiteral("crashLogIncludeCheck"));
    m_includeLog->setChecked(true);
    m_includeLog->setToolTip(
        tr("Ha kikapcsolod, a jelentés csak a gépnevet, az operációs rendszert és "
           "az üzenetedet tartalmazza."));
    layout->addWidget(m_includeLog);

    m_logView = new QTextEdit(this);
    m_logView->setReadOnly(true);
    m_logView->setMaximumHeight(160);
    layout->addWidget(m_logView);

    auto *btnRow = new QHBoxLayout();
    m_viewLogsButton = new QPushButton(tr("Napló megtekintése"), this);
    m_closeButton = new QPushButton(tr("Bezárás"), this);
    m_sendButton = new QPushButton(tr("Küldés"), this);
    btnRow->addWidget(m_viewLogsButton);
    btnRow->addStretch();
    btnRow->addWidget(m_closeButton);
    btnRow->addWidget(m_sendButton);
    layout->addLayout(btnRow);

    connect(m_viewLogsButton, &QPushButton::clicked, this, &CrashReportDialog::onViewLogs);
    connect(m_closeButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_sendButton, &QPushButton::clicked, this, &CrashReportDialog::onSend);
    connect(m_includeLog, &QCheckBox::toggled, this, [this](bool on) {
        m_logView->setEnabled(on);
        m_viewLogsButton->setEnabled(on);
        updateDisclosure();
    });
    updateDisclosure();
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
}

void CrashReportDialog::onSend()
{
    if (m_sendButton != nullptr)
        m_sendButton->setEnabled(false);
    emit sendRequested(userMessage(), logText());
    accept();
}

void CrashReportDialog::onViewLogs()
{
    QString path = QFileDialog::getOpenFileName(this, tr("Naplófájl megnyitása"), QString(),
                                                tr("Naplók (*.log *.txt);;Minden fájl (*)"));
    if (path.isEmpty())
        return;
    QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        QMessageBox::warning(
            this, tr("Hiba"),
            FriendlyError::explain(QStringLiteral("could not read log file: file not found")));
        return;
    }
    if (info.size() <= 0) {
        QMessageBox::warning(this, tr("Hiba"),
                             FriendlyError::explain(QStringLiteral("log file is empty")));
        return;
    }
    // Read at most 8 MB; the viewer itself trims further.
    constexpr qint64 kMaxReadBytes = 8 * 1024 * 1024;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "Crash log open failed:" << path << f.errorString();
        QMessageBox::warning(this, tr("Hiba"),
                             FriendlyError::explain(QStringLiteral("could not open log file")));
        return;
    }
    const QByteArray logBytes = f.read(kMaxReadBytes);
    f.close();
    if (logBytes.isEmpty()) {
        qWarning() << "Crash log is empty:" << path;
        QMessageBox::warning(this, tr("Hiba"),
                             FriendlyError::explain(QStringLiteral("could not read log file")));
        return;
    }
    setLogText(QString::fromUtf8(logBytes));
}
