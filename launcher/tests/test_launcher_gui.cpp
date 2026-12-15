// SPDX-License-Identifier: GPL-3.0-only
// Deterministic, offscreen tests for the new GUI foundation: the token palette
// from docs/LAUNCHER_GUI_DESIGN.md chapter 6, the window sizing rules from
// chapter 5, the data model of chapter 10 and the auth card of chapter 7.
#include <QtTest>

#include <QImage>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalSpy>
#include <QStackedWidget>

#include "gui/AuthView.h"
#include "gui/HubBackdrop.h"
#include "gui/ServerConfig.h"
#include "gui/Theme.h"
#include "gui/WindowGeometry.h"

class TestLauncherGui : public QObject
{
    Q_OBJECT

private slots:
    void tokensMeetContrastInBothThemes();
    void styleSheetIsGeneratedFromTheTokens();
    void firstOpenIsSixteenNineAndFitsEveryScreen();
    void restoreKeepsTheWindowOnScreen();
    void restoreFallsBackToTheNearestMonitor();
    void serverConfigParsesAndDropsUnsafeValues();
    void serverConfigVersionRule();
    void serverConfigVersionGateAndLinkFlags();
    void scrimNeverFallsBelowThemeFloor();
    void accentOverrideNeedsReadablePair();
    void blurredCoverKeepsTheRequestedSize();
    void authRegistrationRules();
    void authPasswordStrength();
    void authShowsOneFormAtATime();
    void authEyeToggleKeepsTheFocus();
    void authCardFitsTheVisibleForm();
    void authRefusesInvalidRegistrationBeforeEmitting();
    void authEmitsRegistrationWhenValid();
};

void TestLauncherGui::tokensMeetContrastInBothThemes()
{
    for (Theme::Mode mode : {Theme::Mode::Dark, Theme::Mode::Light}) {
        const Theme::Palette p = Theme::palette(mode);
        const struct {
            QColor fg;
            QColor bg;
            const char *what;
        } pairs[] = {
            {p.textPrimary, p.bgBase, "primary text on window"},
            {p.textSecondary, p.bgBase, "secondary text on window"},
            {p.textMuted, p.surface1, "muted text on a card"},
            {p.onAccent, p.accentFill, "play button label"},
            {p.accent, p.bgBase, "accent text"},
            {p.danger, p.bgBase, "error text"},
            {p.warning, p.bgBase, "warning text"},
        };
        for (const auto &pair : pairs) {
            const double ratio = Theme::contrastRatio(pair.fg, pair.bg);
            QVERIFY2(ratio >= 4.5,
                     qPrintable(QStringLiteral("%1 in %2: %3:1")
                                    .arg(QString::fromLatin1(pair.what),
                                         Theme::modeName(mode))
                                    .arg(ratio, 0, 'f', 2)));
        }
    }
}

void TestLauncherGui::styleSheetIsGeneratedFromTheTokens()
{
    const Theme::Palette dark = Theme::palette(Theme::Mode::Dark);
    const QString qss = Theme::styleSheet(Theme::Mode::Dark);
    QVERIFY2(qss.contains(dark.accentFill.name(), Qt::CaseInsensitive),
             "the primary button colour must come from the accentFill token");
    QVERIFY2(!qss.contains(QStringLiteral("#3f8f6e"), Qt::CaseInsensitive),
             "the old 3.9:1 accent must not survive the token switch");
    QVERIFY(qss.contains(QStringLiteral("authCard")));

    // Light is not the dark sheet with a different name.
    QVERIFY(Theme::styleSheet(Theme::Mode::Light)
            != Theme::styleSheet(Theme::Mode::Dark));
    QCOMPARE(Theme::modeFromName(QStringLiteral("light")), Theme::Mode::Light);
    QCOMPARE(Theme::modeFromName(QStringLiteral("bogus"), Theme::Mode::Dark), Theme::Mode::Dark);
}

void TestLauncherGui::firstOpenIsSixteenNineAndFitsEveryScreen()
{
    const QRect fhd(0, 0, 1920, 1080);
    const QSize size = WindowGeometry::firstOpenSize(fhd);
    QCOMPARE(size, QSize(1024, 576));

    const QRect rect = WindowGeometry::firstOpenRect(fhd);
    QVERIFY(fhd.contains(rect));
    // QRect::center() truncates odd differences, so allow one logical pixel.
    QVERIFY(qAbs(rect.center().x() - fhd.center().x()) <= 1);
    QVERIFY(qAbs(rect.center().y() - fhd.center().y()) <= 1);

    // A small work area must never produce an oversized window.
    for (const QRect &area : {QRect(0, 0, 800, 600), QRect(0, 0, 640, 480),
                              QRect(0, 0, 1024, 600), QRect(0, 0, 480, 270)}) {
        const QSize fitted = WindowGeometry::firstOpenSize(area);
        QVERIFY2(area.width() >= fitted.width() && area.height() >= fitted.height(),
                 qPrintable(QStringLiteral("%1x%2 does not fit %3x%4")
                                .arg(fitted.width())
                                .arg(fitted.height())
                                .arg(area.width())
                                .arg(area.height())));
    }

    // The minimum is the documented 480x300 and the default is 16:9.
    QCOMPARE(WindowGeometry::minimumSize(), QSize(480, 300));
    QCOMPARE(WindowGeometry::firstOpenSize(QRect(0, 0, 1280, 720)), QSize(1024, 576));
}

void TestLauncherGui::restoreKeepsTheWindowOnScreen()
{
    const QList<QRect> areas = {QRect(0, 0, 1920, 1040)};

    // Pulled almost completely off the right edge: at least 160 px must remain.
    const QRect saved(1900, 100, 1024, 576);
    const QRect restored = WindowGeometry::clampRestored(saved, areas);
    QVERIFY(restored.intersected(areas.first()).width() >= WindowGeometry::kMinVisibleWidth);
    QVERIFY(restored.intersected(areas.first()).height() >= WindowGeometry::kMinVisibleHeight);

    // Above the work area: the title bar may not be hidden under the taskbar.
    const QRect above(-200, -400, 1024, 576);
    const QRect lifted = WindowGeometry::clampRestored(above, areas);
    QVERIFY2(lifted.top() >= areas.first().top(), "the title bar must stay reachable");
    QVERIFY(lifted.intersected(areas.first()).width() >= WindowGeometry::kMinVisibleWidth);
}

void TestLauncherGui::restoreFallsBackToTheNearestMonitor()
{
    const QList<QRect> areas = {QRect(0, 0, 1920, 1040), QRect(1920, 0, 1280, 1000)};

    // Saved on a third monitor that no longer exists: open on the closest one.
    const QRect saved(4000, 200, 1024, 576);
    const QRect restored = WindowGeometry::clampRestored(saved, areas);
    QVERIFY(QRect(0, 0, 3200, 1040).contains(restored));
    QVERIFY(restored.width() >= WindowGeometry::kMinWidth);
    QVERIFY(restored.height() >= WindowGeometry::kMinHeight);

    // Invalid input falls back to the first-open geometry instead of escaping.
    QCOMPARE(WindowGeometry::clampRestored(QRect(), areas),
             WindowGeometry::firstOpenRect(areas.first()));
}

void TestLauncherGui::serverConfigParsesAndDropsUnsafeValues()
{
    const QByteArray payload = R"JSON(
      {"servers": [
        {
          "id": "sajat-szerver",
          "display_name": "Saját Szerver",
          "banner_url": "https://cdn.example.com/banner.png",
          "background": {
            "light": "https://cdn.example.com/light.png",
            "dark": "javascript:alert(1)",
            "blur": 80,
            "scrim": 40
          },
          "theme": { "accent_fill": "#276B4C", "on_accent": "#FFFFFF" },
          "play_button": { "label": "INDÍTÁS", "texture": "file:///c:/secret.png" },
          "links": [
            { "id": "shop", "label": "Bolt", "url": "https://shop.example.com" },
            { "id": "bad", "label": "Bad", "url": "data:text/html,hi" }
          ],
          "cards": [ { "id": "s", "type": "server_status" }, { "id": "u", "type": "mystery" } ],
          "min_launcher_version": "1.4.0",
          "some_future_field": { "kept": "ignored" }
        },
        { "id": "no-name" }
      ]}
    )JSON";

    const ServerConfig::ParseResult parsed =
        ServerConfig::parse(payload, QStringLiteral("1.4.0"));
    QCOMPARE(parsed.servers.size(), 1);
    const ServerConfig::Server &server = parsed.servers.first();
    QCOMPARE(server.id, QStringLiteral("sajat-szerver"));
    QCOMPARE(server.displayName, QStringLiteral("Saját Szerver"));
    QCOMPARE(server.bannerUrl, QStringLiteral("https://cdn.example.com/banner.png"));
    QVERIFY2(server.background.dark.isEmpty(), "javascript: must never reach the background");
    QCOMPARE(server.background.blur, 24);   // clamped into 0..24
    QCOMPARE(server.background.scrim, 40);  // percentages pass through
    QCOMPARE(server.playButton.texture, QString()); // file: is not a safe asset URL
    QCOMPARE(server.links.size(), 1);
    QCOMPARE(server.links.first().id, QStringLiteral("shop"));
    QCOMPARE(server.cardTypes, QStringList{QStringLiteral("server_status")});
    QCOMPARE(server.accentFill, QStringLiteral("#276B4C"));

    QVERIFY(!ServerConfig::isSafeUrl(QStringLiteral("http://example.com")));
    QVERIFY(ServerConfig::isSafeUrl(QStringLiteral("http://localhost:8080/x")));
    QVERIFY(!ServerConfig::isSafeUrl(QStringLiteral("javascript:alert(1)")));

    // A garbage payload degrades to the default theme, it does not throw.
    const ServerConfig::ParseResult broken = ServerConfig::parse(QByteArray("{nope"));
    QVERIFY(broken.servers.isEmpty());
    QVERIFY(!broken.warnings.isEmpty());
}

void TestLauncherGui::serverConfigVersionRule()
{
    QVERIFY(ServerConfig::versionAtLeast(QStringLiteral("1.4.0"), QStringLiteral("1.4.0")));
    QVERIFY(ServerConfig::versionAtLeast(QStringLiteral("1.10.0"), QStringLiteral("1.4.0")));
    QVERIFY(!ServerConfig::versionAtLeast(QStringLiteral("1.3.9"), QStringLiteral("1.4.0")));
    QVERIFY(ServerConfig::versionAtLeast(QStringLiteral("2.0"), QStringLiteral("1.9.9")));
    // A typo in the config must not lock every player out.
    QVERIFY(ServerConfig::versionAtLeast(QStringLiteral("1.0.0"), QStringLiteral("latest")));

    const ServerConfig::ParseResult result = ServerConfig::parse(
        R"JSON({"servers":[{"id":"a","display_name":"A","min_launcher_version":"9.0.0"}]})JSON",
        QStringLiteral("1.4.0"));
    QCOMPARE(result.servers.size(), 1);
    QVERIFY(!result.warnings.isEmpty());
}

void TestLauncherGui::serverConfigVersionGateAndLinkFlags()
{
    const QByteArray payload = R"JSON({"servers":[
      {"id":"a","display_name":"A","min_launcher_version":"9.0.0",
       "links":[
         {"id":"news","label":"Hírek","url":"https://example.com/news","new":true},
         {"id":"bad","label":"Bad","url":"http://example.com"}]}]})JSON";
    const ServerConfig::ParseResult parsed =
        ServerConfig::parse(payload, QStringLiteral("0.1.0"));
    QCOMPARE(parsed.servers.size(), 1);
    const ServerConfig::Server &server = parsed.servers.first();
    QVERIFY(ServerConfig::requiresUpdate(server, QStringLiteral("0.1.0")));
    QVERIFY(ServerConfig::requiresUpdate(server, QStringLiteral("8.9")));
    QVERIFY(!ServerConfig::requiresUpdate(server, QStringLiteral("9.0.0")));
    QVERIFY(!ServerConfig::requiresUpdate(server, QStringLiteral("9.1.0")));

    QCOMPARE(server.links.size(), 1); // plain http on a public host is dropped
    QVERIFY(server.links.first().isNew);
    QCOMPARE(server.links.first().label, QStringLiteral("Hírek"));
}

void TestLauncherGui::scrimNeverFallsBelowThemeFloor()
{
    // 72% and 82% are the dark and light token strengths; the server cannot
    // weaken either one, because the text contrast floor depends on it.
    QCOMPARE(ServerConfig::effectiveScrimAlpha(72, 184), 184);
    QCOMPARE(ServerConfig::effectiveScrimAlpha(82, 209), 209);
    QCOMPARE(ServerConfig::effectiveScrimAlpha(0, 184), 184);
    QCOMPARE(ServerConfig::effectiveScrimAlpha(-20, 184), 184);

    // Strengthening is allowed, clamped to a fully opaque scrim.
    QCOMPARE(ServerConfig::effectiveScrimAlpha(100, 184), 255);
    QCOMPARE(ServerConfig::effectiveScrimAlpha(250, 184), 255);
    QVERIFY(ServerConfig::effectiveScrimAlpha(90, 100) > 100);
    QCOMPARE(ServerConfig::effectiveScrimAlpha(0, 0), 0);
}

void TestLauncherGui::accentOverrideNeedsReadablePair()
{
    const Theme::Palette base = Theme::palette(Theme::Mode::Dark);

    bool accepted = false;
    const Theme::Palette custom =
        Theme::paletteWithAccent(Theme::Mode::Dark, QColor(QStringLiteral("#276B4C")),
                                 QColor(QStringLiteral("#FFFFFF")), &accepted);
    QVERIFY(accepted);
    QCOMPARE(custom.accentFill, QColor(QStringLiteral("#276B4C")));
    QCOMPARE(custom.onAccent, QColor(QStringLiteral("#FFFFFF")));
    QVERIFY(Theme::contrastRatio(custom.onAccent, custom.accentFill) >= 4.5);
    QVERIFY(custom.accentFillHover != custom.accentFill);
    QVERIFY(custom.accentFillPressed != custom.accentFill);
    QVERIFY(Theme::contrastRatio(custom.onAccent, custom.accentFillHover) >= 4.5);

    // Only the accent tokens move; every measured token stays the same.
    QCOMPARE(custom.bgBase, base.bgBase);
    QCOMPARE(custom.scrim, base.scrim);
    QCOMPARE(custom.textPrimary, base.textPrimary);

    // The generated sheet really carries the accepted fill.
    QVERIFY(Theme::styleSheet(custom).contains(custom.accentFill.name(), Qt::CaseInsensitive));

    // White on white is 1:1: rejected, and the base palette survives intact.
    bool rejectedAccepted = true;
    const Theme::Palette rejected =
        Theme::paletteWithAccent(Theme::Mode::Dark, QColor(Qt::white), QColor(Qt::white),
                                 &rejectedAccepted);
    QVERIFY(!rejectedAccepted);
    QCOMPARE(rejected.accentFill, base.accentFill);
    QCOMPARE(rejected.onAccent, base.onAccent);
    QCOMPARE(rejected.accent, base.accent);

    // Missing colours are not partially applied either.
    bool invalidAccepted = true;
    const Theme::Palette light = Theme::palette(Theme::Mode::Light);
    const Theme::Palette invalid =
        Theme::paletteWithAccent(Theme::Mode::Light, QColor(), QColor(Qt::white),
                                 &invalidAccepted);
    QVERIFY(!invalidAccepted);
    QCOMPARE(invalid.accentFill, light.accentFill);

    // A light fill keeps the theme's accent text token: that token reads on
    // bgBase, and a server fill is never a background for it.
    bool lightAccepted = false;
    const Theme::Palette lightFill =
        Theme::paletteWithAccent(Theme::Mode::Light, QColor(QStringLiteral("#F2C14E")),
                                 QColor(QStringLiteral("#16191F")), &lightAccepted);
    QVERIFY(lightAccepted);
    QVERIFY(Theme::contrastRatio(lightFill.onAccent, lightFill.accentFill) >= 4.5);
    QCOMPARE(lightFill.accent, Theme::palette(Theme::Mode::Light).accent);
    QVERIFY(Theme::contrastRatio(lightFill.accent, lightFill.bgBase) >= 4.5);

    // In dark mode the theme's light accent still reads on the dark background,
    // so a light server fill does not downgrade the accent token.
    bool darkLightAccepted = false;
    const Theme::Palette darkLightFill =
        Theme::paletteWithAccent(Theme::Mode::Dark, QColor(QStringLiteral("#F2C14E")),
                                 QColor(QStringLiteral("#16191F")), &darkLightAccepted);
    QVERIFY(darkLightAccepted);
    QCOMPARE(darkLightFill.accent, base.accent);
    QVERIFY(Theme::contrastRatio(darkLightFill.accent, darkLightFill.bgBase) >= 4.5);
}

void TestLauncherGui::blurredCoverKeepsTheRequestedSize()
{
    QImage source(640, 320, QImage::Format_ARGB32);
    for (int y = 0; y < source.height(); ++y) {
        for (int x = 0; x < source.width(); ++x) {
            const bool odd = ((x / 80) + (y / 80)) % 2 != 0;
            source.setPixelColor(x, y, odd ? Qt::white : Qt::black);
        }
    }

    const QSize target(200, 120);
    const QImage sharp = HubBackdrop::blurredCover(source, target, 0);
    QCOMPARE(sharp.size(), target);
    const QImage blurred = HubBackdrop::blurredCover(source, target, 24);
    QCOMPARE(blurred.size(), target);
    QVERIFY(sharp != blurred);

    // Degenerate input stays empty; nothing throws or divides by zero.
    QVERIFY(HubBackdrop::blurredCover(QImage(), target, 8).isNull());
    QVERIFY(HubBackdrop::blurredCover(source, QSize(), 8).isNull());

    // No image yet: the widget reports it and keeps mouse events transparent.
    HubBackdrop backdrop;
    backdrop.setBackground(QString(), QString(), Theme::Mode::Light);
    QVERIFY(!backdrop.hasImage());
    QVERIFY(backdrop.lastError().isEmpty());
    QVERIFY(backdrop.testAttribute(Qt::WA_TransparentForMouseEvents));
}

void TestLauncherGui::authRegistrationRules()
{
    QVERIFY(AuthView::isValidDisplayName(QStringLiteral("Kovács István")));
    QVERIFY(!AuthView::isValidDisplayName(QStringLiteral(" K ")));
    QVERIFY(!AuthView::isValidDisplayName(QString(65, QLatin1Char('a'))));

    QVERIFY(AuthView::isValidUsername(QStringLiteral("Steve_01")));
    QVERIFY(!AuthView::isValidUsername(QStringLiteral("ab")));
    QVERIFY(!AuthView::isValidUsername(QString(17, QLatin1Char('a'))));
    // The launcher promises the web form's rule, not the backend's wider one.
    QVERIFY(!AuthView::isValidUsername(QStringLiteral("has-dash")));

    QVERIFY(AuthView::isValidEmail(QStringLiteral("player@example.com")));
    QVERIFY(!AuthView::isValidEmail(QStringLiteral("player@example")));
    QVERIFY(!AuthView::isValidEmail(QStringLiteral("no at sign")));
    QVERIFY(AuthView::isDisposableEmail(QStringLiteral("x@mailinator.com")));
    QVERIFY(AuthView::isDisposableEmail(QStringLiteral("x@MAILINATOR.com")));
    QVERIFY(!AuthView::isDisposableEmail(QStringLiteral("x@example.com")));
}

void TestLauncherGui::authPasswordStrength()
{
    QCOMPARE(AuthView::passwordScore(QStringLiteral("")), 0);
    QCOMPARE(AuthView::passwordScore(QStringLiteral("abcdefgh")), 1);   // 8 characters
    QCOMPARE(AuthView::passwordScore(QStringLiteral("Abcdefg1")), 2);   // + uppercase
    QCOMPARE(AuthView::passwordScore(QStringLiteral("Abcdefg1!")), 3);  // + special
    QCOMPARE(AuthView::passwordScore(QStringLiteral("Abcdefgh1!")), 3); // still under 12
    QCOMPARE(AuthView::passwordScore(QStringLiteral("Abcdefghij1!")), 4); // 12 characters
    QCOMPARE(AuthView::strengthLabel(0), QStringLiteral("Túl rövid"));
    QCOMPARE(AuthView::strengthLabel(1), QStringLiteral("Gyenge"));
    QCOMPARE(AuthView::strengthLabel(2), QStringLiteral("Közepes"));
    QCOMPARE(AuthView::strengthLabel(3), QStringLiteral("Jó"));
    QCOMPARE(AuthView::strengthLabel(4), QStringLiteral("Erős"));

    // Acceptance is the minimum rule (8 characters, uppercase, digit); the
    // special character and the 12-character length only raise the strength.
    QVERIFY(AuthView::isAcceptablePassword(QStringLiteral("Abcdefg1")));
    QVERIFY(AuthView::isAcceptablePassword(QStringLiteral("Abcdefghij1")));
    QVERIFY(!AuthView::isAcceptablePassword(QStringLiteral("Abcdef1")));
    QVERIFY(!AuthView::isAcceptablePassword(QStringLiteral("abcdefgh1")));
    QVERIFY(!AuthView::isAcceptablePassword(QStringLiteral("Abcdefghij")));
}

void TestLauncherGui::authShowsOneFormAtATime()
{
    AuthView view;
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));

    auto *stack = view.findChild<QStackedWidget *>(QStringLiteral("authStack"));
    QVERIFY(stack != nullptr);
    QCOMPARE(stack->currentIndex(), 0);
    QCOMPARE(view.currentView(), AuthView::View::Login);

    auto *toRegister = view.findChild<QPushButton *>(QStringLiteral("showRegisterButton"));
    auto *toLogin = view.findChild<QPushButton *>(QStringLiteral("showLoginButton"));
    QVERIFY(toRegister != nullptr && toLogin != nullptr);

    toRegister->click();
    QCOMPARE(stack->currentIndex(), 1);
    toLogin->click();
    QCOMPARE(stack->currentIndex(), 0);

    // The login and registration forms are never side by side.
    auto *loginPage = view.findChild<QWidget *>(QStringLiteral("loginPage"));
    auto *registerPage = view.findChild<QWidget *>(QStringLiteral("registerPage"));
    QVERIFY(loginPage != nullptr && registerPage != nullptr);
    QVERIFY(loginPage->isVisible() != registerPage->isVisible());
}

void TestLauncherGui::authEyeToggleKeepsTheFocus()
{
    AuthView view;
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));

    auto *password = view.findChild<QLineEdit *>(QStringLiteral("loginPasswordEdit"));
    auto *eye = view.findChild<QPushButton *>(QStringLiteral("loginPasswordToggle"));
    QVERIFY(password != nullptr && eye != nullptr);
    QCOMPARE(password->echoMode(), QLineEdit::Password);

    eye->click();
    QCOMPARE(password->echoMode(), QLineEdit::Normal);
    QVERIFY(password->hasFocus());
    eye->click();
    QCOMPARE(password->echoMode(), QLineEdit::Password);
}

void TestLauncherGui::authCardFitsTheVisibleForm()
{
    AuthView view;
    view.resize(1024, 620);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));

    auto *card = view.findChild<QFrame *>(QStringLiteral("authCard"));
    auto *scroll = view.findChild<QScrollArea *>(QStringLiteral("authScroll"));
    QVERIFY(card != nullptr && scroll != nullptr);

    // The login form is short: the card must not keep the registration height
    // and spread its rows apart with empty filler.
    QTest::qWait(50);
    const int loginHeight = card->height();
    QVERIFY(!scroll->verticalScrollBar()->isVisible());

    // The registration form is taller than the card, so it scrolls inside it
    // and the card still fits the window.
    view.setView(AuthView::View::Register);
    QTest::qWait(50);
    QVERIFY(scroll->verticalScrollBar()->isVisible());
    QVERIFY(card->height() <= view.height());
    QVERIFY(card->height() >= loginHeight);

    view.setView(AuthView::View::Login);
    QTest::qWait(50);
    QVERIFY(!scroll->verticalScrollBar()->isVisible());

    // A larger window grows the card a little instead of stretching the form.
    // The window owns the damped scale and passes it here (design 6.6).
    view.resize(1600, 950);
    view.setUiScale(1.236);
    QTest::qWait(50);
    QVERIFY(card->width() > 480);
    QVERIFY(!scroll->verticalScrollBar()->isVisible());
}

void TestLauncherGui::authRefusesInvalidRegistrationBeforeEmitting()
{
    AuthView view;
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    view.setBackendAvailable(true);
    view.setView(AuthView::View::Register);

    QSignalSpy spy(&view, &AuthView::registerRequested);
    auto *name = view.findChild<QLineEdit *>(QStringLiteral("registerDisplayNameEdit"));
    auto *user = view.findChild<QLineEdit *>(QStringLiteral("registerUsernameEdit"));
    auto *email = view.findChild<QLineEdit *>(QStringLiteral("registerEmailEdit"));
    auto *pass = view.findChild<QLineEdit *>(QStringLiteral("registerPasswordEdit"));
    auto *again = view.findChild<QLineEdit *>(QStringLiteral("registerPasswordAgainEdit"));
    auto *button = view.findChild<QPushButton *>(QStringLiteral("registerButton"));
    QVERIFY(name && user && email && pass && again && button);

    name->setText(QStringLiteral("Kovács István"));
    user->setText(QStringLiteral("Steve_01"));
    email->setText(QStringLiteral("not-an-email"));
    pass->setText(QStringLiteral("Abcdefghij1"));
    again->setText(QStringLiteral("Abcdefghij1"));
    button->click();

    QCOMPARE(spy.count(), 0);
    QLabel *emailError = view.errorLabelFor(AuthView::Field::Email);
    QVERIFY(emailError != nullptr && emailError->isVisible());
    QVERIFY(emailError->text().contains(QStringLiteral("e-mail")));

    // Mismatched passwords are caught locally as well.
    email->setText(QStringLiteral("player@example.com"));
    again->setText(QStringLiteral("Different12"));
    button->click();
    QCOMPARE(spy.count(), 0);
    QLabel *againError = view.errorLabelFor(AuthView::Field::PasswordAgain);
    QVERIFY(againError != nullptr && againError->isVisible());
    QVERIFY(againError->text().contains(QStringLiteral("nem egyezik")));

    // A throwaway address is refused with its own message.
    again->setText(QStringLiteral("Abcdefghij1"));
    email->setText(QStringLiteral("player@mailinator.com"));
    button->click();
    QCOMPARE(spy.count(), 0);
    QVERIFY(emailError->text().contains(QStringLiteral("állandó")));
}

void TestLauncherGui::authEmitsRegistrationWhenValid()
{
    AuthView view;
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    view.setBackendAvailable(true);
    view.setView(AuthView::View::Register);

    QSignalSpy spy(&view, &AuthView::registerRequested);
    view.findChild<QLineEdit *>(QStringLiteral("registerDisplayNameEdit"))
        ->setText(QStringLiteral("Kovács István"));
    view.findChild<QLineEdit *>(QStringLiteral("registerUsernameEdit"))
        ->setText(QStringLiteral("Steve_01"));
    view.findChild<QLineEdit *>(QStringLiteral("registerEmailEdit"))
        ->setText(QStringLiteral("player@example.com"));
    view.findChild<QLineEdit *>(QStringLiteral("registerPasswordEdit"))
        ->setText(QStringLiteral("Abcdefghij1"));
    view.findChild<QLineEdit *>(QStringLiteral("registerPasswordAgainEdit"))
        ->setText(QStringLiteral("Abcdefghij1"));
    view.findChild<QPushButton *>(QStringLiteral("registerButton"))->click();

    QCOMPARE(spy.count(), 1);
    const QList<QVariant> args = spy.takeFirst();
    QCOMPARE(args.at(0).toString(), QStringLiteral("Kovács István"));
    QCOMPARE(args.at(1).toString(), QStringLiteral("Steve_01"));
    QCOMPARE(args.at(2).toString(), QStringLiteral("player@example.com"));
    QCOMPARE(args.at(3).toString(), QStringLiteral("Abcdefghij1"));

    // Busy state disables the fields without losing their value.
    view.setBusy(true);
    QVERIFY(!view.findChild<QPushButton *>(QStringLiteral("registerButton"))->isEnabled());
    QCOMPARE(view.findChild<QLineEdit *>(QStringLiteral("registerEmailEdit"))->text(),
             QStringLiteral("player@example.com"));
}

QTEST_MAIN(TestLauncherGui)
#include "test_launcher_gui.moc"
