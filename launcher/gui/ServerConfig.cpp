// SPDX-License-Identifier: GPL-3.0-only
#include "ServerConfig.h"

#include <QColor>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QUrl>

namespace ServerConfig {
namespace {

constexpr int kMaxServers = 20;
constexpr int kMaxLinks = 8;
constexpr int kDefaultBlur = 16;
constexpr int kDefaultScrim = 72;

QString trimmedString(const QJsonValue &value)
{
    return value.toString().trimmed();
}

} // namespace

bool isSafeUrl(const QString &url)
{
    if (url.trimmed().isEmpty())
        return false;
    const QUrl parsed(url, QUrl::StrictMode);
    if (!parsed.isValid() || parsed.host().isEmpty())
        return false;
    if (parsed.scheme().compare(QLatin1String("https"), Qt::CaseInsensitive) == 0)
        return true;
    if (parsed.scheme().compare(QLatin1String("http"), Qt::CaseInsensitive) == 0) {
        const QString host = parsed.host().toLower();
        return host == QLatin1String("localhost") || host == QLatin1String("127.0.0.1")
               || host == QLatin1String("::1");
    }
    return false;
}

bool versionAtLeast(const QString &version, const QString &minimum)
{
    if (minimum.trimmed().isEmpty())
        return true;

    const auto parts = [](const QString &text) {
        QList<int> out;
        const QStringList chunks = text.split(QLatin1Char('.'), Qt::SkipEmptyParts);
        for (const QString &chunk : chunks) {
            bool ok = false;
            const int number = chunk.toInt(&ok);
            if (!ok)
                return QList<int>();
            out.append(number);
        }
        return out;
    };

    const QList<int> required = parts(minimum);
    if (required.isEmpty())
        return true;
    QList<int> current = parts(version);
    while (current.size() < required.size())
        current.append(0);
    for (int i = 0; i < required.size(); ++i) {
        if (current.at(i) != required.at(i))
            return current.at(i) > required.at(i);
    }
    return true;
}

bool requiresUpdate(const Server &server, const QString &runningVersion)
{
    return !versionAtLeast(runningVersion, server.minLauncherVersion);
}

int effectiveScrimAlpha(int requestedPercent, int themeScrimAlpha)
{
    const int percent = qBound(0, requestedPercent, 100);
    const int requested = (percent * 255 + 50) / 100;
    return qBound(0, qMax(requested, qBound(0, themeScrimAlpha, 255)), 255);
}

ParseResult parse(const QByteArray &payload, const QString &runningVersion)
{
    ParseResult result;

    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(payload, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        result.warnings.append(QStringLiteral("invalid launcher config payload"));
        return result;
    }

    const QJsonArray servers = doc.object().value(QStringLiteral("servers")).toArray();
    for (const QJsonValue &value : servers) {
        if (result.servers.size() >= kMaxServers)
            break;
        if (!value.isObject())
            continue;
        const QJsonObject object = value.toObject();

        Server server;
        server.id = trimmedString(object.value(QStringLiteral("id"))).toLower();
        server.displayName = trimmedString(object.value(QStringLiteral("display_name")));
        if (server.id.isEmpty() || server.displayName.isEmpty()) {
            result.warnings.append(QStringLiteral("server entry without id or name ignored"));
            continue;
        }
        server.minLauncherVersion = trimmedString(object.value(QStringLiteral("min_launcher_version")));
        if (!versionAtLeast(runningVersion, server.minLauncherVersion)) {
            // Not an error: the hub shows the "update required" screen.
            result.warnings.append(QStringLiteral("server %1 requires launcher %2")
                                       .arg(server.id, server.minLauncherVersion));
        }

        const QString banner = trimmedString(object.value(QStringLiteral("banner_url")));
        if (!banner.isEmpty()) {
            if (isSafeUrl(banner))
                server.bannerUrl = banner;
            else
                result.warnings.append(QStringLiteral("server %1: unsafe banner_url dropped").arg(server.id));
        }

        const QJsonObject background = object.value(QStringLiteral("background")).toObject();
        const QString light = trimmedString(background.value(QStringLiteral("light")));
        const QString dark = trimmedString(background.value(QStringLiteral("dark")));
        server.background.light = isSafeUrl(light) ? light : QString();
        server.background.dark = isSafeUrl(dark) ? dark : QString();
        const int blur = background.value(QStringLiteral("blur")).toInt(kDefaultBlur);
        server.background.blur = qBound(0, blur, 24);
        const int scrim = background.value(QStringLiteral("scrim")).toInt(kDefaultScrim);
        server.background.scrim = qBound(0, scrim, 100);
        server.background.vignette =
            background.value(QStringLiteral("vignette")).toBool(false);

        const QJsonObject theme = object.value(QStringLiteral("theme")).toObject();
        const QString accentFill = trimmedString(theme.value(QStringLiteral("accent_fill")));
        const QString onAccent = trimmedString(theme.value(QStringLiteral("on_accent")));
        // The accent pair is only accepted together and only as hex; the
        // contrast check happens where the token is applied.
        if (QColor(accentFill).isValid() && QColor(onAccent).isValid()) {
            server.accentFill = accentFill;
            server.onAccent = onAccent;
        }

        const QJsonObject playButton = object.value(QStringLiteral("play_button")).toObject();
        server.playButton.label = trimmedString(playButton.value(QStringLiteral("label")));
        if (server.playButton.label.size() > 40)
            server.playButton.label.truncate(40);
        const QString texture = trimmedString(playButton.value(QStringLiteral("texture")));
        const QString animated = trimmedString(playButton.value(QStringLiteral("animated_texture")));
        server.playButton.texture = isSafeUrl(texture) ? texture : QString();
        server.playButton.animatedTexture = isSafeUrl(animated) ? animated : QString();

        const QJsonArray links = object.value(QStringLiteral("links")).toArray();
        for (const QJsonValue &linkValue : links) {
            if (server.links.size() >= kMaxLinks)
                break;
            const QJsonObject linkObject = linkValue.toObject();
            Link link;
            link.id = trimmedString(linkObject.value(QStringLiteral("id"))).toLower();
            link.label = trimmedString(linkObject.value(QStringLiteral("label")));
            link.icon = trimmedString(linkObject.value(QStringLiteral("icon")));
            link.url = trimmedString(linkObject.value(QStringLiteral("url")));
            link.isNew = linkObject.value(QStringLiteral("new")).toBool(false);
            if (link.id.isEmpty() || link.label.isEmpty() || !isSafeUrl(link.url))
                continue;
            server.links.append(link);
        }

        const QJsonArray cards = object.value(QStringLiteral("cards")).toArray();
        for (const QJsonValue &cardValue : cards) {
            const QString type = trimmedString(cardValue.toObject().value(QStringLiteral("type")));
            if (type == QLatin1String("server_status") || type == QLatin1String("news")
                || type == QLatin1String("event"))
                server.cardTypes.append(type);
        }

        result.servers.append(server);
    }
    return result;
}

} // namespace ServerConfig
