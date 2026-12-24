// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

// Client side of GET /api/v1/launcher/config (docs/LAUNCHER_GUI_DESIGN.md
// 10.2). The payload is data, not code: unknown fields are ignored, unknown
// card types are skipped, and every URL is checked again here even though the
// backend already filtered it. A wrong config must degrade to the built-in
// default theme, never break the window.
namespace ServerConfig {

struct Link
{
    QString id;
    QString label;
    QString icon;
    QString url;
    bool isNew = false;
};

struct Background
{
    QString light;
    QString dark;
    int blur = 16;
    int scrim = 72;
    bool vignette = false;
};

struct PlayButton
{
    QString label;
    QString texture;
    QString animatedTexture;
};

struct Server
{
    QString id;
    QString displayName;
    // Minecraft server address as host:port (port may be omitted, default 25565).
    // The hub passes it to the game when Play is pressed.
    QString address;
    QString minecraftVersion;
    QString fabricLoaderVersion;
    int javaMajor = 25;
    QString bannerUrl;
    Background background;
    QString accentFill;
    QString onAccent;
    PlayButton playButton;
    QList<Link> links;
    QStringList cardTypes;
    QString minLauncherVersion;
};

struct ParseResult
{
    QList<Server> servers;
    QStringList warnings;
};

// https everywhere; plain http only for loopback development.
[[nodiscard]] bool isSafeUrl(const QString &url);

// host or host:port, letters/digits/dots/hyphens/underscore; the port is 1-65535.
[[nodiscard]] bool isSafeServerAddress(const QString &address);

// True when `version` (dotted numeric) is at least `minimum`. An unparsable
// minimum is treated as satisfied so a typo in a config cannot lock everyone
// out of the launcher.
[[nodiscard]] bool versionAtLeast(const QString &version, const QString &minimum);

// True when the server demands a newer launcher than the running one. Not an
// error: the hub shows the "update required" screen instead.
[[nodiscard]] bool requiresUpdate(const Server &server, const QString &runningVersion);

// Alpha (0..255) for the backdrop scrim. The server may only strengthen the
// theme scrim: the 4.5:1 text floor cannot be verified pixel by pixel without
// the image, so a request below the theme token is clamped up to it.
[[nodiscard]] int effectiveScrimAlpha(int requestedPercent, int themeScrimAlpha);

[[nodiscard]] ParseResult parse(const QByteArray &payload,
                                const QString &runningVersion = QString());

} // namespace ServerConfig
