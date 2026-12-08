// SPDX-License-Identifier: GPL-3.0-only
#include "AuthView.h"

#include "Theme.h"

#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QLinearGradient>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QScrollArea>
#include <QStackedWidget>
#include <QStyle>
#include <QVBoxLayout>


namespace {

constexpr int kCardWidth = 480;
constexpr int kCardMinWidth = 320;
constexpr int kWindowMargin = 24;
constexpr int kRootSpacing = 12;

// The stacked widget reports the tallest page by default, which is the
// registration form. The login form would then be laid out inside a card that
// is hundreds of pixels too tall and its rows would spread apart with empty
// filler. The scroll area is sized from the visible page instead (design 7.1),
// so the stack is a plain QStackedWidget.


// The same small blocklist the backend uses. It is feedback, not a security
// boundary: the server refuses the registration regardless.
const QStringList &disposableDomains()
{
    static const QStringList domains = {
        QStringLiteral("10minutemail.com"), QStringLiteral("10minutemail.net"),
        QStringLiteral("burnermail.io"),    QStringLiteral("dispostable.com"),
        QStringLiteral("fakeinbox.com"),    QStringLiteral("getnada.com"),
        QStringLiteral("guerrillamail.com"), QStringLiteral("guerrillamail.net"),
        QStringLiteral("maildrop.cc"),      QStringLiteral("mailinator.com"),
        QStringLiteral("sharklasers.com"),  QStringLiteral("temp-mail.org"),
        QStringLiteral("tempail.com"),      QStringLiteral("tempmail.com"),
        QStringLiteral("tempmail.net"),     QStringLiteral("throwawaymail.com"),
        QStringLiteral("trashmail.com"),    QStringLiteral("yopmail.com"),
    };
    return domains;
}

} // namespace

AuthView::AuthView(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("authView"));
    setMinimumSize(320, 300);
    setStyleSheet(Theme::styleSheet(Theme::Mode::Dark));
    buildUi();
}

void AuthView::buildUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(kWindowMargin, kWindowMargin, kWindowMargin, kWindowMargin);
    root->setSpacing(12);

    m_card = new QFrame(this);
    m_card->setObjectName(QStringLiteral("authCard"));
    m_card->setFixedWidth(kCardWidth);
    // Fixed width, but the height follows the content and may shrink when the
    // window is short: the scroll area inside then starts scrolling.
    m_card->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

    auto *cardLayout = new QVBoxLayout(m_card);
    m_cardLayout = cardLayout;
    cardLayout->setContentsMargins(32, 28, 32, 24);
    cardLayout->setSpacing(12);

    m_title = new QLabel(tr("Üdvözöllek"), m_card);
    m_title->setObjectName(QStringLiteral("authTitle"));
    m_subtitle = new QLabel(tr("Minecraft szerver kliens"), m_card);
    m_subtitle->setObjectName(QStringLiteral("authSubtitle"));
    m_subtitle->setWordWrap(true);

    m_errorBar = new QLabel(m_card);
    m_errorBar->setObjectName(QStringLiteral("authErrorBar"));
    m_errorBar->setWordWrap(true);
    m_errorBar->setTextFormat(Qt::PlainText);
    m_errorBar->hide();

    m_backendHint = new QLabel(
        tr("A bejelentkezéshez előbb add meg a szerver címét a Beállításokban."), m_card);
    m_backendHint->setObjectName(QStringLiteral("authHint"));
    m_backendHint->setWordWrap(true);

    m_stack = new QStackedWidget(m_card);
    m_stack->setObjectName(QStringLiteral("authStack"));
    m_stack->addWidget(buildLoginPage());
    m_stack->addWidget(buildRegisterPage());

    // Registration is taller than a 16:9 card, so the forms live in a scroll
    // area (7.1): no horizontal bar, vertical only when needed.
    m_scroll = new QScrollArea(m_card);
    m_scroll->setObjectName(QStringLiteral("authScroll"));
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setWidgetResizable(true);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_scroll->setWidget(m_stack);

    cardLayout->addWidget(m_title);
    cardLayout->addWidget(m_subtitle);
    cardLayout->addWidget(m_errorBar);
    cardLayout->addWidget(m_backendHint);
    cardLayout->addSpacing(4);
    cardLayout->addWidget(m_scroll, 1);

    // Card in the middle of the content area; the version stays at the bottom
    // left of the window, outside the card.
    auto *centreRow = new QHBoxLayout();
    centreRow->addStretch(1);
    centreRow->addWidget(m_card);
    centreRow->addStretch(1);
    root->addStretch(1);
    root->addLayout(centreRow);
    root->addStretch(2);

    m_versionLabel = new QLabel(this);
    m_versionLabel->setObjectName(QStringLiteral("authVersion"));

    // Bottom-right settings gear (design 7.1 implementation note): without it a
    // first-run or offline player cannot reach the backend URL / offline switch.
    m_settingsButton = new QPushButton(QStringLiteral("⚙"), this);
    m_settingsButton->setObjectName(QStringLiteral("settingsButton"));
    m_settingsButton->setToolTip(tr("Beállítások"));
    m_settingsButton->setAccessibleName(tr("Beállítások"));
    m_settingsButton->setCursor(Qt::PointingHandCursor);
    m_settingsButton->setFixedSize(36, 36);
    connect(m_settingsButton, &QPushButton::clicked, this, &AuthView::settingsRequested);

    auto *footer = new QHBoxLayout();
    footer->addWidget(m_versionLabel, 0, Qt::AlignLeft);
    footer->addStretch(1);
    footer->addWidget(m_settingsButton, 0, Qt::AlignRight);
    root->addLayout(footer);
}

QWidget *AuthView::buildPasswordField(QLineEdit *edit, const QString &objectPrefix)
{
    auto *container = new QWidget(m_card);
    auto *row = new QHBoxLayout(container);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(4);
    row->addWidget(edit, 1);

    auto *eye = new QPushButton(tr("Mutat"), container);
    eye->setObjectName(objectPrefix + QStringLiteral("PasswordToggle"));
    eye->setProperty("class", QStringLiteral("eye"));
    eye->setCheckable(true);
    eye->setCursor(Qt::PointingHandCursor);
    eye->setToolTip(tr("Jelszó megjelenítése"));
    eye->setAccessibleName(tr("Jelszó megjelenítése"));
    connect(eye, &QPushButton::toggled, this, [edit, eye](bool visible) {
        edit->setEchoMode(visible ? QLineEdit::Normal : QLineEdit::Password);
        // Plain text rather than an emoji: the emoji came from a colour font
        // and ignored the theme colour.
        eye->setText(visible ? AuthView::tr("Elrejt") : AuthView::tr("Mutat"));
        eye->setToolTip(visible ? AuthView::tr("Jelszó elrejtése") : AuthView::tr("Jelszó megjelenítése"));
        eye->setAccessibleName(eye->toolTip());
        // Keep focus and cursor where the player left them.
        edit->setFocus(Qt::OtherFocusReason);
    });
    row->addWidget(eye, 0, Qt::AlignBottom);
    return container;
}

QWidget *AuthView::buildLoginPage()
{
    auto *page = new QWidget(m_stack);
    page->setObjectName(QStringLiteral("loginPage"));
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);

    auto *identifierLabel = new QLabel(tr("Felhasználónév vagy e-mail"), page);
    identifierLabel->setObjectName(QStringLiteral("authFieldLabel"));
    m_loginIdentifier = new QLineEdit(page);
    m_loginIdentifier->setObjectName(QStringLiteral("loginUsernameEdit"));
    m_loginIdentifier->setPlaceholderText(tr("Felhasználónév vagy e-mail"));
    m_loginIdentifier->setClearButtonEnabled(true);
    m_loginIdentifierError = new QLabel(page);
    m_loginIdentifierError->setObjectName(QStringLiteral("authFieldError"));
    m_loginIdentifierError->hide();

    auto *passwordLabel = new QLabel(tr("Jelszó"), page);
    passwordLabel->setObjectName(QStringLiteral("authFieldLabel"));
    m_loginPassword = new QLineEdit(page);
    m_loginPassword->setObjectName(QStringLiteral("loginPasswordEdit"));
    m_loginPassword->setPlaceholderText(tr("Jelszó"));
    m_loginPassword->setEchoMode(QLineEdit::Password);
    m_loginPasswordError = new QLabel(page);
    m_loginPasswordError->setObjectName(QStringLiteral("authFieldError"));
    m_loginPasswordError->hide();

    m_loginButton = new QPushButton(tr("Bejelentkezés"), page);
    m_loginButton->setObjectName(QStringLiteral("loginButton"));
    m_loginButton->setProperty("primary", true);
    m_loginButton->setCursor(Qt::PointingHandCursor);
    m_loginButton->setDefault(true);

    auto *switchToRegister = new QPushButton(tr("Még nincs fiókod? Regisztrálj"), page);
    switchToRegister->setObjectName(QStringLiteral("showRegisterButton"));
    switchToRegister->setProperty("link", true);
    switchToRegister->setCursor(Qt::PointingHandCursor);
    switchToRegister->setFlat(true);

    layout->addWidget(identifierLabel);
    layout->addWidget(m_loginIdentifier);
    layout->addWidget(m_loginIdentifierError);
    layout->addSpacing(4);
    layout->addWidget(passwordLabel);
    layout->addWidget(buildPasswordField(m_loginPassword, QStringLiteral("login")));
    layout->addWidget(m_loginPasswordError);
    layout->addSpacing(12);
    layout->addWidget(m_loginButton);
    layout->addSpacing(4);
    layout->addWidget(switchToRegister, 0, Qt::AlignLeft);
    // Any height the scroll area hands out beyond the content stays at the
    // bottom instead of pushing the rows apart.
    layout->addStretch(1);

    connect(m_loginButton, &QPushButton::clicked, this, &AuthView::submitLogin);
    connect(m_loginIdentifier, &QLineEdit::returnPressed, this, [this]() { m_loginPassword->setFocus(); });
    connect(m_loginPassword, &QLineEdit::returnPressed, this, &AuthView::submitLogin);
    connect(switchToRegister, &QPushButton::clicked, this, [this]() {
        clearError();
        setView(View::Register);
    });
    return page;
}

QWidget *AuthView::buildRegisterPage()
{
    auto *page = new QWidget(m_stack);
    page->setObjectName(QStringLiteral("registerPage"));
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    const auto addField = [&](const QString &labelText, QLineEdit *edit, QLabel *error,
                              const QString &hint = QString()) {
        auto *label = new QLabel(labelText, page);
        label->setObjectName(QStringLiteral("authFieldLabel"));
        layout->addWidget(label);
        layout->addWidget(edit);
        layout->addWidget(error);
        if (!hint.isEmpty()) {
            auto *hintLabel = new QLabel(hint, page);
            hintLabel->setObjectName(QStringLiteral("authHint"));
            hintLabel->setWordWrap(true);
            layout->addWidget(hintLabel);
        }
    };

    m_registerName = new QLineEdit(page);
    m_registerName->setObjectName(QStringLiteral("registerDisplayNameEdit"));
    m_registerName->setPlaceholderText(tr("Teljes név"));
    m_registerName->setClearButtonEnabled(true);
    m_registerNameError = new QLabel(page);
    m_registerNameError->setObjectName(QStringLiteral("authFieldError"));
    m_registerNameError->hide();
    addField(tr("Név"), m_registerName, m_registerNameError);

    m_registerUsername = new QLineEdit(page);
    m_registerUsername->setObjectName(QStringLiteral("registerUsernameEdit"));
    m_registerUsername->setPlaceholderText(tr("pl. Steve_01"));
    m_registerUsername->setClearButtonEnabled(true);
    m_registerUsernameError = new QLabel(page);
    m_registerUsernameError->setObjectName(QStringLiteral("authFieldError"));
    m_registerUsernameError->hide();
    addField(tr("Felhasználónév"), m_registerUsername, m_registerUsernameError,
             tr("Ez lesz a Minecraft neved is."));

    m_registerEmail = new QLineEdit(page);
    m_registerEmail->setObjectName(QStringLiteral("registerEmailEdit"));
    m_registerEmail->setPlaceholderText(QStringLiteral("nev@domain.hu"));
    m_registerEmail->setClearButtonEnabled(true);
    m_registerEmailError = new QLabel(page);
    m_registerEmailError->setObjectName(QStringLiteral("authFieldError"));
    m_registerEmailError->hide();
    addField(tr("E-mail"), m_registerEmail, m_registerEmailError);

    m_registerPassword = new QLineEdit(page);
    m_registerPassword->setObjectName(QStringLiteral("registerPasswordEdit"));
    m_registerPassword->setPlaceholderText(tr("Legalább 8 karakter"));
    m_registerPassword->setEchoMode(QLineEdit::Password);
    m_registerPasswordError = new QLabel(page);
    m_registerPasswordError->setObjectName(QStringLiteral("authFieldError"));
    m_registerPasswordError->hide();
    addField(tr("Jelszó"), m_registerPassword, m_registerPasswordError);

    // Strength meter: five segments, a label and the live criteria list. It
    // runs completely locally; no request is sent while typing.
    auto *meter = new QWidget(page);
    meter->setObjectName(QStringLiteral("strengthMeter"));
    auto *meterLayout = new QVBoxLayout(meter);
    meterLayout->setContentsMargins(0, 2, 0, 2);
    meterLayout->setSpacing(4);

    auto *segmentsRow = new QHBoxLayout();
    segmentsRow->setContentsMargins(0, 0, 0, 0);
    segmentsRow->setSpacing(4);
    for (int i = 0; i < 5; ++i) {
        auto *segment = new QFrame(meter);
        segment->setObjectName(QStringLiteral("strengthSegment"));
        segment->setFixedHeight(4);
        segment->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        segment->setProperty("filled", false);
        segmentsRow->addWidget(segment);
        m_strengthSegments.append(segment);
    }
    meterLayout->addLayout(segmentsRow);

    m_strengthLabel = new QLabel(meter);
    m_strengthLabel->setObjectName(QStringLiteral("strengthLabel"));
    meterLayout->addWidget(m_strengthLabel);

    const QStringList criteria = {
        tr("Legalább 8 karakter"), tr("Tartalmaz számot"), tr("Tartalmaz nagybetűt"),
        tr("Legalább 10 karakter"), tr("Tartalmaz speciális karaktert"),
    };
    for (int i = 0; i < criteria.size(); ++i) {
        auto *criterion = new QLabel(QStringLiteral("✗ ") + criteria.at(i), meter);
        criterion->setObjectName(QStringLiteral("strengthCriterion"));
        criterion->setProperty("met", false);
        m_criteriaLabels[i] = criterion;
        meterLayout->addWidget(criterion);
    }
    layout->addWidget(meter);

    m_registerPasswordAgain = new QLineEdit(page);
    m_registerPasswordAgain->setObjectName(QStringLiteral("registerPasswordAgainEdit"));
    m_registerPasswordAgain->setPlaceholderText(tr("Jelszó újra"));
    m_registerPasswordAgain->setEchoMode(QLineEdit::Password);
    m_registerPasswordAgainError = new QLabel(page);
    m_registerPasswordAgainError->setObjectName(QStringLiteral("authFieldError"));
    m_registerPasswordAgainError->hide();
    addField(tr("Jelszó újra"), m_registerPasswordAgain, m_registerPasswordAgainError);

    m_registerButton = new QPushButton(tr("Fiók létrehozása"), page);
    m_registerButton->setObjectName(QStringLiteral("registerButton"));
    m_registerButton->setProperty("primary", true);
    m_registerButton->setCursor(Qt::PointingHandCursor);

    auto *switchToLogin = new QPushButton(tr("Már van fiókod? Bejelentkezés"), page);
    switchToLogin->setObjectName(QStringLiteral("showLoginButton"));
    switchToLogin->setProperty("link", true);
    switchToLogin->setCursor(Qt::PointingHandCursor);
    switchToLogin->setFlat(true);

    layout->addSpacing(8);
    layout->addWidget(m_registerButton);
    layout->addWidget(switchToLogin, 0, Qt::AlignLeft);
    layout->addStretch(1);

    connect(m_registerButton, &QPushButton::clicked, this, &AuthView::submitRegistration);
    connect(m_registerPassword, &QLineEdit::textChanged, this, &AuthView::updateStrength);
    connect(m_registerPasswordAgain, &QLineEdit::returnPressed, this, &AuthView::submitRegistration);
    connect(switchToLogin, &QPushButton::clicked, this, [this]() {
        clearError();
        setView(View::Login);
    });
    updateStrength();
    return page;
}

AuthView::View AuthView::currentView() const
{
    return m_stack->currentIndex() == 1 ? View::Register : View::Login;
}

void AuthView::setView(View view)
{
    m_stack->setCurrentIndex(view == View::Register ? 1 : 0);
    clearFieldErrors();
    refreshPageGeometry();
    if (view == View::Register)
        m_registerName->setFocus(Qt::OtherFocusReason);
    else
        m_loginIdentifier->setFocus(Qt::OtherFocusReason);
}

void AuthView::setBusy(bool busy)
{
    m_busy = busy;
    const bool enabled = !busy;
    for (QLineEdit *edit : {m_loginIdentifier, m_loginPassword, m_registerName,
                            m_registerUsername, m_registerEmail, m_registerPassword,
                            m_registerPasswordAgain}) {
        edit->setEnabled(enabled);
    }
    m_loginButton->setEnabled(enabled && m_backendAvailable);
    m_registerButton->setEnabled(enabled && m_backendAvailable);
    m_loginButton->setText(busy ? tr("Bejelentkezés…") : tr("Bejelentkezés"));
    m_registerButton->setText(busy ? tr("Fiók létrehozása…") : tr("Fiók létrehozása"));
}

void AuthView::setBackendAvailable(bool available)
{
    m_backendAvailable = available;
    m_backendHint->setVisible(!available);
    m_loginButton->setEnabled(available && !m_busy);
    m_registerButton->setEnabled(available && !m_busy);
    refreshPageGeometry();
}

void AuthView::setSubtitle(const QString &subtitle)
{
    m_subtitle->setText(subtitle);
}

void AuthView::setVersionLabel(const QString &version)
{
    m_versionLabel->setText(version);
}

void AuthView::setRememberedIdentifier(const QString &identifier)
{
    if (m_loginIdentifier->text().isEmpty() && !identifier.isEmpty())
        m_loginIdentifier->setText(identifier);
}

void AuthView::setError(const QString &message)
{
    m_errorBar->setText(message);
    m_errorBar->setVisible(!message.isEmpty());
    refreshPageGeometry();
}

void AuthView::clearError()
{
    m_errorBar->clear();
    m_errorBar->hide();
    refreshPageGeometry();
}

QLabel *AuthView::errorLabelFor(Field field) const
{
    switch (field) {
    case Field::DisplayName:
        return m_registerNameError;
    case Field::Username:
        return m_registerUsernameError;
    case Field::Email:
        return m_registerEmailError;
    case Field::Password:
        return m_registerPasswordError;
    case Field::PasswordAgain:
        return m_registerPasswordAgainError;
    }
    return nullptr;
}

QLineEdit *AuthView::fieldFor(Field field) const
{
    switch (field) {
    case Field::DisplayName:
        return m_registerName;
    case Field::Username:
        return m_registerUsername;
    case Field::Email:
        return m_registerEmail;
    case Field::Password:
        return m_registerPassword;
    case Field::PasswordAgain:
        return m_registerPasswordAgain;
    }
    return nullptr;
}

QString AuthView::fieldErrorText(Field field) const
{
    const QLabel *label = errorLabelFor(field);
    return label != nullptr && label->isVisible() ? label->text() : QString();
}

void AuthView::setFieldError(QLineEdit *edit, QLabel *label, const QString &message)
{
    if (edit == nullptr || label == nullptr)
        return;
    edit->setProperty("invalid", !message.isEmpty());
    edit->style()->unpolish(edit);
    edit->style()->polish(edit);
    label->setText(message);
    label->setVisible(!message.isEmpty());
    refreshPageGeometry();
}

void AuthView::clearFieldErrors()
{
    for (Field field : {Field::DisplayName, Field::Username, Field::Email, Field::Password,
                        Field::PasswordAgain}) {
        setFieldError(fieldFor(field), errorLabelFor(field), QString());
    }
    setFieldError(m_loginIdentifier, m_loginIdentifierError, QString());
    setFieldError(m_loginPassword, m_loginPasswordError, QString());
}

void AuthView::submitLogin()
{
    if (m_busy || !m_backendAvailable)
        return;
    clearError();
    setFieldError(m_loginIdentifier, m_loginIdentifierError, QString());
    setFieldError(m_loginPassword, m_loginPasswordError, QString());

    const QString identifier = m_loginIdentifier->text().trimmed();
    const QString password = m_loginPassword->text();
    if (identifier.isEmpty()) {
        setFieldError(m_loginIdentifier, m_loginIdentifierError,
                      tr("Add meg a felhasználóneved vagy az e-mail címed."));
        m_loginIdentifier->setFocus();
        return;
    }
    if (password.isEmpty()) {
        setFieldError(m_loginPassword, m_loginPasswordError, tr("Add meg a jelszavad."));
        m_loginPassword->setFocus();
        return;
    }
    emit loginRequested(identifier, password);
}

void AuthView::submitRegistration()
{
    if (m_busy || !m_backendAvailable)
        return;
    clearError();
    clearFieldErrors();

    const QString name = m_registerName->text().trimmed();
    const QString username = m_registerUsername->text().trimmed();
    const QString email = m_registerEmail->text().trimmed();
    const QString password = m_registerPassword->text();
    const QString again = m_registerPasswordAgain->text();

    QLineEdit *firstInvalid = nullptr;
    const auto reject = [&](Field field, const QString &message) {
        setFieldError(fieldFor(field), errorLabelFor(field), message);
        if (firstInvalid == nullptr)
            firstInvalid = fieldFor(field);
    };

    if (!isValidDisplayName(name))
        reject(Field::DisplayName, tr("Add meg a neved (2–64 karakter)."));
    if (!isValidUsername(username))
        reject(Field::Username, tr("3–16 karakter, csak betű, szám és aláhúzás."));
    if (!isValidEmail(email))
        reject(Field::Email, tr("Érvényes e-mail címet adj meg."));
    else if (isDisposableEmail(email))
        reject(Field::Email, tr("Használj állandó e-mail címet."));
    if (!isAcceptablePassword(password))
        reject(Field::Password, tr("Legalább 8 karakter, egy nagybetű és egy szám."));
    if (again != password)
        reject(Field::PasswordAgain, tr("A két jelszó nem egyezik."));

    if (firstInvalid != nullptr) {
        firstInvalid->setFocus(Qt::OtherFocusReason);
        return;
    }
    emit registerRequested(name, username, email, password);
}

bool AuthView::isValidDisplayName(const QString &name)
{
    const QString trimmed = name.trimmed();
    return trimmed.size() >= 2 && trimmed.size() <= 64;
}

bool AuthView::isValidUsername(const QString &username)
{
    static const QRegularExpression pattern(QStringLiteral("^[A-Za-z0-9_]{3,16}$"));
    return pattern.match(username).hasMatch();
}

bool AuthView::isValidEmail(const QString &email)
{
    if (email.isEmpty() || email.size() > 254 || email.contains(QLatin1Char(' ')))
        return false;
    static const QRegularExpression pattern(
        QStringLiteral("^[A-Za-z0-9._%+'-]+@[A-Za-z0-9-]+(\\.[A-Za-z0-9-]+)+$"));
    return pattern.match(email).hasMatch();
}

bool AuthView::isDisposableEmail(const QString &email)
{
    const int at = email.lastIndexOf(QLatin1Char('@'));
    if (at < 0 || at == email.size() - 1)
        return false;
    return disposableDomains().contains(email.mid(at + 1).toLower());
}

int AuthView::passwordScore(const QString &password)
{
    static const QRegularExpression upper(QStringLiteral("[A-Z]"));
    static const QRegularExpression digit(QStringLiteral("[0-9]"));
    static const QRegularExpression special(QStringLiteral("[^A-Za-z0-9]"));
    int score = 0;
    if (password.size() >= 8)
        ++score;
    if (password.contains(digit))
        ++score;
    if (password.contains(upper))
        ++score;
    if (password.size() >= 10)
        ++score;
    if (password.contains(special))
        ++score;
    return score;
}

QString AuthView::strengthLabel(int score)
{
    switch (qBound(0, score, 5)) {
    case 0:
        return tr("Túl rövid");
    case 1:
        return tr("Gyenge");
    case 2:
        return tr("Közepes");
    case 3:
        return tr("Jó");
    case 4:
        return tr("Erős");
    default:
        return tr("Kiváló");
    }
}

bool AuthView::isAcceptablePassword(const QString &password)
{
    static const QRegularExpression upper(QStringLiteral("[A-Z]"));
    static const QRegularExpression digit(QStringLiteral("[0-9]"));
    return password.size() >= 8 && password.contains(upper) && password.contains(digit);
}

void AuthView::updateStrength()
{
    if (m_registerPassword == nullptr || m_strengthLabel == nullptr)
        return;
    const QString password = m_registerPassword->text();
    const int score = passwordScore(password);

    for (int i = 0; i < m_strengthSegments.size(); ++i) {
        QFrame *segment = m_strengthSegments.at(i);
        segment->setProperty("filled", i < score);
        segment->style()->unpolish(segment);
        segment->style()->polish(segment);
    }

    const bool empty = password.isEmpty();
    m_strengthLabel->setText(tr("Erősség: %1").arg(empty ? tr("–") : strengthLabel(score)));

    static const QRegularExpression upper(QStringLiteral("[A-Z]"));
    static const QRegularExpression digit(QStringLiteral("[0-9]"));
    static const QRegularExpression special(QStringLiteral("[^A-Za-z0-9]"));
    const bool met[5] = {password.size() >= 8, password.contains(digit), password.contains(upper),
                         password.size() >= 10, password.contains(special)};
    for (int i = 0; i < 5; ++i) {
        QLabel *criterion = m_criteriaLabels[i];
        if (criterion == nullptr)
            continue;
        criterion->setText((met[i] ? QStringLiteral("✓ ") : QStringLiteral("✗ "))
                           + criterion->text().mid(2));
        criterion->setProperty("met", met[i]);
        criterion->style()->unpolish(criterion);
        criterion->style()->polish(criterion);
    }
}

void AuthView::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    // Placeholder backdrop: the servers' blurred image layers arrive with the
    // hub work; until then the window paints its own token background so the
    // card never sits on an unstyled surface.
    QPainter painter(this);
    const Theme::Palette p = Theme::palette(m_mode);
    QLinearGradient gradient(rect().topLeft(), rect().bottomRight());
    gradient.setColorAt(0.0, p.bgBase);
    gradient.setColorAt(1.0, p.surface2);
    painter.fillRect(rect(), gradient);
}

void AuthView::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    updateCardMetrics();
    refreshPageGeometry();
}

bool AuthView::event(QEvent *event)
{
    // setStyleSheet() only schedules the polish. Measuring the card inside the
    // same call would use the old font metrics, leave it a few pixels too
    // short, and make the scroll area show a bar for no reason. Re-fit once the
    // style has actually been applied.
    if (event->type() == QEvent::StyleChange && m_stack != nullptr) {
        QMetaObject::invokeMethod(this, [this]() { refreshPageGeometry(); },
                                  Qt::QueuedConnection);
    }
    return QWidget::event(event);
}

void AuthView::updateCardMetrics()
{
    if (m_card == nullptr)
        return;
    // A damped scale grows the card a little instead of stretching the layout.
    // On a narrow window the card falls back to the available width.
    const int baseWidth = qRound(kCardWidth * m_uiScale);
    const int available = qMax(kCardMinWidth, width() - 2 * kWindowMargin);
    m_card->setFixedWidth(qMin(baseWidth, available));

    if (m_cardLayout != nullptr) {
        const QMargins wanted(qRound(32.0 * m_uiScale), qRound(28.0 * m_uiScale),
                              qRound(32.0 * m_uiScale), qRound(24.0 * m_uiScale));
        if (m_cardLayout->contentsMargins() != wanted)
            m_cardLayout->setContentsMargins(wanted);
    }
}

void AuthView::refreshPageGeometry()
{
    if (m_stack == nullptr || m_scroll == nullptr || m_card == nullptr || m_cardLayout == nullptr)
        return;
    QWidget *page = m_stack->currentWidget();
    if (page == nullptr)
        return;

    // Activate the visible form's layout first so its size hint reflects the
    // current font metrics (a scale or theme change polishes styles lazily).
    if (QLayout *pageLayout = page->layout(); pageLayout != nullptr)
        pageLayout->activate();

    const int pageHint = qMax(120, page->sizeHint().height());
    // Keep the stack as tall as the whole form even when the viewport is
    // shorter, otherwise the scroll area would squeeze the rows together.
    m_stack->setMinimumHeight(pageHint);

    // QScrollArea::sizeHint() caches the widget hint and caps it at 24 font
    // heights, so it cannot be trusted to follow the page. Measure the card
    // without the scroll area, then give the scroll area the remainder.
    m_scroll->setFixedHeight(0);
    const int chrome = m_cardLayout->sizeHint().height();
    const int versionHeight = m_versionLabel != nullptr ? m_versionLabel->sizeHint().height() : 0;
    const int available = height() - 2 * kWindowMargin - versionHeight - kRootSpacing;
    const int scrollHeight = qMin(pageHint, qMax(120, available - chrome));
    m_scroll->setFixedHeight(scrollHeight);
    m_card->updateGeometry();
}

void AuthView::setUiScale(qreal scale)
{
    const qreal bounded = qBound(0.85, scale, 1.5);
    if (qFuzzyCompare(bounded, m_uiScale))
        return;
    m_uiScale = bounded;
    setStyleSheet(Theme::styleSheet(m_mode, m_uiScale));
    updateCardMetrics();
    refreshPageGeometry();
}

void AuthView::setThemeMode(Theme::Mode mode)
{
    m_mode = mode;
    setStyleSheet(Theme::styleSheet(mode, m_uiScale));
    update();
}
