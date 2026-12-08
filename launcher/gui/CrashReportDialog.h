// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QDialog>
#include <QString>

class QCheckBox;
class QLabel;
class QTextEdit;
class QLineEdit;
class QPushButton;

// Crash report dialog: Close / Send / View logs. Before sending, the dialog
// spells out exactly what leaves the machine (host name, OS, the visible log
// and the optional message), and the log can be left out.
class CrashReportDialog : public QDialog
{
    Q_OBJECT
public:
    explicit CrashReportDialog(const QString &backendUrl, QWidget *parent = nullptr);

    QString userMessage() const;
    QString logText() const;
    void setLogText(const QString &text);
    // The exact values the caller will put in the request; shown to the user so
    // the disclosure is not an abstract "some system information".
    void setMachineInfo(const QString &machine, const QString &os);

signals:
    void sendRequested(const QString &message, const QString &logs);

private slots:
    void onSend();
    void onViewLogs();

private:
    void buildUi();
    void updateDisclosure();
    QString m_backendUrl;
    QString m_machine;
    QString m_os;
    QTextEdit *m_logView = nullptr;
    QLineEdit *m_messageEdit = nullptr;
    QLabel *m_disclosure = nullptr;
    QCheckBox *m_includeLog = nullptr;
    QPushButton *m_sendButton = nullptr;
    QPushButton *m_closeButton = nullptr;
    QPushButton *m_viewLogsButton = nullptr;
};
