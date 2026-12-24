// SPDX-License-Identifier: GPL-3.0-only
#include "HubBackdrop.h"

#include "ServerConfig.h"
#include "core/SystemMotion.h"

#include <QBuffer>
#include <QLinearGradient>
#include <QMovie>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QRadialGradient>
#include <QUrl>
#include <QtGlobal>

#include <algorithm>

namespace {

constexpr int kMaxImageBytes = 8 * 1024 * 1024;
constexpr int kBlurSteps = 8; // blur 24 lp -> /9 ; blur 0 -> /1

// The built-in fallback screen is original artwork, not a copied Minecraft
// screenshot: a blocky landscape painted with QPainter. It exists so the hub
// always has a real image to blur, scrim and vignette, even offline or when the
// server has no background, and it keeps the third-party rule simple (no
// licensing question, nothing to redistribute).
quint32 mix32(quint32 value)
{
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    value ^= value >> 16;
    return value;
}

qreal blockNoise(int x, int y, quint32 seed)
{
    const quint32 hashed = mix32(static_cast<quint32>(x) * 73856093u
                                 ^ static_cast<quint32>(y) * 19349663u ^ seed);
    return (hashed & 0xffffu) / 65535.0;
}

struct FallbackColors
{
    QColor skyTop;
    QColor skyHorizon;
    QColor sun;
    QColor cloud;
    QColor hillFar;
    QColor hillMid;
    QColor hillNear;
    QColor grassTop;
    QColor grassFace;
    QColor dirt;
    int cloudAlpha = 34;
};

FallbackColors fallbackColors(Theme::Mode mode)
{
    FallbackColors colors;
    if (mode == Theme::Mode::Light) {
        // The day variant of the night landscape: a brighter sky, sunlit hills
        // and real grass green, so the light launcher still has visible art
        // under its (now lighter) white veil.
        colors.skyTop = QColor(QStringLiteral("#6FAFE0"));
        colors.skyHorizon = QColor(QStringLiteral("#D8EDF9"));
        colors.sun = QColor(QStringLiteral("#FFE7A0"));
        colors.cloud = QColor(QStringLiteral("#FFFFFF"));
        colors.hillFar = QColor(QStringLiteral("#9CC0A8"));
        colors.hillMid = QColor(QStringLiteral("#74A483"));
        colors.hillNear = QColor(QStringLiteral("#4F7D5E"));
        colors.grassTop = QColor(QStringLiteral("#7FC24F"));
        colors.grassFace = QColor(QStringLiteral("#589437"));
        colors.dirt = QColor(QStringLiteral("#7A5838"));
        colors.cloudAlpha = 120;
    } else {
        colors.skyTop = QColor(QStringLiteral("#0A0F1C"));
        colors.skyHorizon = QColor(QStringLiteral("#243450"));
        colors.sun = QColor(QStringLiteral("#D9C894"));
        colors.cloud = QColor(QStringLiteral("#DCE6F5"));
        colors.hillFar = QColor(QStringLiteral("#22304A"));
        colors.hillMid = QColor(QStringLiteral("#1A263A"));
        colors.hillNear = QColor(QStringLiteral("#131C2B"));
        colors.grassTop = QColor(QStringLiteral("#2E5138"));
        colors.grassFace = QColor(QStringLiteral("#24412D"));
        colors.dirt = QColor(QStringLiteral("#33281F"));
        colors.cloudAlpha = 28;
    }
    return colors;
}

QImage buildFallbackScreen(QSize target, Theme::Mode mode)
{
    target = target.expandedTo(QSize(16, 16));
    QImage canvas(target, QImage::Format_ARGB32_Premultiplied);
    canvas.fill(Qt::transparent);

    QPainter painter(&canvas);
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setPen(Qt::NoPen);

    const FallbackColors colors = fallbackColors(mode);
    const int block = qMax(6, qRound(qMin(target.width(), target.height()) / 22.0));
    const int columns = target.width() / block + 2;
    const int rows = target.height() / block + 2;

    // Sky: a vertical gradient, then blocky banding so it reads as a game
    // screenshot rather than a flat UI gradient.
    QLinearGradient sky(0, 0, 0, target.height());
    sky.setColorAt(0.0, colors.skyTop);
    sky.setColorAt(0.78, colors.skyHorizon);
    sky.setColorAt(1.0, colors.skyHorizon.darker(118));
    painter.fillRect(QRect(QPoint(0, 0), target), sky);

    for (int y = 0; y < rows; ++y) {
        const int alpha = 10 + static_cast<int>(blockNoise(y, 7, 0x51u) * 14.0);
        QColor tint = colors.skyTop;
        tint.setAlpha(alpha);
        painter.fillRect(QRect(0, y * block, target.width(), block), tint);
    }

    // A square sun/moon, Minecraft style, with a soft halo of blocks.
    const int sunSize = block * 3;
    const QPoint sunCenter(qRound(target.width() * 0.76), qRound(target.height() * 0.20));
    for (int ring = 3; ring >= 1; --ring) {
        QColor halo = colors.sun;
        halo.setAlpha(14 + 8 * (3 - ring));
        const int size = sunSize + ring * block;
        painter.fillRect(QRect(sunCenter.x() - size / 2, sunCenter.y() - size / 2, size, size),
                         halo);
    }
    painter.fillRect(QRect(sunCenter.x() - sunSize / 2, sunCenter.y() - sunSize / 2, sunSize,
                           sunSize),
                     colors.sun);

    // Clouds: three horizontal blocky clusters, deterministic.
    QColor cloud = colors.cloud;
    cloud.setAlpha(colors.cloudAlpha);
    for (int cluster = 0; cluster < 3; ++cluster) {
        const qreal heightFactor = 0.16 + 0.12 * cluster;
        const int baseY = qRound(target.height() * heightFactor);
        const int startX = qRound(target.width() * (0.06 + 0.26 * cluster));
        const int widthBlocks = 5 + cluster * 2;
        for (int i = 0; i < widthBlocks; ++i) {
            const qreal wobble = blockNoise(i, cluster, 0x2bu);
            const int x = startX + i * block;
            const int y = baseY + qRound(wobble * block);
            const int w = block * (1 + (i % 3 == 0 ? 1 : 0));
            painter.fillRect(QRect(x, y, w, block), cloud);
        }
    }

    // Three hill layers, each a column silhouette with per-column height noise.
    const qreal hillHeights[3] = {0.46, 0.58, 0.70};
    const QColor hillColors[3] = {colors.hillFar, colors.hillMid, colors.hillNear};
    for (int layer = 0; layer < 3; ++layer) {
        const int baseY = qRound(target.height() * hillHeights[layer]);
        for (int column = 0; column < columns; ++column) {
            const qreal noise = blockNoise(column, layer, 0x9eu);
            const qreal wave = 0.5 + 0.5 * std::sin((column + layer * 5) * 0.34);
            const int raise = qRound((noise * 0.7 + wave * 0.3) * block * (2.4 - layer * 0.5));
            const int top = baseY - raise;
            QColor columnColor = hillColors[layer];
            columnColor = columnColor.lighter(100 + static_cast<int>(noise * 12.0));
            painter.fillRect(QRect(column * block, top, block, target.height() - top),
                             columnColor);
        }
    }

    // Foreground: a grass-topped ground band with blocky dirt below and a few
    // grass tufts, so the bottom edge does not read as a flat colour.
    const int groundTop = qRound(target.height() * 0.80);
    const int grassHeight = qMax(block, block * 2 / 2);
    for (int column = 0; column < columns; ++column) {
        const qreal noise = blockNoise(column, 11, 0x77u);
        const int top = groundTop + qRound((noise - 0.5) * block);
        QColor dirt = colors.dirt;
        dirt = dirt.lighter(100 + static_cast<int>(noise * 14.0));
        painter.fillRect(QRect(column * block, top, block, target.height() - top), dirt);
        QColor grass = colors.grassTop;
        grass = grass.lighter(100 + static_cast<int>(noise * 10.0));
        painter.fillRect(QRect(column * block, top, block, grassHeight), grass);
        QColor face = colors.grassFace;
        face.setAlpha(120);
        painter.fillRect(QRect(column * block, top + grassHeight, block, block / 2), face);
    }

    painter.end();
    return canvas;
}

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
        stopMovie();
        m_lightGif.clear();
        m_darkGif.clear();
    }
    setMode(mode);
    update();
}

void HubBackdrop::setMode(Theme::Mode mode)
{
    if (mode != m_mode) {
        m_mode = mode;
        m_cache = QImage();
        stopMovie();
        update();
        const QImage &loaded = mode == Theme::Mode::Light ? m_lightImage : m_darkImage;
        if (!loaded.isNull())
            startMovie(mode);
    }
    // Fetch the image for the new mode even if the other mode is still loading;
    // otherwise a quick theme switch would leave this mode on bg-base forever.
    const bool loading = mode == Theme::Mode::Light ? m_loadingLight : m_loadingDark;
    const QImage &image = mode == Theme::Mode::Light ? m_lightImage : m_darkImage;
    if (!loading && image.isNull())
        requestImage(mode);
}

void HubBackdrop::stopMovie()
{
    if (!m_movie)
        return;
    m_movie->stop();
    m_movie->deleteLater();
    m_movie = nullptr;
}

void HubBackdrop::startMovie(Theme::Mode mode)
{
    // Only an animated GIF plays; a static image stays as loaded. Reduced
    // motion keeps the first frame instead of animating the backdrop.
    const QByteArray &gif = mode == Theme::Mode::Light ? m_lightGif : m_darkGif;
    if (gif.isEmpty() || SystemMotion::prefersReducedMotion())
        return;

    auto *movie = new QMovie(this);
    auto *buffer = new QBuffer(movie);
    buffer->setData(gif);
    if (!buffer->open(QIODevice::ReadOnly)) {
        movie->deleteLater();
        return;
    }
    movie->setCacheMode(QMovie::CacheAll);
    movie->setFormat(QByteArrayLiteral("gif"));
    movie->setDevice(buffer);
    if (!movie->isValid()) {
        movie->deleteLater();
        return;
    }
    m_movie = movie;
    connect(movie, &QMovie::frameChanged, this, [this, movie, mode](int) {
        if (m_movie != movie)
            return;
        const QImage frame = movie->currentImage();
        if (frame.isNull())
            return;
        if (mode == Theme::Mode::Light)
            m_lightImage = frame;
        else
            m_darkImage = frame;
        m_cache = QImage();
        update();
    });
    movie->start();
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
        bool animated = false;
        QByteArray &gifSlot = requestedMode == Theme::Mode::Light ? m_lightGif : m_darkGif;
        gifSlot.clear();
        if (reply->error() != QNetworkReply::NoError) {
            failure = reply->errorString();
        } else {
            const QByteArray data = reply->read(kMaxImageBytes);
            const bool isGif = data.size() >= 6
                && (data.startsWith("GIF87a") || data.startsWith("GIF89a"));
            if (data.isEmpty() || !image.loadFromData(data))
                failure = QStringLiteral("image decode failed");
            else if (isGif) {
                gifSlot = data;
                animated = true;
            }
        }

        if (image.isNull()) {
            // No crash, no partial paint: the theme bg-base stays behind.
            gifSlot.clear();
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
        if (requestedMode == m_mode) {
            stopMovie();
            if (animated)
                startMovie(requestedMode);
        }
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
    const bool fallback = currentImage().isNull();
    if (!m_cache.isNull() && m_cacheSize == size() && m_cacheBlur == m_blur
        && m_cacheFallback == fallback && m_cacheMode == m_mode)
        return;
    const QImage source = fallback ? fallbackImage(size(), m_mode) : currentImage();
    m_cache = blurredCover(source, size(), m_blur);
    m_cacheSize = size();
    m_cacheBlur = m_blur;
    m_cacheFallback = fallback;
    m_cacheMode = m_mode;
}

QImage HubBackdrop::fallbackImage(QSize target, Theme::Mode mode)
{
    if (target.width() <= 0 || target.height() <= 0)
        return QImage();
    return buildFallbackScreen(target, mode);
}

void HubBackdrop::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    const QRect area = rect();
    if (area.isEmpty())
        return;

    // There is no "background-less" state: without a server image the built-in
    // blocky landscape is blurred, scrimmed and vignetted exactly like a real
    // one, so the hub panels never sit on a flat colour.
    ensureCache();
    if (m_cache.isNull()) {
        painter.fillRect(area, Theme::palette(m_mode).bgBase);
        return;
    }

    painter.drawImage(area, m_cache);
    painter.fillRect(area, paletteScrim());

    if (m_vignette) {
        // Light mode keeps only a whisper of a vignette: the daytime art is the
        // background now, so a dark corner gradient would just dirty it.
        const int edge = m_mode == Theme::Mode::Light ? 36 : 110;
        QRadialGradient vignette(area.center(), qMax(area.width(), area.height()) * 0.72);
        vignette.setColorAt(0.0, QColor(0, 0, 0, 0));
        vignette.setColorAt(0.62, QColor(0, 0, 0, 0));
        vignette.setColorAt(1.0, QColor(0, 0, 0, edge));
        painter.fillRect(area, vignette);
    }
}
