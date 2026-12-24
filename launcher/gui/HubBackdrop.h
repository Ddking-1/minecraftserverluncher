// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QByteArray>
#include <QImage>
#include <QSize>
#include <QString>
#include <QWidget>

#include "Theme.h"

class QMovie;
class QNetworkAccessManager;

// Background layer of the hub (docs/LAUNCHER_GUI_DESIGN.md 7.2.1). Order from
// bottom to top: the server image (cover fill), a cheap downscale/upscale blur,
// the theme scrim (the server may only strengthen it) and an optional vignette.
// The image loads asynchronously; until it is ready, the theme's bg-base fills
// the widget, so there is no empty white flash. It never blocks the GUI and a
// broken download falls back to bg-base instead of failing.
//
// The widget is mouse-transparent: it is decoration, not a control.
class HubBackdrop : public QWidget
{
    Q_OBJECT

public:
    explicit HubBackdrop(QWidget *parent = nullptr);
    ~HubBackdrop() override;

    // Switches the active server. Empty URLs clear the image (bg-base only).
    // A failing download reports through loadFailed and lastError.
    void setBackground(const QString &lightUrl, const QString &darkUrl, Theme::Mode mode);

    void setBlur(int blur);          // 0..24 lp, clamped
    void setScrimPercent(int percent); // 0..100, clamped by the theme floor
    void setMode(Theme::Mode mode);
    void setVignette(bool enabled);

    [[nodiscard]] bool hasImage() const;
    [[nodiscard]] QString lastError() const;
    [[nodiscard]] Theme::Mode mode() const;
    [[nodiscard]] int blur() const;
    [[nodiscard]] int scrimPercent() const;

    // Testable painting helper: cover-crop to target, then blur by scaling down
    // and smoothly back up. blur 0 returns the sharp cover crop.
    [[nodiscard]] static QImage blurredCover(const QImage &source, QSize target, int blur);

    // The built-in fallback screen, painted from the theme palette: a blocky
    // sunset landscape. It is blurred/scrimmed like a server image, so the hub
    // always has a real backdrop, offline or without a configured background.
    [[nodiscard]] static QImage fallbackImage(QSize target, Theme::Mode mode);

signals:
    void imageReady();
    void loadFailed(const QString &reason);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void requestImage(Theme::Mode mode);
    void startMovie(Theme::Mode mode);
    void stopMovie();
    void ensureCache();
    [[nodiscard]] const QImage &currentImage() const;
    [[nodiscard]] QColor paletteScrim() const;

    QNetworkAccessManager *m_network = nullptr;
    QString m_lightUrl;
    QString m_darkUrl;
    QImage m_lightImage;
    QImage m_darkImage;
    // Animated GIF backgrounds are decoded through QMovie; the raw bytes of
    // each animated mode are kept here so a theme switch can restart playback.
    QByteArray m_lightGif;
    QByteArray m_darkGif;
    QMovie *m_movie = nullptr;
    QString m_error;
    Theme::Mode m_mode = Theme::Mode::Dark;
    int m_blur = 16;
    int m_scrimPercent = 72;
    bool m_vignette = false;

    // The blurred image only changes when the image, size, blur or mode does;
    // repainting (hover, resize of siblings) must not redo the scaling.
    QImage m_cache;
    QSize m_cacheSize;
    int m_cacheBlur = -1;
    bool m_cacheFallback = false;
    Theme::Mode m_cacheMode = Theme::Mode::Dark;
    quint64 m_generation = 0;
    bool m_loadingLight = false;
    bool m_loadingDark = false;
};
