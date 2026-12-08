// SPDX-License-Identifier: GPL-3.0-only
#include "HubBackdrop.h"

#include "ServerConfig.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QRadialGradient>
#include <QUrl>
#include <QtGlobal>

namespace {

constexpr int kMaxImageBytes = 8 * 1024 * 1024;
constexpr int kBlurSteps = 8; // blur 24 lp -> /9 ; blur 0 -> /1

QImage coverCrop(const QImage &source, QSize target)
{
    if (source.isNull() || target.width() <= 0 || target.height() <= 0)
        return QImage();

    const QImage image = source.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const qreal scale = qMax(qreal(target.width()) / image.width(),
                             qreal(target.height()) / image.height());
    const QSize scaledSize(qMax(1, qRound(image.width() * scale)),
                           qMax(1, qRound(image.height() * scale)));
    const QImage scaled = image.scaled(scaledSize, Qt::IgnoreAspectRatio,
                                       Qt::SmoothTransformation);
    const QRect crop((scaled.width() - target.width()) / 2,
                     (scaled.height() - target.height()) / 2, target.width(),
                     target.height());
    return scaled.copy(crop);
}

} // namespace

HubBackdrop::HubBackdrop(QWidget *parent)
    : QWidget(parent)
    , m_network(new QNetworkAccessManager(this))
{
    // Decoration only: clicks must reach the hub behind it.
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    setFocusPolicy(Qt::NoFocus);
    setObjectName(QStringLiteral("hubBackdrop"));
}

HubBackdrop::~HubBackdrop() = default;

QImage HubBackdrop::blurredCover(const QImage &source, QSize target, int blur)
{
    const QImage cover = coverCrop(source, target);
    if (cover.isNull())
        return QImage();

    const int bounded = qBound(0, blur, 24);
    if (bounded == 0)
        return cover;

    const int divisor = 1 + (bounded * kBlurSteps + 12) / 24;
    const QSize small(qMax(1, target.width() / divisor), qMax(1, target.height() / divisor));
    return cover.scaled(small, Qt::IgnoreAspectRatio, Qt::FastTransformation)
        .scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

void HubBackdrop::setBackground(const QString &lightUrl, const QString &darkUrl,
                                Theme::Mode mode)
{
    const bool changed = lightUrl != m_lightUrl || darkUrl != m_darkUrl;
    m_lightUrl = lightUrl;
    m_darkUrl = darkUrl;
    if (changed) {
        ++m_generation;
        m_lightImage = QImage();
        m_darkImage = QImage();
        m_error.clear();
        m_cache = QImage();
    }
    setMode(mode);
    update();
}

void HubBackdrop::setMode(Theme::Mode mode)
{
    if (mode != m_mode) {
        m_mode = mode;
        m_cache = QImage();
        update();
    }
    // Fetch the image for the new mode even if the other mode is still loading;
    // otherwise a quick theme switch would leave this mode on bg-base forever.
    const bool loading = mode == Theme::Mode::Light ? m_loadingLight : m_loadingDark;
    const QImage &image = mode == Theme::Mode::Light ? m_lightImage : m_darkImage;
    if (!loading && image.isNull())
        requestImage(mode);
}

void HubBackdrop::setBlur(int blur)
{
    const int bounded = qBound(0, blur, 24);
    if (bounded == m_blur)
        return;
    m_blur = bounded;
    m_cache = QImage();
    update();
}

void HubBackdrop::setScrimPercent(int percent)
{
    const int bounded = qBound(0, percent, 100);
    if (bounded == m_scrimPercent)
        return;
    m_scrimPercent = bounded;
    update();
}

void HubBackdrop::setVignette(bool enabled)
{
    if (enabled == m_vignette)
        return;
    m_vignette = enabled;
    update();
}

bool HubBackdrop::hasImage() const
{
    return !currentImage().isNull();
}

QString HubBackdrop::lastError() const
{
    return m_error;
}

Theme::Mode HubBackdrop::mode() const
{
    return m_mode;
}

int HubBackdrop::blur() const
{
    return m_blur;
}

int HubBackdrop::scrimPercent() const
{
    return m_scrimPercent;
}

void HubBackdrop::requestImage(Theme::Mode mode)
{
    const QString url = mode == Theme::Mode::Light ? m_lightUrl : m_darkUrl;
    if (url.isEmpty())
        return;

    bool &loading = mode == Theme::Mode::Light ? m_loadingLight : m_loadingDark;
    if (loading)
        return;
    const QImage &existing = mode == Theme::Mode::Light ? m_lightImage : m_darkImage;
    if (!existing.isNull())
        return;

    loading = true;
    QNetworkRequest request{QUrl(url)};
    request.setTransferTimeout(10000);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                         QNetworkRequest::PreferCache);
    QNetworkReply *reply = m_network->get(request);
    const quint64 generation = m_generation;
    const Theme::Mode requestedMode = mode;
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation, requestedMode]() {
        reply->deleteLater();
        bool &loading = requestedMode == Theme::Mode::Light ? m_loadingLight : m_loadingDark;
        loading = false;
        if (generation != m_generation) {
            // The server (and its URLs) changed while this reply was in flight;
            // fetch the current mode's image instead.
            requestImage(m_mode);
            return;
        }

        QString failure;
        QImage image;
        if (reply->error() != QNetworkReply::NoError) {
            failure = reply->errorString();
        } else {
            const QByteArray data = reply->read(kMaxImageBytes);
            if (data.isEmpty() || !image.loadFromData(data))
                failure = QStringLiteral("image decode failed");
        }

        if (image.isNull()) {
            // No crash, no partial paint: the theme bg-base stays behind.
            m_error = failure;
            update();
            emit loadFailed(m_error);
            return;
        }

        if (requestedMode == Theme::Mode::Light)
            m_lightImage = image;
        else
            m_darkImage = image;
        m_error.clear();
        m_cache = QImage();
        update();
        emit imageReady();
    });
}

const QImage &HubBackdrop::currentImage() const
{
    return m_mode == Theme::Mode::Light ? m_lightImage : m_darkImage;
}

QColor HubBackdrop::paletteScrim() const
{
    const QColor base = Theme::palette(m_mode).scrim;
    const int alpha = ServerConfig::effectiveScrimAlpha(m_scrimPercent, base.alpha());
    return QColor(base.red(), base.green(), base.blue(), alpha);
}

void HubBackdrop::ensureCache()
{
    if (!m_cache.isNull() && m_cacheSize == size() && m_cacheBlur == m_blur)
        return;
    m_cache = blurredCover(currentImage(), size(), m_blur);
    m_cacheSize = size();
    m_cacheBlur = m_blur;
}

void HubBackdrop::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    const QRect area = rect();

    if (currentImage().isNull()) {
        painter.fillRect(area, Theme::palette(m_mode).bgBase);
        return;
    }

    ensureCache();
    if (m_cache.isNull()) {
        painter.fillRect(area, Theme::palette(m_mode).bgBase);
        return;
    }

    painter.drawImage(area, m_cache);
    painter.fillRect(area, paletteScrim());

    if (m_vignette) {
        QRadialGradient vignette(area.center(), qMax(area.width(), area.height()) * 0.72);
        vignette.setColorAt(0.0, QColor(0, 0, 0, 0));
        vignette.setColorAt(0.62, QColor(0, 0, 0, 0));
        vignette.setColorAt(1.0, QColor(0, 0, 0, 110));
        painter.fillRect(area, vignette);
    }
}
