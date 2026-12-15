// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QImage>
#include <QString>
#include <QWidget>

class QFrame;
class QLabel;
class QPushButton;
class QScrollArea;
class SkinClient;
class SkinView;

// The account/skin card above the hub (design 7.2.5 with the 7.3 overlay
// pattern): scrim, one card, X button, Esc, focus into the card. It shows the
// player name and a 3D preview, validates a local PNG, uploads it through
// SkinClient and then asks the backend to make it active. The five cached
// slots are a local shelf: clicking one loads it into the preview, and
// uploading it again is how the player returns to an earlier skin, because the
// backend owns the active skin and the approval workflow.
class SkinEditOverlay : public QWidget
{
    Q_OBJECT

public:
    explicit SkinEditOverlay(QWidget *parent = nullptr);

    void setPlayerName(const QString &name);
    void setSlotDirectory(const QString &dir);
    void setSkinClient(SkinClient *client);
    void setCurrentSkin(const QImage &image);

    // Offline mode or a signed-out account: the upload path is refused locally
    // instead of failing at the backend.
    void setUploadEnabled(bool enabled);
    [[nodiscard]] bool isUploadEnabled() const;

    void reloadSlots();
    [[nodiscard]] int slotCount() const;
    [[nodiscard]] bool isBusy() const;

    // Drop path from the hub: show the overlay with the file already in the
    // preview. The upload still needs the Feltöltés button.
    void openWithSkin(const QString &filePath);
    // Loads and validates a local PNG into the preview without uploading.
    // Returns false and shows the reason in the status area on failure.
    bool loadSkinFile(const QString &filePath);

    // Damped responsive scale shared with LauncherWindow: the 3x preview and the
    // card width follow it, clamped so the dialog still fits a small window.
    void setUiScale(qreal scale);
    [[nodiscard]] qreal uiScale() const;

    // Design 6.7: the editor preview obeys the same reduced-motion setting as
    // the hub, so a player who parked the character does not get a walking
    // preview behind the modal.
    void setReducedMotion(bool reduced);
    [[nodiscard]] bool reducedMotion() const;

    void open();
    void close();

signals:
    // The new skin is active on the backend (or at least the call succeeded)
    // and decoded locally, so the hub can paint it.
    void skinChanged(const QImage &image);
    void closed();

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    void chooseFile();
    void uploadSelected();
    void finishUpload(bool success, const QString &error);
    void loadSlot(const QString &path);
    void updateSlotSelection();
    void updatePreviewSize();
    // Height of everything under the 3D preview (buttons, status, slots, hint)
    // at the current card width, including the gaps. The preview only gets what
    // is left, so the card never has to scroll just because of the model.
    [[nodiscard]] int contentBelowPreviewHeight(int viewportWidth) const;
    void setStatus(const QString &text, bool error);
    void setBusy(bool busy);
    void refreshButtons();
    [[nodiscard]] static QImage headCrop(const QImage &skin);

    QString m_slotDirectory;
    QString m_selectedFile;
    QString m_selectedSlotPath;
    QImage m_currentSkin;
    SkinClient *m_client = nullptr;
    bool m_uploadEnabled = false;
    bool m_busy = false;
    qreal m_uiScale = 1.0;

    QFrame *m_card = nullptr;
    QPushButton *m_closeButton = nullptr;
    QLabel *m_nameLabel = nullptr;
    SkinView *m_preview = nullptr;
    QScrollArea *m_scroll = nullptr;
    QPushButton *m_pickButton = nullptr;
    QPushButton *m_uploadButton = nullptr;
    QLabel *m_errorLabel = nullptr;
    QLabel *m_statusLabel = nullptr;
    QLabel *m_hintLabel = nullptr;
    QWidget *m_slotsRow = nullptr;
};
