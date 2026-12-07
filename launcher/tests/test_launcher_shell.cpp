// SPDX-License-Identifier: GPL-3.0-only
// The Java status label shows a full filesystem path inside a narrow column.
// A path is one long word to the line breaker, so without explicit break
// opportunities the label requests its unwrapped width and overflows. These
// tests pin both halves: the helper inserts invisible breaks, and the window
// keeps the whole label inside its column.
#include <QtTest>

#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QPushButton>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTemporaryDir>

#include "core/CredentialRules.h"
#include "core/InstanceList.h"
#include "core/InstancePersistence.h"
#include "core/PathDisplay.h"
#include "core/SettingsStore.h"
#include "gui/MainWindow.h"
#include "minecraft/MinecraftInstance.h"

namespace {

const QChar kSoftBreak(0x200B);

std::unique_ptr<BaseInstance> makeTestInstance(const InstanceMetadata &meta, const QString &rootDir)
{
    auto instance = std::make_unique<MinecraftInstance>();
    instance->setId(meta.id);
    instance->setName(meta.name);
    instance->setInstanceRoot(rootDir);
    instance->load();
    return instance;
}

void writeInstanceMetadata(const QString &rootDir, const QString &id, const QString &name)
{
    QDir().mkpath(rootDir);
    QFile file(rootDir + QStringLiteral("/instance.json"));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;
    file.write(QStringLiteral("{\"id\":\"%1\",\"name\":\"%2\",\"type\":\"MinecraftInstance\"}")
                   .arg(id, name)
                   .toUtf8());
}

} // namespace

class TestLauncherShell : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanup();

    void softBreaksEverySeparatorButKeepsThePath();
    void usernameRulesMatchTheBackend();
    void passwordRulesMatchTheBackend();
    void shellHasFourPagesAndStartsOnPlay();
    void accountPageOffersLoginAndRegistration();
    void registrationRejectsMismatchedPasswordsBeforeSending();
    void longJavaPathStaysInsideItsColumn();
};

void TestLauncherShell::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
}

void TestLauncherShell::cleanup()
{
    QFile::remove(MainWindow::defaultSettingsPath());
}

void TestLauncherShell::softBreaksEverySeparatorButKeepsThePath()
{
    const QString path = QStringLiteral("C:/Program Files/jdk-25/bin/java.exe");
    const QString decorated = PathDisplay::withSoftBreaks(path);

    // The visible text must be unchanged: removing the soft breaks gives back
    // the original path, so copying it still yields a usable path.
    QCOMPARE(QString(decorated).remove(kSoftBreak), path);

    // One break opportunity per separator, in both Windows and POSIX form.
    QCOMPARE(decorated.count(kSoftBreak), path.count(QLatin1Char('/')));
    const QString windows = QStringLiteral("C:\\Program Files\\jdk\\bin\\java.exe");
    QCOMPARE(PathDisplay::withSoftBreaks(windows).count(kSoftBreak),
             windows.count(QLatin1Char('\\')));

    // Degenerate inputs must not gain or lose anything.
    QCOMPARE(PathDisplay::withSoftBreaks(QString()), QString());
    QCOMPARE(PathDisplay::withSoftBreaks(QStringLiteral("java")), QStringLiteral("java"));
}

void TestLauncherShell::usernameRulesMatchTheBackend()
{
    QVERIFY(CredentialRules::isValidUsername(QStringLiteral("abc")));
    QVERIFY(CredentialRules::isValidUsername(QStringLiteral("Steve_01")));
    QVERIFY(CredentialRules::isValidUsername(QStringLiteral("a-b_c")));

    QVERIFY(!CredentialRules::isValidUsername(QString()));
    QVERIFY(!CredentialRules::isValidUsername(QStringLiteral("ab")));       // too short
    QVERIFY(!CredentialRules::isValidUsername(QString(33, QLatin1Char('a')))); // too long
    QVERIFY(!CredentialRules::isValidUsername(QStringLiteral("has space")));
    QVERIFY(!CredentialRules::isValidUsername(QStringLiteral("has.dot")));
    QVERIFY(!CredentialRules::isValidUsername(QStringLiteral("../escape")));
}

void TestLauncherShell::passwordRulesMatchTheBackend()
{
    QVERIFY(CredentialRules::isValidPassword(QStringLiteral("12345678")));
    QVERIFY(!CredentialRules::isValidPassword(QStringLiteral("1234567")));
    QVERIFY(!CredentialRules::isValidPassword(QString()));
}

void TestLauncherShell::shellHasFourPagesAndStartsOnPlay()
{
    MainWindow window;
    QCOMPARE(window.currentPage(), MainWindow::Page::Play);

    // Every navigation entry exists and is checkable, so the sidebar can show
    // which page is open.
    for (const char *name : {"navPlayButton", "navAccountButton", "navSettingsButton",
                             "navToolsButton"}) {
        auto *button = window.findChild<QPushButton *>(QString::fromLatin1(name));
        QVERIFY2(button != nullptr, name);
        QVERIFY2(button->isCheckable(), name);
    }

    window.showPage(MainWindow::Page::Settings);
    QCOMPARE(window.currentPage(), MainWindow::Page::Settings);
    auto *settingsNav = window.findChild<QPushButton *>(QStringLiteral("navSettingsButton"));
    QVERIFY(settingsNav != nullptr && settingsNav->isChecked());
    auto *playNav = window.findChild<QPushButton *>(QStringLiteral("navPlayButton"));
    QVERIFY(playNav != nullptr && !playNav->isChecked());

    window.showPage(MainWindow::Page::Tools);
    QCOMPARE(window.currentPage(), MainWindow::Page::Tools);
}

void TestLauncherShell::accountPageOffersLoginAndRegistration()
{
    MainWindow window;
    for (const char *name : {"loginUsernameEdit", "loginPasswordEdit", "loginButton",
                             "registerUsernameEdit", "registerPasswordEdit",
                             "registerPasswordAgainEdit", "registerButton"}) {
        QVERIFY2(window.findChild<QWidget *>(QString::fromLatin1(name)) != nullptr, name);
    }

    // The two entry points sit on the same page and switch forms rather than
    // opening a modal dialog.
    auto *showRegister = window.findChild<QPushButton *>(QStringLiteral("showRegisterButton"));
    auto *showLogin = window.findChild<QPushButton *>(QStringLiteral("showLoginButton"));
    QVERIFY(showRegister != nullptr && showLogin != nullptr);

    window.showPage(MainWindow::Page::Account);
    auto *stack = window.findChild<QStackedWidget *>(QStringLiteral("accountStack"));
    QVERIFY(stack != nullptr);
    QCOMPARE(stack->currentIndex(), 0);

    showRegister->click();
    QCOMPARE(stack->currentIndex(), 1);
    showLogin->click();
    QCOMPARE(stack->currentIndex(), 0);

    // A form that cannot submit must say why: with no backend configured the
    // hint is visible, and it disappears once one is saved.
    auto *hint = window.findChild<QLabel *>(QStringLiteral("accountBackendHint"));
    QVERIFY(hint != nullptr);
    QVERIFY(hint->isVisibleTo(&window));
    auto *login = window.findChild<QPushButton *>(QStringLiteral("loginButton"));
    QVERIFY(login != nullptr && !login->isEnabled());
}

void TestLauncherShell::registrationRejectsMismatchedPasswordsBeforeSending()
{
    MainWindow window;
    // A backend URL is required for the form to even try; whether a request is
    // actually sent is irrelevant here, because validation must fail first.
    auto *backend = window.findChild<QLineEdit *>(QStringLiteral("backendUrlEdit"));
    auto *save = window.findChild<QPushButton *>(QStringLiteral("saveBackendButton"));
    QVERIFY(backend != nullptr && save != nullptr);
    backend->setText(QStringLiteral("https://api.example.com"));
    save->click();

    auto *user = window.findChild<QLineEdit *>(QStringLiteral("registerUsernameEdit"));
    auto *pass = window.findChild<QLineEdit *>(QStringLiteral("registerPasswordEdit"));
    auto *again = window.findChild<QLineEdit *>(QStringLiteral("registerPasswordAgainEdit"));
    auto *button = window.findChild<QPushButton *>(QStringLiteral("registerButton"));
    auto *message = window.findChild<QLabel *>(QStringLiteral("authMessageLabel"));
    QVERIFY(user != nullptr && pass != nullptr && again != nullptr);
    QVERIFY(button != nullptr && message != nullptr);
    QVERIFY2(button->isEnabled(), "saving a backend URL must enable the registration form");
    auto *hint = window.findChild<QLabel *>(QStringLiteral("accountBackendHint"));
    QVERIFY(hint != nullptr && !hint->isVisibleTo(&window));

    user->setText(QStringLiteral("steve"));
    pass->setText(QStringLiteral("supersecret"));
    again->setText(QStringLiteral("different1"));
    button->click();

    // The mismatch is caught locally: the second field is cleared and the
    // player gets an explanation instead of a generic server error.
    QVERIFY2(message->text().contains(QString::fromUtf8("nem egyezik")),
             qPrintable(message->text()));
    QVERIFY(again->text().isEmpty());
    QVERIFY(message->property("state").toString() == QStringLiteral("error"));

    // A too-short password is refused with its own message.
    pass->setText(QStringLiteral("short"));
    again->setText(QStringLiteral("short"));
    button->click();
    QVERIFY2(message->text().contains(QString::fromUtf8("legalább 8")), qPrintable(message->text()));
}

void TestLauncherShell::longJavaPathStaysInsideItsColumn()
{
    // A path with no spaces is the case word wrap cannot handle on its own.
    const QString longPath =
        QStringLiteral("C:/Users/someplayer/AppData/Local/Programs/EclipseAdoptium/jdk-25.0.5.103-hotspot/bin/java.exe");

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    writeInstanceMetadata(dir.path() + QStringLiteral("/alpha"), QStringLiteral("alpha"),
                          QStringLiteral("Alpha"));

    MainWindow window;
    window.setJavaResolver([longPath] { return longPath; });
    InstanceList list;
    list.setInstancesDir(dir.path());
    list.setInstanceFactory(&makeTestInstance);
    QVERIFY(list.loadList());
    window.setInstanceList(&list);
    window.resize(920, 780);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto *label = window.findChild<QLabel *>(QStringLiteral("javaStatusLabel"));
    QVERIFY(label != nullptr);
    QVERIFY2(label->text().contains(QStringLiteral("Java")), qPrintable(label->text()));

    // The label must fit the column it was given. It is inside a panel with
    // margins, so "fits" means its width does not exceed the parent's.
    QVERIFY2(label->width() <= label->parentWidget()->width(),
             qPrintable(QStringLiteral("label %1 px vs parent %2 px")
                            .arg(label->width())
                            .arg(label->parentWidget()->width())));

    // Wrap opportunities are what make that possible. The window must render
    // the path with soft breaks after every separator; without them the text
    // engine treats the whole path as one word and the layout cannot shrink it.
    QVERIFY2(label->text().contains(QChar(0x200B)),
             "the rendered Java path must contain soft break opportunities");
    QVERIFY2(!label->text().contains(QChar(0x200B) + QStringLiteral("Java")),
             "soft breaks must only follow separators");

    // The full, unbroken path stays reachable through the tooltip, so nothing
    // is hidden from the player.
    QCOMPARE(label->toolTip(), QDir::toNativeSeparators(longPath));
}

QTEST_MAIN(TestLauncherShell)
#include "test_launcher_shell.moc"
