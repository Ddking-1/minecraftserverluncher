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
};

struct Background
{
    QString light;
    QString dark;
    int blur = 16;
    int scrim = 72;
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

// True when `version` (dotted numeric) is at least `minimum`. An unparsable
// minimum is treated as satisfied so a typo in a config cannot lock everyone
// out of the launcher.
[[nodiscard]] bool versionAtLeast(const QString &version, const QString &minimum);

[[nodiscard]] ParseResult parse(const QByteArray &payload,
                                const QString &runningVersion = QString());

} // namespace ServerConfig
