// SPDX-License-Identifier: GPL-3.0-only
#include "SkinEditOverlay.h"

#include "SkinView.h"
#include "core/FriendlyError.h"
#include "core/SkinClient.h"
#include "core/SkinSlotStore.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QImage>
#include <QKeyEvent>
#include <QLabel>
#include <QMimeData>
#include <QMouseEvent>
#include <QPixmap>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QShowEvent>
#include <QStyle>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

namespace {

constexpr int kCardMaxWidth = 760;
constexpr int kSlotThumb = 64;
constexpr int kHeadFaceSize = 8;
constexpr int kHeadFaceX = 8;
constexpr int kHeadFaceY = 8;

// A skin drop is one local .png file, never a folder, a download or a
// multi-selection, and never an automatic upload.
bool dropSkinPath(const QMimeData *mime, QString *path)
{
    if (mime == nullptr || !mime->hasUrls())
        return false;
    const QList<QUrl> urls = mime->urls();
    if (urls.size() != 1 || !urls.first().isLocalFile())
        return false;
    const QString local = urls.first().toLocalFile();
    if (!local.endsWith(QLatin1String(".png"), Qt::CaseInsensitive))
        return false;
    if (!QFileInfo(local).isFile())
        return false;
    if (path != nullptr)
        *path = local;
    return true;
}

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
    setAcceptDrops(true);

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
    // Horizontal never appears: the card content wraps to the width. Vertical is
    // only needed when the window is shorter than the content.
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    auto *content = new QWidget(m_scroll);
    auto *contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(0, 0, 8, 0);
    contentLayout->setSpacing(12);

    m_preview = new SkinView(content);
    m_preview->setObjectName(QStringLiteral("skinEditPreview"));
    // ~3x the old 140x200 preview; updatePreviewSize() clamps it to the window
    // and scales it with the damped window factor.
    m_preview->setFixedSize(420, 600);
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
    updatePreviewSize();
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
        updatePreviewSize();
        return;
    }
    m_statusLabel->setText(text);
    m_errorLabel->clear();
    m_errorLabel->hide();
    updatePreviewSize();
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
    updatePreviewSize();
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

void SkinEditOverlay::openWithSkin(const QString &filePath)
{
    if (!isVisible())
        open();
    // A failed load still opens the editor, so the user sees the reason instead
    // of a drop that silently did nothing.
    (void)loadSkinFile(filePath);
}

bool SkinEditOverlay::loadSkinFile(const QString &filePath)
{
    if (m_busy) {
        setStatus(tr("Feltöltés folyamatban, várij egy kicsit."), true);
        return false;
    }
    const QFileInfo info(filePath);
    if (!info.isFile() || !info.fileName().endsWith(QLatin1String(".png"), Qt::CaseInsensitive)) {
        setStatus(tr("Csak .png skin fájlt lehet behúzni."), true);
        return false;
    }

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        setStatus(tr("A fájl nem nyitható meg."), true);
        return false;
    }
    const QByteArray data = file.read(SkinSlotStore::kMaxBytes + 1);
    file.close();

    // The same local gate as the file picker: size, PNG magic and 64x64/64x32
    // before anything reaches the backend.
    const QString problem = validateLocalPng(data);
    if (!problem.isEmpty()) {
        setStatus(problem, true);
        return false;
    }
    QImage image;
    if (!image.loadFromData(data, "PNG") || image.isNull()) {
        setStatus(tr("A fájl nem olvasható képként."), true);
        return false;
    }

    m_selectedFile = filePath;
    m_selectedSlotPath.clear();
    setCurrentSkin(image);
    updateSlotSelection();
    setStatus(tr("Előnézet betöltve: %1. A Feltöltés gombbal lehet aktívvá tenni.")
                  .arg(info.fileName()),
              false);
    refreshButtons();
    return true;
}

void SkinEditOverlay::setUiScale(qreal scale)
{
    const qreal bounded = qBound(0.75, scale, 1.6);
    if (qFuzzyCompare(bounded, m_uiScale))
        return;
    m_uiScale = bounded;
    updatePreviewSize();
}

qreal SkinEditOverlay::uiScale() const
{
    return m_uiScale;
}

void SkinEditOverlay::setReducedMotion(bool reduced)
{
    if (m_preview != nullptr)
        m_preview->setReducedMotion(reduced);
}

bool SkinEditOverlay::reducedMotion() const
{
    return m_preview != nullptr && m_preview->reducedMotion();
}

void SkinEditOverlay::updatePreviewSize()
{
    if (m_preview == nullptr || m_card == nullptr)
        return;

    constexpr int kOuterMargin = 24;   // this overlay's own layout margins
    constexpr int kCardPaddingH = 24;  // card layout left/right
    constexpr int kCardPaddingV = 20;  // card layout top/bottom
    constexpr int kCardSpacing = 12;

    // The card is centred, so without an explicit size it collapses to
    // QScrollArea::sizeHint() (a small cached value) and the 3x preview is
    // clipped by a scrollbar. Both dimensions follow the design rule directly.
    const int cardWidth = qMax(360, qMin(qRound(kCardMaxWidth * m_uiScale),
                                         width() - 2 * kOuterMargin));
    m_card->setFixedWidth(cardWidth);

    QLayout *cardLayout = m_card->layout();
    int headerHeight = 54;
    if (cardLayout != nullptr) {
        cardLayout->activate();
        if (cardLayout->count() > 0)
            headerHeight = cardLayout->itemAt(0)->sizeHint().height();
    }

    const int maxCardHeight = qMax(280, height() - 2 * kOuterMargin);
    const int viewportWidth = qMax(200, cardWidth - 2 * kCardPaddingH - 8);
    const int chrome = 2 * kCardPaddingV + headerHeight + kCardSpacing;
    const int belowHeight = contentBelowPreviewHeight(viewportWidth);
    // A few pixels of slack: label metrics and layout rounding differ from the
    // measured hint, and without it a 3 px overflow still paints a scrollbar.
    constexpr int kSlack = 8;
    const int previewBudget = qMax(200, maxCardHeight - chrome - belowHeight - kSlack);

    int previewHeight = qMin(qRound(600.0 * m_uiScale), previewBudget);
    int previewWidth = qRound(previewHeight * 0.7);
    if (previewWidth > viewportWidth) {
        previewWidth = viewportWidth;
        previewHeight = qRound(previewWidth / 0.7);
    }
    m_preview->setFixedSize(qMax(160, previewWidth), qMax(200, previewHeight));
    m_preview->setUiScale(m_uiScale);

    // The card ends where the content ends. The scroll area is only there for
    // windows shorter than the controls need, not for the default size.
    m_card->setFixedHeight(qMin(maxCardHeight, chrome + previewHeight + belowHeight + kSlack));
}

int SkinEditOverlay::contentBelowPreviewHeight(int viewportWidth) const
{
    const QWidget *content = m_preview != nullptr ? m_preview->parentWidget() : nullptr;
    if (content == nullptr)
        return 0;
    QLayout *layout = content->layout();
    if (layout == nullptr)
        return 0;

    // Walk the content layout instead of a hard-coded list: an empty but
    // visible row (the slot shelf before any skin is cached) still takes its
    // spacing in QBoxLayout, and missing that 12 px is enough to force a
    // needless scrollbar.
    const int spacing = layout->spacing() >= 0 ? layout->spacing() : 12;
    int height = 0;
    int visible = 0;
    bool previewSeen = false;

    for (int i = 0; i < layout->count(); ++i) {
        QLayoutItem *item = layout->itemAt(i);
        if (item == nullptr)
            continue;
        if (item->widget() == m_preview) {
            previewSeen = true;
            continue;
        }
        if (!previewSeen)
            continue;
        // Hidden widgets are skipped by the layout, including their spacing.
        if (item->widget() != nullptr && item->widget()->isHidden())
            continue;

        int itemHeight = 0;
        if (item->widget() != nullptr && item->widget()->hasHeightForWidth())
            itemHeight = item->widget()->heightForWidth(viewportWidth);
        if (itemHeight <= 0)
            itemHeight = item->sizeHint().height();
        // The trailing stretch only distributes free space, it needs none.
        if (itemHeight <= 0 && item->spacerItem() != nullptr)
            continue;

        height += itemHeight;
        ++visible;
    }

    if (visible > 0)
        height += visible * spacing; // one gap before each row
    return height;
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
    updatePreviewSize();
}

void SkinEditOverlay::dragEnterEvent(QDragEnterEvent *event)
{
    QString path;
    if (dropSkinPath(event->mimeData(), &path)) {
        event->acceptProposedAction();
        return;
    }
    event->ignore();
}

void SkinEditOverlay::dragMoveEvent(QDragMoveEvent *event)
{
    QString path;
    if (dropSkinPath(event->mimeData(), &path))
        event->acceptProposedAction();
    else
        event->ignore();
}

void SkinEditOverlay::dropEvent(QDropEvent *event)
{
    QString path;
    if (!dropSkinPath(event->mimeData(), &path)) {
        event->ignore();
        return;
    }
    event->acceptProposedAction();
    // Already open: load the preview immediately and wait for Feltöltés.
    (void)loadSkinFile(path);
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
