// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

namespace SettingsStore {

// Project-owned launcher settings persisted as launcher.json.
struct Settings {
    QString javaPath;
    int minMemoryMb = 2048;
    int maxMemoryMb = 4096;
    QStringList jvmArgs;

    // Backend the launcher talks to (scheme://host[:port]) and the last account
    // that logged in. The access/refresh tokens are never stored here; they
    // live in the DPAPI-protected token store (TokenStorage).
    QString backendUrl;
    QString username;
    bool offlineMode = false;

    // Launcher GUI state. The theme is the player's light/dark choice; the
    // geometry is QWidget::saveGeometry() and the screen name it was saved on,
    // so the next start can clamp it into a monitor that still exists.
    QString theme = QStringLiteral("dark");
    QByteArray windowGeometry;
    QString windowScreen;

    // Global interface scale, 100..200 %. 150 % is the designed default, so a
    // player who never touches the slider gets the intended density.
    int uiScalePercent = 150;

    // Reduced motion (design 6.7): the duration tokens drop to zero and the 3D
    // preview stops its idle animation. `reducedMotionSet` tells "the player
    // chose off" apart from "never chosen", where the launcher follows the
    // operating system preference (SystemMotion).
    bool reducedMotion = false;
    bool reducedMotionSet = false;

    // The server (from GET /api/v1/launcher/config) the player last chose in
    // the hub. Empty means "the first server of the config". The display name
    // is not persisted: the config is the single source of truth for identity.
    QString serverId;
};

// Documented defaults.
[[nodiscard]]
Settings defaults();

// Fill unset fields with defaults.
void applyDefaults(Settings &s);

// Enforce memory bounds: min >= 512, max >= min, max <= 65536.
void clamp(Settings &s);

// A JVM argument is safe when it is non-empty, at most 1024 chars, equals its
// trimmed form and contains no control characters.
[[nodiscard]]
bool isSafeJvmArg(QStringView arg);

// Validate memory bounds and JVM arguments. Returns false and sets *error
// (when non-null) on the first problem.
[[nodiscard]]
bool validate(const Settings &s, QString *error = nullptr);

// Read settings from a JSON file. Returns false if the file is missing or
// malformed. Loaded values are defaulted and clamped.
[[nodiscard]]
bool load(const QString &path, Settings &out);

// Atomically write settings as JSON. Returns false on failure.
[[nodiscard]]
bool save(const QString &path, const Settings &in);

} // namespace SettingsStore
