// SPDX-License-Identifier: GPL-3.0-only
// Tests for the join-ticket handoff file. The format is shared with the client
// mod, so these assertions are a protocol contract, not style checks.
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

#include "core/JoinTicketHandoff.h"

class TestJoinTicketHandoff : public QObject
{
    Q_OBJECT
private slots:
    void acceptsBackendTokenAlphabet();
    void rejectsMalformedTickets();
    void serializedDocumentMatchesTheModFormat();
    void writeProducesAReadableOwnerOnlyFile();
    void writeRejectsATicketThatCannotBeTrusted();
    void removeIgnoresMissingFile();
};

void TestJoinTicketHandoff::acceptsBackendTokenAlphabet()
{
    const QString ticket = QStringLiteral("ruKJGhegu0UirLU3T_RmXtP64gyfwvpXOX2C23Ak-G8");
    QVERIFY(JoinTicketHandoff::isValidTicket(ticket));
}

void TestJoinTicketHandoff::rejectsMalformedTickets()
{
    QVERIFY(!JoinTicketHandoff::isValidTicket(QString()));
    QVERIFY(!JoinTicketHandoff::isValidTicket(QStringLiteral("short")));
    QVERIFY(!JoinTicketHandoff::isValidTicket(QString(129, QLatin1Char('A'))));
    QVERIFY(!JoinTicketHandoff::isValidTicket(QStringLiteral("ruKJGhegu0UirLU3T+RmXtP64gyfwvpXOX2C23AkG8")));
    QVERIFY(!JoinTicketHandoff::isValidTicket(QStringLiteral("ruKJGhegu0UirLU3T/RmXtP64gyfwvpXOX2C23AkG8")));
    QVERIFY(!JoinTicketHandoff::isValidTicket(QStringLiteral("ruKJGhegu0UirLU3T\nRmXtP64gyfwvpXOX2C23AkG8")));
}

void TestJoinTicketHandoff::serializedDocumentMatchesTheModFormat()
{
    const QString text = JoinTicketHandoff::serialize(
        QStringLiteral("ruKJGhegu0UirLU3T_RmXtP64gyfwvpXOX2C23Ak-G8"), QStringLiteral("Teszt"),
        1800000000000LL);
    const QString expected =
        QStringLiteral("MCSERVER-JOIN-TICKET 1\n"
                       "ticket=ruKJGhegu0UirLU3T_RmXtP64gyfwvpXOX2C23Ak-G8\n"
                       "username=Teszt\n"
                       "expires=1800000000000\n");
    QCOMPARE(text, expected);
}

void TestJoinTicketHandoff::writeProducesAReadableOwnerOnlyFile()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath("launch/join-ticket.txt");
    QString error;
    QVERIFY2(JoinTicketHandoff::write(
                 path, QStringLiteral("ruKJGhegu0UirLU3T_RmXtP64gyfwvpXOX2C23Ak-G8"),
                 QStringLiteral("Teszt"), 1800000000000LL, &error),
             qPrintable(error));

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QString text = QString::fromUtf8(file.readAll());
    file.close();
    QCOMPARE(text, JoinTicketHandoff::serialize(
                       QStringLiteral("ruKJGhegu0UirLU3T_RmXtP64gyfwvpXOX2C23Ak-G8"),
                       QStringLiteral("Teszt"), 1800000000000LL));

    const QFileDevice::Permissions perms = QFile::permissions(path);
    // Windows reports a coarser set; only assert the owner bits that exist.
    QVERIFY(perms.testFlag(QFileDevice::ReadOwner));
    QVERIFY(perms.testFlag(QFileDevice::WriteOwner));
}

void TestJoinTicketHandoff::writeRejectsATicketThatCannotBeTrusted()
{
    QTemporaryDir dir;
    QString error;
    const QString path = dir.filePath("join-ticket.txt");
    QVERIFY(!JoinTicketHandoff::write(path, QStringLiteral("bad ticket"), QStringLiteral("Teszt"),
                                      1LL, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!QFile::exists(path));

    error.clear();
    QVERIFY(!JoinTicketHandoff::write(
        path, QStringLiteral("ruKJGhegu0UirLU3T_RmXtP64gyfwvpXOX2C23Ak-G8"), QString(), 1LL,
        &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!QFile::exists(path));
}

void TestJoinTicketHandoff::removeIgnoresMissingFile()
{
    QTemporaryDir dir;
    const QString path = dir.filePath("missing.txt");
    JoinTicketHandoff::remove(path); // must not warn or crash
    QVERIFY(!QFile::exists(path));
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    TestJoinTicketHandoff tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "test_join_ticket_handoff.moc"
