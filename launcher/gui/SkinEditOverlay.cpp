// SPDX-License-Identifier: GPL-3.0-only
#include "SkinEditOverlay.h"

#include "SkinView.h"
#include "core/FriendlyError.h"
#include "core/SkinClient.h"
#include "core/SkinSlotStore.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QImage>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPixmap>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QShowEvent>
#include <QStyle>
#include <QVBoxLayout>

#include <algorithm>

namespace {

constexpr int kCardMaxWidth = 520;
constexpr int kSlotThumb = 64;
constexpr int kHeadFaceSize = 8;
constexpr int kHeadFaceX = 8;
constexpr int kHeadFaceY = 8;

// The local gate mirrors SkinSlotStore::validate: reject before any network
// call, and explain why in Hungarian instead of showing a raw error.
QString validateLocalPng(const QByteArray &png)
{
    if (png.isEmpty())
        return QStringLiteral("A fájl üres.");
    if (png.size() > SkinSlotStore::kMaxBytes)
        return QObject::tr("A skin legfeljebb 100 KB lehet.");
    QString reason;
    if (!SkinSlotStore::validate(png, &reason))
        return QObject::tr("Érvénytelen skin: 64x64 vagy 64x32 PNG kell.");
    return QString();
}

} // namespace

SkinEditOverlay::SkinEditOverlay(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("skinEditOverlay"));
    setAttribute(Qt::WA_StyledBackground, true);
    setFocusPolicy(Qt::StrongFocus);

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(24, 24, 24, 24);
    outer->setAlignment(Qt::AlignCenter);

    m_card = new QFrame(this);
    m_card->setObjectName(QStringLiteral("skinEditCard"));
    m_card->setMaximumWidth(kCardMaxWidth);
    auto *cardLayout = new QVBoxLayout(m_card);
    cardLayout->setContentsMargins(24, 20, 24, 20);
    cardLayout->setSpacing(12);

    auto *header = new QHBoxLayout();
    auto *titleBox = new QVBoxLayout();
    titleBox->setSpacing(2);
    auto *title = new QLabel(tr("Skin"), m_card);
    title->setObjectName(QStringLiteral("skinEditTitle"));
    m_nameLabel = new QLabel(tr("Játékos"), m_card);
    m_nameLabel->setObjectName(QStringLiteral("skinEditName"));
    titleBox->addWidget(title);
    titleBox->addWidget(m_nameLabel);
    m_closeButton = new QPushButton(QStringLiteral("✕"), m_card);
    m_closeButton->setObjectName(QStringLiteral("skinEditCloseButton"));
    m_closeButton->setFixedSize(28, 28);
    m_closeButton->setFlat(true);
    m_closeButton->setCursor(Qt::PointingHandCursor);
    m_closeButton->setToolTip(tr("Bezárás"));
    m_closeButton->setAccessibleName(tr("Bezárás"));
    header->addLayout(titleBox);
    header->addStretch(1);
    header->addWidget(m_closeButton);
    cardLayout->addLayout(header);

    m_scroll = new QScrollArea(m_card);
    m_scroll->setObjectName(QStringLiteral("skinEditScroll"));
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *content = new QWidget(m_scroll);
    auto *contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(0, 0, 8, 0);
    contentLayout->setSpacing(12);

    m_preview = new SkinView(content);
    m_preview->setObjectName(QStringLiteral("skinEditPreview"));
    m_preview->setFixedSize(140, 200);
    m_preview->setWalking(true);
    contentLayout->addWidget(m_preview, 0, Qt::AlignHCenter);

    auto *buttonRow = new QHBoxLayout();
    m_pickButton = new QPushButton(tr("Fájl kiválasztása"), content);
    m_pickButton->setObjectName(QStringLiteral("skinPickButton"));
    m_pickButton->setProperty("secondary", true);
    m_pickButton->setCursor(Qt::PointingHandCursor);
    m_uploadButton = new QPushButton(tr("Feltöltés"), content);
    m_uploadButton->setObjectName(QStringLiteral("skinUploadButton"));
    m_uploadButton->setProperty("primary", true);
    m_uploadButton->setCursor(Qt::PointingHandCursor);
    buttonRow->addWidget(m_pickButton);
    buttonRow->addWidget(m_uploadButton);
    buttonRow->addStretch(1);
    contentLayout->addLayout(buttonRow);

    m_errorLabel = new QLabel(content);
    m_errorLabel->setObjectName(QStringLiteral("skinEditError"));
    m_errorLabel->setWordWrap(true);
    m_errorLabel->hide();
    contentLayout->addWidget(m_errorLabel);

    m_statusLabel = new QLabel(content);
    m_statusLabel->setObjectName(QStringLiteral("skinEditStatus"));
    m_statusLabel->setWordWrap(true);
    contentLayout->addWidget(m_statusLabel);

    m_slotsRow = new QWidget(content);
    m_slotsRow->setObjectName(QStringLiteral("skinSlotsRow"));
    auto *slotsLayout = new QHBoxLayout(m_slotsRow);
    slotsLayout->setContentsMargins(0, 0, 0, 0);
    slotsLayout->setSpacing(8);
    slotsLayout->addStretch(1);
    slotsLayout->setAlignment(Qt::AlignLeft);
    contentLayout->addWidget(m_slotsRow);

    m_hintLabel = new QLabel(
        tr("A feltöltött skin csak a szerver jóváhagyása után jelenik meg a játékban."),
        content);
    m_hintLabel->setObjectName(QStringLiteral("skinEditHint"));
    m_hintLabel->setWordWrap(true);
    contentLayout->addWidget(m_hintLabel);
    contentLayout->addStretch(1);

    m_scroll->setWidget(content);
    cardLayout->addWidget(m_scroll, 1);
    outer->addWidget(m_card, 1, Qt::AlignCenter);

    connect(m_closeButton, &QPushButton::clicked, this, &SkinEditOverlay::close);
    connect(m_pickButton, &QPushButton::clicked, this, &SkinEditOverlay::chooseFile);
    connect(m_uploadButton, &QPushButton::clicked, this, &SkinEditOverlay::uploadSelected);

    refreshButtons();
    hide();
}

void SkinEditOverlay::setPlayerName(const QString &name)
{
    m_nameLabel->setText(name.isEmpty() ? tr("Játékos") : name);
}

void SkinEditOverlay::setSlotDirectory(const QString &dir)
{
    m_slotDirectory = dir;
    reloadSlots();
}

void SkinEditOverlay::setSkinClient(SkinClient *client)
{
    m_client = client;
    refreshButtons();
}

void SkinEditOverlay::setCurrentSkin(const QImage &image)
{
    if (image.isNull())
        return;
    m_currentSkin = image;
    m_preview->setSkinImage(image);
}

void SkinEditOverlay::setUploadEnabled(bool enabled)
{
    m_uploadEnabled = enabled;
    refreshButtons();
    if (!enabled && !m_hintLabel->text().contains(tr("Offline"))) {
        // The approval line stays: it is the backend's rule, not a local one.
        m_hintLabel->setText(
            tr("Offline módban a skin feltöltése nem érhető el. A feltöltött skin "
               "csak a szerver jóváhagyása után jelenik meg a játékban."));
    } else if (enabled) {
        m_hintLabel->setText(
            tr("A feltöltött skin csak a szerver jóváhagyása után jelenik meg a játékban."));
    }
}

bool SkinEditOverlay::isUploadEnabled() const
{
    return m_uploadEnabled;
}

int SkinEditOverlay::slotCount() const
{
    return m_slotsRow->findChildren<QPushButton *>(QStringLiteral("skinSlotButton"),
                                                    Qt::FindDirectChildrenOnly)
        .size();
}

bool SkinEditOverlay::isBusy() const
{
    return m_busy;
}

void SkinEditOverlay::reloadSlots()
{
    if (m_slotsRow == nullptr)
        return;
    auto *layout = qobject_cast<QHBoxLayout *>(m_slotsRow->layout());
    if (layout == nullptr)
        return;
    while (QLayoutItem *item = layout->takeAt(0)) {
        if (QWidget *widget = item->widget())
            widget->deleteLater();
        delete item;
    }

    const QList<SkinSlotStore::Slot> cached = SkinSlotStore::list(m_slotDirectory);
    for (const SkinSlotStore::Slot &slot : cached) {
        QImage skin(slot.path);
        if (skin.isNull())
            continue;
        auto *button = new QPushButton(m_slotsRow);
        button->setObjectName(QStringLiteral("skinSlotButton"));
        button->setProperty("slotPath", slot.path);
        button->setProperty("slotHash", slot.sha256);
        button->setProperty("selected", slot.path == m_selectedSlotPath);
        button->setFixedSize(kSlotThumb, kSlotThumb);
        button->setCursor(Qt::PointingHandCursor);
        button->setToolTip(tr("Mentett skin betöltése"));
        button->setIcon(QIcon(QPixmap::fromImage(headCrop(skin))));
        button->setIconSize(QSize(kSlotThumb - 8, kSlotThumb - 8));
        button->setFlat(false);
        const QString path = slot.path;
        connect(button, &QPushButton::clicked, this, [this, path]() { loadSlot(path); });
        layout->addWidget(button);
    }
    layout->addStretch(1);
    updateSlotSelection();
}

QImage SkinEditOverlay::headCrop(const QImage &skin)
{
    // The head's front face is the recognisable part of a skin and it fits a
    // square thumbnail; nearest-neighbour keeps the pixels crisp.
    const int size = qMin(kHeadFaceSize, qMin(skin.width(), skin.height()));
    QImage crop = skin.copy(kHeadFaceX, kHeadFaceY, size, size);
    if (crop.isNull())
        return crop;
    return crop.scaled(kSlotThumb - 8, kSlotThumb - 8, Qt::KeepAspectRatio,
                       Qt::FastTransformation);
}

void SkinEditOverlay::chooseFile()
{
    if (m_busy)
        return;
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Skin kiválasztása"), QString(),
        tr("PNG kép (*.png)"));
    if (path.isEmpty())
        return;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        setStatus(tr("A fájl nem nyitható meg."), true);
        return;
    }
    const QByteArray data = file.read(SkinSlotStore::kMaxBytes + 1);
    file.close();
    const QString problem = validateLocalPng(data);
    if (!problem.isEmpty()) {
        setStatus(problem, true);
        return;
    }
    QImage image;
    if (!image.loadFromData(data, "PNG")) {
        setStatus(tr("A kiválasztott fájl nem olvasható képként."), true);
        return;
    }

    m_selectedFile = path;
    m_selectedSlotPath.clear();
    setCurrentSkin(image);
    updateSlotSelection();
    setStatus(tr("Előnézet: %1").arg(QFileInfo(path).fileName()), false);
    refreshButtons();
}

void SkinEditOverlay::loadSlot(const QString &path)
{
    if (m_busy)
        return;
    const QImage image(path);
    if (image.isNull()) {
        setStatus(tr("A mentett skin nem olvasható."), true);
        return;
    }
    m_selectedFile = path;
    m_selectedSlotPath = path;
    setCurrentSkin(image);
    updateSlotSelection();
    setStatus(tr("Mentett skin betöltve. A Feltöltés gombbal lehet újra aktívvá tenni."),
              false);
    refreshButtons();
}

void SkinEditOverlay::updateSlotSelection()
{
    const QList<QPushButton *> buttons =
        m_slotsRow->findChildren<QPushButton *>(QStringLiteral("skinSlotButton"),
                                                Qt::FindDirectChildrenOnly);
    for (QPushButton *button : buttons) {
        const bool selected = !m_selectedSlotPath.isEmpty()
                              && button->property("slotPath").toString() == m_selectedSlotPath;
        if (button->property("selected").toBool() == selected)
            continue;
        button->setProperty("selected", selected);
        button->style()->unpolish(button);
        button->style()->polish(button);
    }
}

void SkinEditOverlay::setStatus(const QString &text, bool error)
{
    if (error) {
        m_errorLabel->setText(text);
        m_errorLabel->setVisible(!text.isEmpty());
        m_statusLabel->clear();
        return;
    }
    m_statusLabel->setText(text);
    m_errorLabel->clear();
    m_errorLabel->hide();
}

void SkinEditOverlay::setBusy(bool busy)
{
    if (m_busy == busy)
        return;
    m_busy = busy;
    refreshButtons();
    if (busy) {
        QApplication::setOverrideCursor(Qt::WaitCursor);
    } else {
        QApplication::restoreOverrideCursor();
    }
}

void SkinEditOverlay::refreshButtons()
{
    if (m_pickButton == nullptr)
        return;
    m_pickButton->setEnabled(!m_busy && m_uploadEnabled);
    const bool hasFile = !m_selectedFile.isEmpty() && QFileInfo::exists(m_selectedFile);
    m_uploadButton->setEnabled(!m_busy && m_uploadEnabled && hasFile);
    m_closeButton->setEnabled(!m_busy);
}

void SkinEditOverlay::uploadSelected()
{
    if (m_busy)
        return;
    if (!m_uploadEnabled) {
        setStatus(tr("Offline módban a skin feltöltése nem érhető el."), true);
        return;
    }
    if (m_selectedFile.isEmpty() || !QFileInfo::exists(m_selectedFile)) {
        setStatus(tr("Előbb válassz egy skin fájlt."), true);
        return;
    }
    if (m_client == nullptr) {
        setStatus(tr("Bejelentkezés szükséges a feltöltéshez."), true);
        return;
    }

    QFile file(m_selectedFile);
    if (!file.open(QIODevice::ReadOnly)) {
        setStatus(tr("A fájl nem nyitható meg."), true);
        return;
    }
    const QByteArray data = file.read(SkinSlotStore::kMaxBytes + 1);
    file.close();
    const QString problem = validateLocalPng(data);
    if (!problem.isEmpty()) {
        setStatus(problem, true);
        return;
    }

    const QString path = m_selectedFile;
    setBusy(true);
    m_errorLabel->hide();
    m_statusLabel->setText(tr("Feltöltés…"));

    m_client->uploadSkin(path, [this, path](bool ok, QString skinId, QString error) {
        if (!ok) {
            finishUpload(false, tr("A feltöltés nem sikerült: %1")
                                    .arg(FriendlyError::explain(
                                        error.isEmpty()
                                            ? QStringLiteral("skin upload failed")
                                            : error)));
            return;
        }
        if (m_client == nullptr) {
            finishUpload(false, tr("A feltöltés nem sikerült."));
            return;
        }
        m_client->setActiveSkin(skinId, [this, path](bool active, QString activeError) {
            if (!active) {
                finishUpload(false, tr("A skin feltöltődött, de nem sikerült aktívvá tenni: %1")
                                        .arg(FriendlyError::explain(activeError)));
                return;
            }

            QFile file(path);
            if (!file.open(QIODevice::ReadOnly)) {
                finishUpload(false, tr("A feltöltött skin helyi mentése nem sikerült."));
                return;
            }
            const QByteArray bytes = file.read(SkinSlotStore::kMaxBytes + 1);
            file.close();

            QString storeError;
            if (!m_slotDirectory.isEmpty()) {
                SkinSlotStore::Slot stored;
                (void)SkinSlotStore::add(m_slotDirectory, bytes, &stored, &storeError);
            }

            QImage image;
            if (!image.loadFromData(bytes, "PNG") || image.isNull()) {
                finishUpload(false, tr("A skin aktív, de a helyi előnézet nem olvasható."));
                return;
            }

            m_currentSkin = image;
            m_preview->setSkinImage(image);
            m_selectedSlotPath = m_slotDirectory + QLatin1Char('/')
                                 + QString::fromLatin1(
                                       QCryptographicHash::hash(bytes, QCryptographicHash::Sha256)
                                           .toHex())
                                 + QStringLiteral(".png");
            reloadSlots();
            finishUpload(true, QString());
            emit skinChanged(image);
        });
    });
}

void SkinEditOverlay::finishUpload(bool success, const QString &error)
{
    setBusy(false);
    if (success) {
        setStatus(tr("Kész. A skin a szervernél jóváhagyásra vár, ha a szerver előírja."),
                  false);
        return;
    }
    setStatus(error.isEmpty() ? tr("A feltöltés nem sikerült.") : error, true);
}

void SkinEditOverlay::open()
{
    setGeometry(parentWidget() != nullptr ? parentWidget()->rect() : geometry());
    updateSlotSelection();
    setBusy(false);
    refreshButtons();
    show();
    raise();
    setFocus(Qt::OtherFocusReason);
    if (m_uploadEnabled)
        m_pickButton->setFocus(Qt::OtherFocusReason);
    else
        m_closeButton->setFocus(Qt::OtherFocusReason);
}

void SkinEditOverlay::close()
{
    hide();
    emit closed();
}

void SkinEditOverlay::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (parentWidget() != nullptr)
        setGeometry(parentWidget()->rect());
}

void SkinEditOverlay::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    // Max height is the hub minus the 24 lp margins on both sides.
    m_card->setMaximumHeight(qMax(220, height() - 48));
}

void SkinEditOverlay::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        close();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void SkinEditOverlay::mousePressEvent(QMouseEvent *event)
{
    // Only the scrim around the card reacts; the card itself keeps its clicks.
    if (!m_card->geometry().contains(event->pos())) {
        close();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}
