**Update 2026-12-29 (5) (`diag/server-lag-20261223`):** new self-made
server datapack `datapacks/craftable_nametag/` (1.20.1, `pack_format` 15):
shapeless recipe 2x paper + 1x string -> 1x name tag, id
`craftable_nametag:name_tag`. Zip `datapacks/craftable_nametag.zip` (519
bytes, SHA-256
`f3676cd0aa4129c49737db50f59b690439bdcdfa1c320c46525685b99963d8b9`), validated
on a vanilla 1.20.1 server (loads cleanly), deployed to the Minecraft server
`world/datapacks/craftable_nametag.zip` (pterodactyl:pterodactyl 644, hash
matched). Takes effect after the user's `/reload` or server restart.

**Update 2026-12-29 (4) (`diag/server-lag-20261223`):** added
`weatherglass-0.6.2-1.20.1-fabric.jar` (640 400 bytes, SHA-256
`137a640e9317ed5d1b8e73bb9e221625fef80a162fc01650f0713ed50a7281b9`) from local
`full01` to LXC 141 `/opt/mc-launcher-lite/instance/mods/`
(mclauncher:mclauncher 644, hash verified); live manifest revision
`9ba0a88ea80c8ecf` (200 files, 83 mods). No backend restart needed.

**Update 2026-12-29 (3) (`diag/server-lag-20261223`):** new client-side
Fabric mod **offhand-no-place 0.1.0** (Minecraft 1.20.1, Fabric Loader 0.16.10,
Fabric API, Java 17 toolchain): blocks placing `BlockItem` blocks from the
offhand via `OffhandPlacementMixin` (`interactBlock`/`interactItem` HEAD ->
`ActionResult.PASS`, no packet). Toggle button in the pause menu (Esc),
survival inventory (E), and creative inventory (E in creative); labels hu_hu /
en_us; persisted in `config/offhand-no-place.properties`
(`block_offhand_placement`, default true). 7/7 JUnit tests green; real
`runClient` verification against a local creative server passed (blocked ->
`PASS`/no block; after toggle off -> `SUCCESS`/stone placed; config
false/true; both screen buttons at expected positions; survival inventory
button checked in a survival world). Final jar 11 154 bytes, SHA-256
`253cda027215f370c840f5e1d1f7b2c6ae15054b4e970bc9b79841722e52045b`
deployed to LXC 141 `/opt/mc-launcher-lite/instance/mods/`; live manifest
revision `22dd0457caf2e78a` (199 files, 82 mods). Unlock All Recipes
datapack was reloaded by the user and is active.

**Update 2026-12-29 (2) (`diag/server-lag-20261223`):** modpack update: the two
new `full01` mods (`jei-1.20.1-fabric-15.75.0.244.jar` sha256 `ce250df2...abf715`,
`mezz_config-1.20.1-fabric-0.7.6.jar` sha256 `f6c84b0b...7bd8b`, JEI depends on
it) were copied to LXC 141 `/opt/mc-launcher-lite/instance/mods/`; the live
manifest (public GET `/api/v1/launcher/servers/koppany/instance`) now reports
revision `7584ae91bda0cb13`, 198 files, 81 mods and lists both jars. Datapack
`Unlock All Recipes` (Modrinth `BN4Hk9fL`, 1.14-1.20.1) uploaded to the MC
server `world/datapacks/unlock_all_recipes_1.0.0.zip` (`recipe give @a *`
every 200 ticks); activation needs `/reload` or a server restart - NOT yet
activated (players were online). Local `full01` also has
`weatherglass-0.6.2-1.20.1-fabric.jar` which is not in the served instance.

**Update 2026-12-29 (1) (`diag/server-lag-20261223`):** join-ticket TTL raised
120 s -> 900 s (`lite-server/gate.go`, test `expires_in: 900`) and the
lite-server linux/amd64 binary (11 052 664 bytes, SHA-256
`ccf7eddd2018cbbd6a89490982471a07590cd09728f454917629a926a575c1ee`) deployed
to LXC 141 (service active, `/healthz` ok, previous binary `/tmp/lite-server.prev`).
Root cause of the join failures: ticket issued before launch preparation
expired after 2 min while the manifest sync was still running. Web skin viewer
(`server/web/static/assets/js/components/skin-viewer.js`) now detects slim
skins and uses 3 px slim arms + `SLIM_LIMB_RECTS` (was classic UVs, cutting the
outer layer); the launcher `SkinView` was verified correct on the live slim
skin, no launcher change. Web viewer is not deployed live. Tests: `go test
./...` (lite) green, `node --check` green, `go test ./web/` green.

**Update 2026-12-24 (1) (`diag/server-lag-20261223`):** released **0.2.12**:
Play now waits for the HMAC update check and, if a newer version exists, does
not start the game: it downloads and launches the installer with a pending
launch marker, and the relaunched launcher resumes Play. Pre-launch content
sync is mandatory (failure aborts launch with retry). The running label waits
for the visible Minecraft window (`GameWindowProbe`); until then it shows
`JÁTÉK INDUL…`. Installer `BareLauncher-0.2.12-setup.exe` (15440812 bytes,
SHA-256 `de4e369a5c121dcfc8fdf453032f951059748e2499fb5f79092fee8754290fe3`)
deployed to LXC 141, manifest/HMAC/download/root page verified; ctest 44/44.
Server restart for Player Locator Plus still pending.

﻿# AI CONTEXT

Offline launcher/news triage: [resumable handoff](reliability-0211/START.md). Local fixtures only; deployment identity unverified.

> ⚠️ **Disclaimer:** The code in this repository is heavily generated and maintained by AI assistants. As such, there is no guarantee of continuous updates, bug fixes, or long-term maintenance. Use at your own risk.

**Update 2026-12-23 (3) (`feat/launcher-brand-logo`):** released **0.2.11**:
the hub top-left slot shows the server's SzetfagyunkSMP horizontal header
lockup again (`logo-horizontal-light/dark.png` in `branding.qrc`), not the
BareLauncher mark/wordmark; the `hubBrandWordmark` widget/member/style was
removed. Title bar, window icon and taskbar icon stay BareLauncher. Deployed
to LXC 141 (`update.version = 0.2.11`, installer
`BareLauncher-0.2.11-setup.exe`, sha256
`7b66055c53b9a6345bbbc37d9da0c93120f0d021d9707319fa99e33d403a1971`),
manifest/HMAC/download/root page verified, installed and visually verified
on the real client. Tests: ctest 44/44.

**Update 2026-12-23 (2) (`feat/launcher-brand-logo`):** released **0.2.10**
and deployed it live (LXC 141, manifest `0.2.10`, signed installer
`BareLauncher-0.2.10-setup.exe`, sha256 `061919ac8d2ab5bc24a7df01c341a5538b4449f2cecf28c9a3fe24e70dfabbcd`).
0.2.9 had a critical migration bug: `LegacyDataMigration::legacySiblingPath()`
used `QDir::cdUp()`, which fails on a first run when `BareLauncher` (or its
parent) does not exist, so migration silently did nothing and the scaffold
dirs blocked the next start ("target directory already has data"). Fixed by
deriving the legacy path from the string (`QFileInfo::absolutePath()` twice +
`QDir::filePath`); regression test case 10 in
`launcher/tests/test_legacy_data_migration.cpp`. Real-client verification on
this machine: migration `migrated: true renamed: true rewritten: 1`, old
AppData removed, `java_path` rewritten, settings/skins/tokens intact, one
instance loaded, single app entry. Backup:
`C:\Users\koppa\BareLauncher-backup-20261223`. Tests: ctest 44/44, Go
`go test -count=1 ./...` green. Follow-ups: user machines that installed
0.2.9 in the short window may have a scaffold-only target that blocks
migration (manual cleanup); interactive installer relaunch untested;
`lite-server/` still untracked.

**Update 2026-12-23 (`feat/launcher-brand-logo`):** the launcher is now
**BareLauncher**. Identity: Qt org/app `BareLauncher/BareLauncher`, exe
`BareLauncher.exe` (CMake target stays `MinecraftLauncher`, `OUTPUT_NAME`),
`Version.h kName`, `resources/barelauncher.rc` (embedded multi-size exe icon +
VERSIONINFO). Brand: nether-portal icons (16..256 px + .ico) in
`launcher/resources/branding/`, title bar icon + `BareLauncher`, hub brand row
(`hubBrandLogo` + `hubBrandWordmark`), settings card and window title; the
server header image stays. `LegacyDataMigration` runs before logging and
atomically renames the old AppData/LocalAppData directories
(`MinecraftServerLauncher/MinecraftLauncher` -> `BareLauncher/BareLauncher`),
with a copy fallback, never overwriting a non-empty target, rewrites legacy
absolute paths in global + per-instance `launcher.json` (all slash/escaped
forms) and removes a partial target after a failed copy. Installer is
`packaging/nsis/BareLauncher.nsi` (output `BareLauncher-<v>-setup.exe`,
staged `BareLauncher.exe`, 64-bit registry view, interactive relaunch) and
cleans legacy shortcuts (incl. pinned), registry keys in both views and files
only after installing the new ones. Update filename is `BareLauncher-<v>-setup.exe`
in `server/api/updates.go` and `lite-server/main.go`. Tests: ctest 44/44.
Local dev-build verification only; no version bump, deploy or release yet.

**Update 2026-12-22 (`feat/launcher-brand-logo`):** the launcher now carries the
SzetfagyunkSMP brand artwork as an embedded Qt resource
(`launcher/resources/branding.qrc`, generated from
`C:\AI\szetfagyunksmp\szetfagyunksmp-logo-kit`): a 20x20 small symbol plus
`SzetfagyunkSMP` title in the title bar, and the horizontal lockup (light/dark
by theme) at the hub's top-left with the text banner kept as the
accessible/fallback label. Built and tested locally only (`ctest` 43/43); no
version bump, update manifest change or deploy yet - this waits for the user's
approval of the local previews.

## Project identity

This is a private Minecraft network launcher/client ecosystem.

First target:
Windows 10/11
Minecraft 1.21.11
Fabric 0.19.2
Java 24

**Update 2026-12-16 (`test/join-ticket-transport-e2e`):** backlog item A11
(real join-ticket transport E2E) is **BLOCKED / NOT RUN** on this machine.
Targeted probes found Java 25 and the `.minecraft` / `MinecraftServerLauncher`
directories, but `%APPDATA%\.minecraft` is empty (no `versions/`, `mods/`,
`libraries/`), there are no Minecraft/Fabric jars, the launcher appdata has no
`instances/`, `versions/` or `runtime/`, no Velocity proxy distribution is
present, and there is no `java`/`javaw` process or listener on
25565/25566/25577/8089. Built repo jars
(`velocity/build/libs/minecraftserverlauncher-velocity-0.1.0.jar`,
`client-mod/build/libs/launcher-join-ticket-0.1.0.jar`) exist but cannot load
without a proxy and game. No downloads/installs and no substitute E2E.
Unit/integration checks instead: Go join-ticket API tests pass (15 join/proxy
tests), Go database join-ticket tests pass (6), launcher CTest
`join_ticket_handoff` passes (1/1), `client-mod` offline test passes (4/4),
`velocity` offline tests 18/20 with 2 pre-existing failures in
`BackendAuthClientTest` (2-arg `validateJoinTicket` rejects empty
`connectionId` before HTTP). Manual steps for a real run are in
`docs/BACKLOG.md` A11 and `docs/TOKEN_TRANSPORT.md`.

**Update 2026-12-10 (`feat/session-network-hardening`):** a join ticket is now
bound to the network it was requested from and the backend allows only one live
game connection per account. See `docs/NETWORK_BINDING.md` and DECISION-021.
Short version:

- Issue stores a coarse prefix (`/24` IPv4, `/64` IPv6) and, if
  `AUTH_GEOIP_DB` points at a DB-IP City Lite MMDB, the country. The exact
  address is never stored. Spend compares the player address the proxy reports
  and accepts `Exact`/`SamePrefix`/`SameRegion`/`SameCountry`; anything else is
  `network_changed`. GeoIP is optional; a configured-but-unreadable file is a
  fatal startup error.
- `player_presence` is a 20-second lease keyed by a per-connection id. The proxy
  beats every 5 seconds; a live claim is displaced only by `takeover=true`,
  which the launcher sends only after the player confirms a red destructive
  dialog, and takeovers are budgeted (5 / 10 min). The displaced connection is
  disconnected on its next heartbeat.
- Refresh rotation is conditional on the presented digest and remembers the
  previous one; replaying a rotated-away token revokes the whole session.
- The real access token is no longer exported to the game process
  (`MCSERVER_SESSION_TOKEN` is gone from `LauncherPartLaunch` and
  `GameLauncher`): only the join-ticket file path is passed.
- Hardening in the same pass: `BackendAuthClient::post` no longer calls
  `ignoreSslErrors` (it used to accept a forged certificate and hand over the
  password); login no longer sets the unread `alpha_session` cookie; a foreign
  `session_id` answers 404 like a missing one; tripwire details are control
  character stripped and length capped, and trusted-proxy IPs must parse as IPs;
  the anti-bot key map is bounded; expired access tokens and sessions are swept
  hourly; a partially failed admin ban answers 500 instead of claiming success.

**Update 2026-12-09 (`feat/join-ticket-transport`, complete but not yet proven
end to end):** the transport half of DECISION-010 exists. The launcher asks for
a single-use join ticket (`POST /api/v1/join-ticket`, bearer auth), writes it to
`launch/join-ticket.txt` and passes only the path as
`MCSERVER_JOIN_TICKET_FILE`. The Fabric client mod (`client-mod/`, 1.21.11,
Loader 0.19.2) answers the proxy's login-phase query on
`minecraftserverlauncher:join-ticket` with the ticket. The Velocity plugin asks
in `PreLoginEvent` via `LoginPhaseConnection.sendLoginPluginMessage`, so the
login does not continue until the answer or a 5-second timeout, and spends the
ticket at `POST /api/v1/proxy/join` (admin token). The spend is one conditional
UPDATE (`used = 0 AND lower(username) = lower(?) AND expires_at > ?`), so replay,
expiry and wrong-name use all answer `denied` and cannot be told apart. The
whole chain is unit-tested in all four components, but no real Velocity proxy or
game client has run it here. The old `POST /api/v1/proxy/auth` path remains for
unupgraded proxies.

**Update 2026-12-09 (`feat/server-crash-report-validation`, complete):**
the server side of the crash-report check landed, closing BACKLOG A10.
`server/api/crash_report.go` (moved out of `forgot.go`) decodes the request
into a fixed struct (`message`, `logs`, `machine`, `os`; unknown keys are
dropped), enforces the launcher's limits (4000 and 256k runes, 2 MiB body)
and runs the same seven payload rule groups as the client
(`cmd /c` / `powershell -enc`, `rm -rf /`, `mkfs` / `dd if=/dev/zero`,
`/bin/sh -c` / `bash -c` / `curl | sh`, OSC 52 / screen clear, `<script` /
`javascript:`, traversal). Statuses: 400 malformed/empty, 413 too large,
422 unsafe log, 202 accepted. A rejected line is never written to the log;
an accepted report is logged with `%q`-escaped, control-character-stripped
fields plus `log_bytes`/`log_lines`. There is still no crash-report table or
admin view, so render-time HTML escaping stays a documented requirement
(use `html/template`/`html.EscapeString`, never concatenation). The Go
toolchain is available on this machine (`go test ./...` passes), so the
server is no longer an unverified area.

**Update 2026-12-08 (`feat/launcher-gui-motion-and-confirmations`, GUI polish 3, complete):**
the third GUI round focused on motion, news, password rules and crash-report
safety.

- `SkinView`: rest yaw is -15° (`kRestYawDegrees`), the projection centre moved
  to 0.44/0.60; the nameplate is now a screen-aligned billboard
  (`foreshorten = 1.0`, plate clamped to the head top), so 90° yaw stays
  readable. `SkinView::restYawDegrees()` is the test hook.
- `LauncherWindow`: every overlay is a child of `centralWidget()` and the title
  bar is raised after each open, so minimize/maximize/close work over the
  settings, news and skin-editor cards while the scrim stays. Overlay fade:
  140 ms in / 120 ms out with `m_overlayFadeToken` (a stale fade cannot hide a
  reopened panel); `m_settingsOpen` is logical state. Screen changes and theme
  changes are snapshot crossfades (200/220 ms) via `QLabel#themeFadeVeil`.
  Reduced motion makes all of them immediate.
- News: the overlay is a widget list (`QScrollArea` + `QWidget#newsList` +
  `QVBoxLayout`): one label each for title/date/body, a 1 px `#newsSeparator`
  centred at 80% between two stretches, a smaller date, today shows only
  `HH:mm`, and the card height follows the list's `sizeHint` + 96 lp chrome
  (bounded).
- Light theme: the hub scrim is 25% (`scrim` alpha 64) so the daylight art
  reads; the overlay veil stays 58%, and the light vignette is 36.
- Password: minimum 8 chars + uppercase + digit; the meter has 4 segments and
  three fixed criteria (8 chars, uppercase, special) plus a 12-char segment.
  Wrong credentials now say "Hibás a felhasználónév vagy a jelszó.\nPróbáld
  újra." (`FriendlyError::kBadCredentials`).
- Settings feedback: update check has a status line and a hidden 30 s cooldown
  (plus a 20 s result timeout); `secondary` buttons darken and move 1 px while
  pressed.
- Crash report: new `core/LogSafetyScanner` (shell commands, log/terminal
  injection, embedded scripts, traversal) with 5 tests; `CrashReportDialog`
  refuses an empty report, shows only this machine's log (no file picker),
  toggles the viewer, and on a scanner hit refuses the upload and unchecks the
  log. Server-side repetition is still open (BACKLOG A10, DECISION-020).
- Verified live with the mock backend: auth -> hub, settings overlay, theme
  crossfade mid-transition, news overlay (today = time only), empty crash
  report disabled, log viewer toggle, and a `rm -rf /` line rejected with "gyökér
  könyvtár törlése (sor: 5)". CTest is all green (37 tests; `test_launcher_window`
  covers the overlays). True hardware DPI/4K and the Go backend remain
  unverified (no Go toolchain here).

**Update 2026-12-08 (`feat/launcher-gui-motion-and-confirmations`, GUI polish 2, complete):**
the second GUI round touched every screen.

- `SkinView`: the perspective divide used `z + distance`, so the side turning
  away grew; it is now `kCameraDistance - z` with the camera at 96 and
  `focal = height * 2.4`. The vanilla outer layer is scaled uniformly (1.125×)
  instead of additively inflated, so thin limbs no longer fatten; the outer
  faces get a small depth bias. The rest pose tilts the head back 9°
  (`kHeadRestPitchDegrees`). The nameplate is anchored to the rotated head,
  squeezes/tilts with yaw and shortens with pitch; it has a square pixel frame
  and a small Consolas label upscaled 2× with nearest-neighbour sampling (the
  Minecraft font is not licence-compatible). The plate is sized from the
  upscaled text so letters stay inside the frame. Stage hint is 280×430.
- `LauncherWindow`: hub grid margins are 12 lp, the skin stage is 240×400, the
  play column spans columns 0–2 so it is centred against the whole grid, the
  flat `QStatusBar` strip is gone and `showStatus()` writes into the launch
  column. A `topActions` row holds the 36×36 theme toggle and settings cog.
  The Appearance card gained the "Felület mérete" slider (100–200 %, default
  150 %, range 0.55–2.1); `uiScale` is damped, the factor is `percent / 150`,
  and `ui_scale_percent` is persisted. A maximized window aligns its client
  rect to the monitor work area (`WM_NCCALCSIZE` + `IsZoomed`); checked at
  1920×1080. `buildNewsOverlay()` opens an in-app 680×540 × `uiScale` card
  (`QTextBrowser#newsBody`, X/Esc/resize); the rail shows only the first news
  as a word-boundary teaser with `…`.
- `Theme`: new `themeToggleIcon()`, solid `settingsIcon()` and `eyeIcon()`
  QPainter drawings on a 2× DPR canvas (one scale only), shared QSS for the
  square chrome buttons, `#newsOverlay`/`#newsCard`/`#newsCloseButton`, the
  ready registration button state, and the light-mode `#titleBarLabel` colour.
  Light tokens: scrim `186` (73 %), overlay veil `148` (58 %), glass panel
  `222`; dark glass `228`. The light fallback backdrop is now a daylight
  pixel-art landscape (sky, clouds, hills, grass, dirt).
- `AuthView`: the password eye is inside the field (30 lp text margin, 18 lp
  icon, recoloured by `refreshChromeIcons()`), the password boxes match the
  username width, and every password field is built by `buildPasswordField()`.
  Strength has six segments: minimum 10 chars + uppercase + digit, then the
  optional 12, special and 16 steps; errors only on `editingFinished`/submit;
  `authNudge` hints at one missing field; the ready button shows ✓ and the
  `[ready="true"]` fill. The footer has the same 36×36 theme toggle as the hub.
- `SettingsStore`: `uiScalePercent` load/save/clamp.
- Verified live in light and dark themes: rotation, pitch, second layer,
  nameplate, strength pop, ready button, news overlay, maximized client size.
  CTest 36/36 (`test_launcher_window` 34 cases, `test_launcher_gui` 20 cases).
  True hardware DPI was still not remeasured; light-mode art sits under the
  server's 72 % scrim.

**Update 2026-12-08 (`feat/launcher-gui-motion-and-confirmations`, complete):**
design 6.7 and 7.3.4 are implemented. New `core/SystemMotion` reads Windows'
"Animation effects" switch (`SPI_GETCLIENTAREAANIMATION`);
`SettingsStore::reducedMotion`/`reducedMotionSet` write `reduced_motion` only
after an explicit choice, so an untouched install follows the OS at every start.
`SkinView::setReducedMotion()` (forwarded by `SkinEditOverlay`) freezes the walk
phase and drops inertia/spin/return; manual drag still works. New
`gui/ConfirmDialog` is the in-window destructive modal: exact trimmed typed
match, 3 s arm delay with a live countdown, Esc/outside-click cancel, Tab focus
trap, theme + `uiScale` apply because it lives inside the settings overlay.
"Profil törlése" removes local data only (token, remembered username, cached
skins, status) and says the server account remains; the backend has no
self-service deletion (DECISION-016). "Launcher törlése" is two steps (warning,
then typed `TÖRLÉS`) and removes `launcher.json`, `launcher.log`, `tokens/` and
`skins/` before quitting. `AuthView` now has a bottom-right settings gear, since
offline/first-run players could not otherwise reach the backend URL or offline
switch. `Theme` gained the confirm-dialog QSS, destructive button states and a
full `QCheckBox` block (the native dark palette drew white label text on the
light card). Verified on the real window at 1600x950 (dark + light), 960x540 and
simulated 125/150/200% (`QT_SCALE_FACTOR`); true hardware DPI was not changed.
CTest 36/36, `test_launcher_window` 34 cases.

**Update 2026-12-08 (`feat/launcher-gui-polish`, complete):** the polish pass
adds self-painted caption buttons in `gui/TitleBar` with a matching HTCLIENT
hit-test (no native flash, no double click), a base `QPushButton` rule plus one
thin arrow-less scrollbar in `gui/Theme`, theme-dependent `overlayVeil` and
`glassPanel` tokens, a damped `uiScale` owned by `LauncherWindow` and threaded
through `Theme::styleSheet(palette, uiScale)`, the skin stage, the play button
and `SkinEditOverlay`, an original painted fallback backdrop in
`gui/HubBackdrop::fallbackImage()`, the vanilla outer skin layer plus pitch/yaw
inertia, a painted nametag and `.png` drag & drop in `gui/SkinView`.

The real-window review then fixed the card sizing class of bug in all three
overlays: a `QScrollArea` reports its own cached size hint, so a centred card
collapsed and left filler or clipped content. `AuthView` now fits the visible
stacked page, `LauncherWindow::updateSettingsCardGeometry()` and
`SkinEditOverlay::updatePreviewSize()` measure their content at the real width
and cap it to the window. The same review fixed the base-button padding that
emptied the square gear/X buttons, the clipped hub labels, the short "Java 21
kész." line (path in the tooltip, design 4.2), the nametag overlap, the
"· local-dev" clip, and the unthemed eye emoji. CTest is 36/36
(`test_launcher_window` 29 cases, including `authCardFitsTheVisibleForm`,
`skinEditorFitsTheCardAroundThePreview`, `skinEditorAcceptsPngDropLikeTheHub`).
A real Explorer drag & drop was not tried by hand; the handlers are tested.

**Update 2026-12-08 (`feat/launcher-gui-foundation`):** the GUI plan is
implemented. The hub comes from `GET /api/v1/launcher/config` (server list,
banner, background with blur/scrim/vignette, accent pair, play label, links,
`min_launcher_version`), `gui/SkinView` textures the character with the vanilla
per-face UVs (64x64 and legacy 64x32) and handles drag/click/idle return, and
`gui/SkinEditOverlay` + `core/SkinSlotStore` provide the account card with five
local slots (the backend still owns the active skin and the approval workflow).
Launch phases follow 8.4 with a 2 lp indeterminate bar. The launch task must
stay alive while the game runs: destroying it destroys its `QProcess`, and the
Qt destructor kills the child. `LauncherWindow::closeEvent` detaches the process
so closing the launcher does not stop the game. The crash dialog lists host
name, OS, message and the appended launch log, and the log can be omitted.
CTest is 36/36. Still open: a real news source, a server-status endpoint, the
7.3.4 destructive modals, reduced motion, and the Go tests for the sanitizer
fixes (no local Go toolchain; CI runs them).

## Launch path (task branch `fix/launch-command-reconstruction`, 2026-12-06)

The assembled Minecraft 1.21.11 command line is now runnable, verified by
`launcher/tests/test_launch_command.cpp`:

- `-cp` is built by `GamePaths::buildClasspath` from
  `ResolveLibraries::resolvedJars()`: the client jar first, then libraries whose
  metadata does not set `"classpath": false`. Every entry already passed
  `isSafeRelativePath`/`isSha1`/`pathInside` and exists on disk.
- The main class comes from `version.json` `main_class`
  (`net.minecraft.client.main.Main` for 1.21.11), never a literal.
- `--assetIndex` comes from `version.json` `asset_index.id`. A missing
  `main_class` or `asset_index` fails with a message naming the key.
- `--server`/`--port` (removed in 1.20) are replaced by
  `--quickPlayMultiplayer host[:port]`; `--userType` (removed in 1.21.9) is never
  emitted; `--versionType` is left out and defaults to `release`.
- The session token is not on the command line. It travels in the
  `MCSERVER_SESSION_TOKEN` environment variable (the same name
  `core/GameLauncher` uses); the command line carries the fixed unusable
  sentinel `<redacted>`. Turning that environment value into a join ticket is the
  DECISION-010 Fabric mod, which does not exist yet, so vanilla join
  authorization is not end-to-end (DECISION-011). Do not claim otherwise.
- `PackProfile::save()` merges: only `components` is rewritten, so `libraries`,
  `asset_index`, `main_class` and `client_jar` survive a save.

CTest is 33/33 on this branch (31 before). Still open: GUI Play wiring, real
native extraction, the DECISION-010 client mod.

**Update 2026-12-06 (`feat/launcher-play-and-design`):** GUI Play wiring is
done. The window now shows the instance list, one Play button, the per-step
launch log and the blocked/launching/failed state; `refreshLaunchUi()` is the
single decision point, so the reason a launch cannot start is always visible.
Java is resolved once before the pipeline through an injectable seam. The
stylesheet lives in `launcher/resources/launcher.qss` and is compiled in
through `resources.qrc`. CTest is 34/34 with the new `launcher_play` suite
(8 cases). Two defects were fixed on the way: `PackProfile::save()` fabricated
an empty `version.json` (which turned an honest "missing library metadata" into
a confusing later failure), and `finishLaunch()` immediately overwrote a
failure message with "ready to launch". Remaining: nothing downloads or creates
an instance, so Play still needs a `version.json` declaring `libraries` and
`asset_index`; native extraction and the DECISION-010 client mod are still
open.

**Update 2026-12-06 (`fix/native-extraction`, `fix/native-classifier-scope`):**
native extraction is real. `ExtractNatives` unpacks the resolved native jars
with `QZipReader`, host-classified through `NativePlatform`; entry names, sizes
and destinations are checked against untrusted archive content, and a traversal
entry is rejected by test. The classifier now reads the **file name only**,
because a directory segment containing `-natives-windows` used to decide the
platform of the file inside it. CTest is 35/35 at that point.

**Update 2026-12-07 (`feat/launcher-app-shell`):** the launcher is now an
application and not only a set of modules. `app/AppStartup` installs a
`qInstallMessageHandler` that writes every `qInfo`/`qWarning` to
`<AppData>/launcher.log` through `RotatingFileLogger`, and starts the update
check without blocking the window; `app/UpdateManagerSource` adapts the tested
`UpdateManager`. `main.cpp` is the composition root. The dead
`game/MinecraftLauncher` (hardcoded classpath, token on the command line) is
deleted. `--version` used to print nothing even on master; it now writes to
stdout directly. CTest is 36/36. Still open: crash reporting is not wired from a
fatal path, there is no automatic update download, nothing downloads or creates
an instance, and the DECISION-010 client mod does not exist.

**Update 2026-12-07 (`fix/launcher-windows-subsystem`):** the launcher is now a
GUI-subsystem binary (`WIN32_EXECUTABLE`), so starting it no longer opens an
empty console window next to the real one. `--version` had to move ahead of
`QApplication` and now writes to the stdout handle, so it still works with a
redirect, a `cmd /c` redirect and a pipe. A `freopen("CONOUT$")` version broke
`--version > file` and was replaced. Separately: the old `launcher/build`
folders are stale MSVC builds missing `Qt6Gui.dll` and cannot be started; build
fresh instead of reusing them. CTest is still 36/36.

## Launcher window structure (task branch `feat/launcher-pages`, 2026-12-07)

The window is an application shell, not one long form. A sidebar
(`buildSidebar`) switches a `QStackedWidget` between four pages, and the public
API is `MainWindow::showPage(Page)` / `currentPage()` with
`Page::Play/Account/Settings/Tools` in sidebar order.

- **Play** (`buildPlayPage`) — instance list, instance detail, launch status,
  Java status, the Play button, and the launch log. The list is a bounded picker;
  the log takes the remaining height.
- **Account** (`buildAccountPage`) — a `QStackedWidget` with three states: login,
  registration, and the profile of the signed-in account (username, logout, skin
  upload). `LoginDialog` no longer exists. Registration goes through
  `SessionManager::registerAccount` to `POST /api/v1/auth/register`.
- **Settings** (`buildSettingsPage`) — backend URL, memory slider with the
  machine-derived ceiling, offline mode. Scrolls, and sits in a bounded column.
- **Tools** (`buildToolsPage`) — news, crash report, modpack import, version and
  device info.

Client-side credential rules live in `core/CredentialRules` and mirror the
backend (`server/api/handlers.go`: `validUsername` 3-32 ASCII letters/digits/_/-,
`validPassword` at least 8 characters). They exist so the form can explain a
problem before a request is sent; the client is never the authority and the
backend re-validates everything.

Long, space-free file paths are one word to Qt's line breaker, so they used to be
clipped in the Java status label. `core/PathDisplay::withSoftBreaks` inserts
U+200B after every separator; the label text stays complete and selectable, and
the exact path is in the tooltip.

Not implemented on the Account page: password change, session management, and a
dedicated "waiting for approval" state (the server message is shown verbatim
through `FriendlyError::explain`).

## Launcher GUI redesign (design task `docs/launcher-gui-design`, 2026-12-07)

The approved design (not yet implemented) replaces the sidebar shell above with a
single hub composition. Source of truth:
`docs/LAUNCHER_GUI_DESIGN.md`; visual reference:
`docs/mockups/launcher-gui-mockup.html` (design only, never shipped).

- One primary action: the play button at bottom centre. Five fixed corners:
  server banner + picker top left, 3D skin bottom left, play bottom centre, gear
  and extra buttons top right. Settings are an overlay above the hub, not a page.
- Window: native Win32 frame retained with the non-client area cut to zero
  (`WM_NCCALCSIZE`), own 32 lp title bar, 44x32 lp window buttons, 480x300 lp
  minimum, first open 1024x576 lp on the cursor's monitor, saved geometry clamped
  so at least 160x48 lp stays visible, per-monitor DPI v2.
- Tokens: light and dark are both required. Accent is split because the current
  `launcher.qss` accent `#3F8F6E` gives only 3.9:1 with white text; the design
  uses `#276B4C` for fills (6.4:1) and `#63BD92` for accent text (8.0:1).
- Every interactive element follows one eight-state machine (enabled, hover,
  pressed, pressed-then-dragged-out with no click, released, focus, disabled,
  loading).
- The server supplies banner, background, blur/scrim, accent, play-button label
  and texture, links, cards and a minimum launcher version as data, so a new
  server needs no rebuild. Unknown fields are ignored, URLs must be `https://`,
  theme colours are contrast-checked in the launcher.

Implementation is blocked on the ten questions at the end of the design document.
Three come from a mismatch with today's code: the launcher is C++/Qt 6.6.3 (not
Go, which is the backend language), the backend stores neither e-mail nor display
name although registration asks for both, and the username rules differ between
the web form (3-16, `[A-Za-z0-9_]`) and the backend (3-32, `[A-Za-z0-9_-]`).
DECISION-013 records the direction with status PROPOSED until those are answered.

## Web frontend foundation (task branch, 2026-11-18)

An alpha web UI now lives in `server/web/static` and is embedded by
`server/web/web.go`. It is a build-free vanilla ES-module SPA with dedicated
routes `/login`, `/register`, `/dashboard`, `/players` and `/admin`, a dark/light
theme persisted in `localStorage`, a custom interactive canvas skin viewer, a
multi-server context (one enabled server for now, launcher handoff via
`?server=`/`?instance=`) and a registry for plugin statistic modules. The admin
screen has a granular role/permission model and a UI-only simulator; the client
is not an authorization boundary.

This work is on `feat/web-ui-foundation` and is **not merged into `master`** yet.
It uses a local mock data/session provider (`data/api.js`) for the alpha; the
next integration step is replacing it with the authenticated Go API. See
`docs/WEB_FRONTEND.md` for the architecture, test evidence and limitations.

A follow-up task branch `feat/skin-approval-password-reset` extends the alpha
web UI with a skin approval flow (auto-apply, pending admin review, whitelist/
blacklist, 3D preview, rejected-skins revocation) and a password reset flow
(random temp password + forced change, 5-criteria strength meter). Backend:
new skin uploads insert a pending approval row. See `docs/WORK_STATE.md`.
The Go toolchain was available on the development machine for this task, so the
Go web package was compiled and its tests passed (`gofmt`, `go vet`,
`go build ./web/...`, `go test -count=1 ./web/...`), and the embedded SPA was
verified through the real Go handler on `http://127.0.0.1:8090` including the
favicon, CSP and legacy-redirect behavior. Browser tests used the compiled Go
server, not only the static PowerShell server.

## Current phase

PHASE 3 — LAUNCHER FEATURE COMPLETION + BACKEND ROBUSTNESS (COMPLETE)

The Prism minimal-core / licensing checkpoint is RESOLVED at architecture
level (DECISION-003, DECISION-004; see `docs/PRISM_MINIMAL_CORE.md` and
`docs/PRISM_ARCHITECTURE_REVIEW.md`).

The Go + SQLite backend is implemented, hardened and fully tested on `master`:
auth, account management (profile, password change, session list/revoke),
middleware (request logging, panic recovery, security headers), readiness
probe, rate limiting, and admin HWID bans. `go build`, `go vet` and
`go test ./...` pass (run them from `server/`, the Go module root; the current
baseline is 200+ passing tests). The backend exposes the processed skin-file
API under `/api/v1/skin-files` (multipart upload with a `skin` field, raw PNG,
head avatar, owner-only delete/activate) and the Pterodactyl webhook
(`POST /api/v1/webhooks/pterodactyl`, HMAC-verified, fails closed with 401 when
no secret is configured). Both are wired in `server/main.go`. Skin files are
stored in a concurrency-safe store that persists to `AUTH_SKIN_STORAGE_DIR`.
The account-scoped named-skin API stays under `/api/v1/skins`.
See `docs/DECISIONS.md` DECISION-006 and `docs/WORK_STATE.md`.

The C++/Qt6 launcher core is implemented on `master` and the build baseline is
GREEN on Windows 11, verified 2026-11-16: CMake configure and a Release build
with Qt 6.6.3 succeed, `MinecraftLauncher.exe` and every CTest binary are
produced, and `ctest` reports all tests passing (23/23 at that time). The
verified toolchain is the Qt 6.6.3 `mingw_64` package with MinGW GCC 13.1, and
the MSVC 2022 Build Tools (MSVC 19.44, Windows SDK 10.0.26100) were installed
later on 2026-11-16: the MSVC Release build is clean under `/W4 /WX` and
`ctest -C Release` also passed. Re-verified 2026-11-17 on the owner's Windows
machine with Qt 6.6.3 `msvc2019_64`, MSVC 14.52 (Visual Studio 18 Insiders),
CMake 3.30.5 and Ninja: configure and build succeed and `ctest` reports
**31/31 passing** — the suite has grown to 31 targets (memory_clamp,
system_memory, game_exit_diagnostics, friendly_error and friendly_error_paths
were added after the earlier 23-test runs, and token_storage,
resolve_libraries and resolve_assets came with the PR #8 resolver port). The warnings-as-errors gate applies to every test executable as well
(`/W4 /WX` on MSVC, `-Wall -Wextra -Werror` on GCC/Clang), so test-only code
cannot hide warnings.

Continuous integration: a self-hosted GitHub Actions runner (`debian-ai-runner`,
runner 2.338.2) runs on the LAN Debian 13 host `192.168.1.23` as a systemd
service, with labels `self-hosted, linux, x64, debian-13`.
`.github/workflows/linux-ci.yml` uses it for the Go backend suite and the
Velocity build.
`launcher.yml` and `backend.yml` target GitHub-hosted `windows-latest` (Option A);
both really run there (backend: go mod verify/vet/test/build;
launcher: Qt 6.6.3 `msvc2019_64`, Configure, Build, 36/36 CTest tests). That image
is `windows-2025-vs2026`, so the Configure step detects the newest Visual Studio
generator instead of pinning VS 17, `install-qt-action` is given an explicit
`dir` (aqt installs into `<workspace>/Qt/<version>/<arch>` because it appends its
own `Qt` folder), and a failed Qt install fails the job (no `continue-on-error`
or gated steps that could skip the build). The old `ci.yml` was deleted because
it duplicated the other workflows and queued an unfiltered Windows job on every
push to `master`.

`launcher.yml` briefly preferred a self-hosted Windows runner and fell back
through `runner-fallback.yml`. No runner with the `windows`/`launcher` labels was
ever registered for this repository, so each push queued for 15 minutes, the
fallback cancelled it and dispatched a hosted run: the build passed, but the
cancelled run left a red check on every `master` commit. Since 2026-12-07 the
workflow is Option A by default (`runs-on: windows-latest`, `workflow_dispatch`
default `runner: hosted`); the self-hosted path stays selectable by hand, and
`runner-fallback.yml` only fires when no runner with those labels exists and
never touches a run already targeting `windows-latest`.

Host access and runner operational details are kept out of the repository in
`runner.env` in the repository root (git-ignored through the existing `*.env`
rule: host, SSH and root login, runner name/version/labels, systemd unit, paths
and commands). Read that file for access; never commit it or paste its values
into issues, logs or commits.

A high-level, owner-facing gap analysis and minimum publishable baseline live
in `docs/PROJECT_STATUS.md`. Owner decisions from 2026-11-16: Velocity + join
authorization is in v1; updates are hosted on GitHub Releases with a backend
redirect/backup (DECISION-007); legal publication is limited to what is legally
required, preferring slightly more (DECISION-008); metadata source is online
fetch + local cache + bundled fallback (DECISION-009); registration is
invite-only by email allowlist with a granular per-user admin permission
system; target ~200 beta users; modpack delivery is mrpack-like with signed,
tamper-checked manifests; beta labels everywhere. Windows CI now uses GitHub-hosted `windows-latest` for both `launcher.yml` and
`backend.yml` (Option A, PROJECT_STATUS §9); the owner will be alerted if the
2000 free minutes/month run out, and can switch to a self-hosted Windows runner
(Option B) at that point. The CTest suite (hwid, settings,
update_manifest, skin_model, backend_contract, settings_store, mod_scanner,
skin_cache, rotating_logger, update_checker, file_integrity, editor_config,
skin_client, download_asset, download_queue, java_detector, game_paths,
game_launcher, editor_settings_widget, login_dialog, main_window,
skin_upload_widget, update_manager) is defined in `launcher/CMakeLists.txt`.
Newer launcher work includes the update manifest parser, skin model, backend
status-code error mapping, a request timeout, and CLI filter/version options.

The Qt6 `MainWindow` is wired into `launcher/main.cpp` and embeds
`SkinPreviewWidget`, whose `skinUploadFinished` signal updates the status bar.
`MainWindow` owns the backend session: it edits and persists the backend URL
and the last username in `launcher.json`, opens `LoginDialog`, calls
`SessionManager::login/restore/logout`, and hands the resulting
`BackendAuthClient` to the skin panel. Tokens stay in the DPAPI-protected
`TokenStorage` (never in `launcher.json`), a valid restored session pushes its
access token into the client, and logout clears it. The remote-backend policy
is HTTPS-only; plain HTTP is accepted just for `localhost`/`127.0.0.1`/`::1`
so the local development backend can be used. `SkinClient` then reaches the
authenticated `/api/v1/skin-files` endpoints. That path was verified end to end
on 2026-11-16 against a locally running Go backend: login returned an access
token, the upload returned a `skin_id`, and the avatar decoded into a real
64x64 `QPixmap`. HTTPS was verified end to end on 2026-11-16: the Qt OpenSSL 3 package
(3.0.16), the Qt `tls` plugin directory and the MinGW C++ runtime are staged
next to the executable by CMake, public certificates validate through the
system trust store, and login/upload/avatar work over `https://` against a
real backend with only the packaged files present. The remaining limitation
in this area is that `GET /api/v1/skin-files/{id}` is readable by any
authenticated account (only delete/activate are owner-scoped).

The Velocity plugin builds against `velocity-api:4.2.0` with JDK 25
(`./gradlew build` produces `build/libs/minecraftserverlauncher-velocity-0.1.0.jar`).
Authorization state lives in `auth/JoinAuthorization` (plain Java, JUnit 5 tested):
an entry is bound to the exact `Player` connection object that passed the check,
is removed in `DisconnectEvent`, and the map is capped at 4096 with a fail-closed
refusal when full, so a later connection under the same UUID starts unauthorized.
Mid-session ban re-check and the single-timeout cleanup are still open from
`docs/tasks/TASK-velocity-plugin-hardening.md`.
Its join-time authorization reads a `minecraftserverlauncher-token` GameProfile
property and sends the joining player's username, which the backend compares
against the token's account (`POST /api/v1/proxy/auth`, `cdf10cb`). That closes
impersonation, but not the channel: the launcher cannot write a GameProfile
property, and the proxy can, so the property proves nothing about the client.
The name comparison resolves case-insensitively only when it maps to exactly one
account, and registration refuses a case-variant duplicate
(`fix/account-identity-collation`), because Minecraft player names are
case-insensitive.
DECISION-010 replaces it with a client mod carrying a single-use join ticket and
moves the check to `LoginEvent`. DECISION-011 records the ordering blocker: the
launcher does not start a game yet, so the transport cannot be verified
end-to-end until the launch path exists. See `docs/TOKEN_TRANSPORT.md`.
DECISION-004 (GPLv3 distribution) and DECISION-005 (metadata source) remain
owner decisions for the Prism-derived launcher work.

## Approved architecture direction

**required Prism core + own launcher core + own backend**

NOT "full Prism Launcher + custom layer". See `docs/DECISIONS.md` DECISION-001.

- launcher foundation: Prism Launcher fork, trimmed to the functionality this project actually needs
- project-specific launcher logic stays in the project's own launcher core layer
- backend: project-owned, Go + SQLite
- Velocity plugin: project-owned
- Geyser / Floodgate / Limbo components: external integrations/dependencies
- first launcher target: Windows 10/11
- first release: one server, but the internal model supports more
- server-side verification is the security boundary
- updater and file integrity are required later

## Repository state

- Git default branch: `master`
- Remote: `origin` — private GitHub repository `Ddking-1/minecraftserverluncher`
- Tracked: governance/state documentation plus the backend under `server/` and
  the launcher core under `launcher/`, all on `master`
- Active task branch: `feat/advanced-admin-panel` — advanced admin moderation
  (ban/kick/mute/warn with duration, reason, scope, account/HWID/IP targets),
  SPA real-backend wiring with `X-Admin-Token`, a11y/UX fixes, and proven
  account/HWID/IP ban-scope isolation (`TestAdminBanScopeIsolation`). The
  proxy returns the stored ban reason/duration and Velocity displays it. See
  `docs/WORK_STATE.md` and `docs/CHANGELOG.md`.
- Untracked by design: `reference/` (DECISION-002) and local tooling state
- Architecture documentation includes `docs/PRISM_MINIMAL_CORE.md` and
  `docs/PRISM_ARCHITECTURE_REVIEW.md` (DECISION-003/004/005). The supporting
  source inventory of the read-only `reference/prism-launcher` tree lives in
  `docs/PRISM_REFERENCE_INVENTORY.md`; it is evidence, not a decision document.
  The two were accidentally stored in one file behind leftover merge-conflict
  markers until 2026-12-06 and were split apart then.
- Backend source exists under `server/` (Go module `minecraftserverluncher/server`)
- Launcher core exists under `launcher/` (C++ / Qt6, builds and tests green **on a Windows machine with the verified Qt 6.6.3 + MSVC or MinGW GCC toolchain**). Latest local verification: 2026-12-06, Qt 6.6.3 `mingw_64` + MinGW g++ + CMake + Ninja, `ctest` 33/33 on branch `fix/launch-command-reconstruction` (31/31 on `master` before it). The CMake configure and Release build are portable, but `ctest` requires the Qt 6.6.3 binaries and platform plugins staged next to the executables (the `stage_qt_runtime` target does this).
- Comprehensive Code Wiki: `docs/CODE_WIKI.md` covers architecture, modules,
  key classes/functions, dependencies, and run instructions.

## Main goals

- custom launcher
- common authentication
- trusted launcher path
- normal Java LimboAuth path
- Bedrock Geyser/Floodgate path
- Velocity gateway
- update system
- integrity
- skins
- web/admin
- lightweight deployment

## Important invariants

- One logical common account system
- Java and Bedrock identities are distinct
- Username alone never grants trust
- Bedrock does not use Java LimboAuth
- Trusted launch authorization must be server-verifiable
- Maximum launcher session lifetime: 30 days
- TPM is optional
- First UI exposes one server
- Internal architecture supports multiple server profiles
- RAM automatic range: 1.5–12 GB
- 512 MB safety reserve
- Protected files are verified
- Updates are atomic and rollback-capable
- Reference repositories are read-only
- Licensing decisions must be documented

## Reference sources

Located in:
reference/

They are research/reference sources, not automatically product code.

## Current implementation status

Backend (Go + SQLite, `server/`, module `minecraftserverluncher/server`) is on
`master`: account model with bcrypt password hashing, server-side session model
with expiry and revocation, device identity mapping, registration/login/
refresh/logout/logout-all, account profile/password/session management,
HWID ban administration, rate limiting, middleware (request logging, panic
recovery, security headers), `/healthz` + `/readyz`, and hardened HTTP server
timeouts with graceful shutdown. As of 2026-10-10, `server/skins` builds,
vets and tests clean (`ExtractAvatarHead` merged-line compile error fixed on
branch `fix/skins-processor-linebreak`), but `go build ./...` still fails in
`server/api`: `handlers.go` references `rateLimiter`, `newRateLimiter` and
`Server.limit`, which are defined nowhere (`ratelimit.go` exports
`RateLimiter`/`NewRateLimiter`/`HandlerMiddleware`). See `docs/WORK_STATE.md`.
Further reading: `docs/API.md`, `docs/SECURITY_REVIEW.md` and `server/README.md`.

Launcher core (`launcher/`, C++/Qt6) is on `master`: `launcher/core`
(BaseInstance, InstanceList, InstancePersistence, SkinModel, SkinCache,
SettingsStore, RotatingFileLogger, FileIntegrity, Version), `launcher/minecraft`
(MinecraftInstance, PackProfile, ModScanner), `launcher/auth`
(BackendAuthClient with a 15s timeout and status-code error mapping,
TokenStorage using Windows DPAPI with no plaintext fallback, SessionManager), `launcher/launch`
(LaunchTask/LaunchStep framework), `launcher/updates` (UpdateManifest parser,
UpdateChecker), `launcher/game` (JavaDetector, MinecraftLauncher) and
`launcher/core/FriendlyError`, the single source of plain-language Hungarian
error messages: every user-facing failure goes through
`FriendlyError::explain`, and the build passes `/utf-8` on MSVC because all UI
strings are UTF-8 Hungarian (without it the text is garbled on a machine whose
ANSI codepage is not UTF-8). Coverage is complete on the GUI side as well:
news loading, skin upload/preview, login/logout, session restore, settings
persistence and the crash-log viewer all pass their raw error strings through
`explain` and log the technical wording with `qWarning`, so the player only
ever sees Hungarian text plus a concrete action (the generic fallback no
longer echoes the raw snippet). CMake configure and `cmake --build ... --config
Release` succeed with Qt 6.6.3 under both MinGW GCC 13.1 and MSVC (2022, and
MSVC 14.52 + CMake 3.30.5 + Ninja re-verified 2026-11-17 with the full CTest
suite green),
including the `/W4 /WX` gate on the MSVC launcher target. The library and
asset steps (`ResolveLibraries`, `ResolveAssets`) download from the instance
`version.json` metadata (DECISION-005: the self-hosted backend is the metadata
source) and SHA-1 verify every file before an atomic write; any
metadata/path/hash mismatch fails the launch instead of proceeding. The CI workflow
(`.github/workflows/launcher.yml`) runs on the self-hosted Windows runner
(labels `self-hosted, windows, x64, launcher`) when one is available and on
GitHub-hosted `windows-latest` otherwise: `runner-fallback.yml` re-dispatches a
run that stays queued (`runner: hosted`) and the job skips `install-qt-action`
when the `QT_PREFIX` repository variable points at a local Qt; the artifact deploy step
locates the toolset with `vswhere` and runs
`windeployqt --compiler-runtime` inside `vcvars64` (without that the uploaded
launcher lacked the MSVC runtime), and the actions are on their Node 24
releases (`checkout` v5, `upload-artifact` v6, `setup-java` v5); a failing install now fails
the job instead of skipping Configure/Build/Test.

The Velocity plugin builds against `velocity-api:4.2.0` with JDK 25
(`./gradlew build` produces `build/libs/minecraftserverlauncher-velocity-0.1.0.jar`).
Authorization state lives in `auth/JoinAuthorization` (plain Java, JUnit 5 tested):
an entry is bound to the exact `Player` connection object that passed the check,
is removed in `DisconnectEvent`, and the map is capped at 4096 with a fail-closed
refusal when full, so a later connection under the same UUID starts unauthorized.
Mid-session ban re-check and the single-timeout cleanup are still open from
`docs/tasks/TASK-velocity-plugin-hardening.md`.
Its join-time authorization reads a `minecraftserverlauncher-token` GameProfile
property and sends the joining player's username, which the backend compares
against the token's account (`POST /api/v1/proxy/auth`, `cdf10cb`). That closes
impersonation, but not the channel: the launcher cannot write a GameProfile
property, and the proxy can, so the property proves nothing about the client.
DECISION-010 replaces it with a client mod carrying a single-use join ticket and
moves the check to `LoginEvent`. DECISION-011 records the ordering blocker: the
launcher does not start a game yet, so the transport cannot be verified
end-to-end until the launch path exists. See `docs/TOKEN_TRANSPORT.md`.
DECISION-004 (GPLv3 distribution) and DECISION-005 (metadata source) remain
owner decisions for the Prism-derived launcher work.

## Handoff rule

This file must always describe the current real repository state.

Never claim functionality that does not exist.

Batch update (2026-11-16): Velocity proxy auth (N15-N20) enforces backend
authorization synchronously on PostLogin plus a ServerPreConnectEvent guard;
Gradle build green. Invite-only beta registration via invite_allowlist
(403 "nem beta tester" when configured); Minecraft-level ban distinct from
system/HWID bans; granular admin API for roles/permissions/invites. Runnable
launcher build: build-local/Release/MinecraftLauncher.exe (MSVC Release,
windeployqt-deployed, starts under offscreen).

Batch (2026-11-16): anti-bot hardening (honeypot + per-username limiter +
sanitized X-Request-Id), account/skin approval workflows, launcher CI artifact
(windeployqt + upload-artifact), security audit doc. linux-ci green.

Batch (2026-11-16): tripwire anomaly tracking (DB + admin endpoint + recording
in honeypot/invalid-creds), per-user RBAC admin auth (adminAuthorized now
accepts bearer with admin permission/role; admin role+permission seeded),
admin web UI rewired to real bearer-token endpoints, security audit follow-up.
linux-ci green.

Batch (2026-11-16): Cloudflare Turnstile CAPTCHA (config-gated, dev mode when
unset), admin dashboard HTML (web/static/admin.html), skin-manager rewired with
Turnstile widget. linux-ci green.

Batch (2026-11-16b): security audit pass 2 — XSS-safe admin UI, PNG
decompression-bomb guard, CSP header, .gitignore secret/build artifacts,
docs/SECURITY.md, docs/BACKLOG.md (feature candidates pending approval).
linux-ci green.

Batch (rev3 build): S1 fail-closed approval/invite gates, S2 HWID device_id requirement (config-gated), S3 webhook cleanup (dead branch removed, oversized body 413), S4 image dimension guard in SniffImage, S8 feature flags + GET /api/v1/capabilities endpoint. linux-ci pending.

Audit (2026-11-17): API/DB/auth audit completed; no test bypasses, no leaked keys, no IDOR beyond intended public skins/admin scope. See SECURITY_AUDIT.md.

Batch (2026-11-17): launcher GUI features F2/F3/F5/F6/F7/F10 implemented and verified.
- F2 crash popup posts to /api/v1/crash-reports (bearer when session available).
- F3 modpack import extracts zip via Expand-Archive.
- F5 RAM slider persists global settings and overrides instance memory at launch.
- F6 offline mode persisted; affects session restore/login/auth UI.
- F7 crash log viewer opens and displays a log file.
- F10 news panel fetches and displays /api/v1/news.
- launcher CI (build + ctest) SUCCESS; backend CI SUCCESS.

- Adversarial hardening pass on F2/F3/F5/F6/F7/F10: input validation, timeouts,
  reentrancy guards, payload caps, zip pre-checks, memory clamping, and
  crash-report log sanitization on the backend.

- Memory UX: `core/SystemMemory` reports installed RAM and the allowed heap
  (installed - 2 GB). The GUI shows it as a one-line statistic and clamps any
  over-limit value with a plain-language message; the launch step refuses an
  impossible heap instead of letting the JVM fail opaquely.

- Game exit diagnostics: `core/GameExitDiagnostics` classifies a dead game
  process from its output tail and exit code; only genuine memory exhaustion
  gets the numbered Hungarian message, everything else keeps the generic exit
  log line. `LaunchTask::failed()` may follow `succeeded()` for a game that died
  after starting.

- User-facing errors: `core/FriendlyError::explain` converts technical
  launch/download errors to plain Hungarian; `LaunchTask` logs the raw reason
  and emits the friendly text.

- Cleanup: removed unused SplashScreen component (no references); build/tests unaffected.

- Advanced admin panel: ban records (account/hwid/ip) with duration, reason and
  scope (mc/platform/both); login IP tracking; platform bans block login,
  MC bans block proxy joins. New admin endpoints and updated admin UI.

- Admin hardening: validated bans, ban list/delete, proxy MC-scope HWID/IP enforcement,
  user status fields, auth fixes, improved admin UI.

- Advanced moderation: kick, mute, warn and unmute endpoints now mirror advanced ban controls.

## 2026-11-20 - SPA admin advanced actions
- Ported advanced ban/kick/mute/warn modal into SPA admin view.

## 2026-11-21 update
Real backend admin endpoints now cover role management, skin approval, password reset, and immutable audit history. SPA admin view enables these in real mode. Alpha v2 test harness added with web/launcher selector and 2GB-optimized MC server.

## 2026-11-21 - Graphical admin panel test + checklist
Graphical end-to-end testing performed on the real backend (http://127.0.0.1:8080, admin token local-dev-admin-token): ban/unban, kick, mute/unmute, warn, password reset, role change, audit log. Results documented in docs/ADMIN_PANEL_TEST_CHECKLIST.md. Commit 63e168f on feat/advanced-admin-panel.

## 2026-11-21 - Advanced admin panel tests completed (feat/advanced-admin-panel)

Remaining admin panel end-to-end tests completed on the real backend (http://127.0.0.1:8080, admin token local-dev-admin-token, DB server/auth.db). Account deletion verified on a throwaway account (DELETE 200, removed from list, relogin 401). Invalid admin token banner verified (unauthorized, zeroed KPIs). Skin approve and reject both verified; pending list now excludes already-reviewed rejected skins (ListPendingSkinFiles filters reviewer=''). Unmute click verified (mute→unmute, audit entry). Search filtering verified by username and id. Backend audit entries added for unmute, unban, skin approve/reject, account deletion, role assign/revoke. Checks: go build ./..., go vet ./..., go test ./web/ ./api/, node --check pass.

## 2026-11-21 - Admin panel UI uniformity fix (feat/advanced-admin-panel)

Status: In progress (committed (7706d30)). go build ./..., go vet ./..., go test ./web/ ./api/, node --check all pass.

Problem: advanced admin modal used `.form-row` which had no CSS; `.modal` had no max-height/overflow; cookie consent had no styles; admin KPI/grid used fixed columns that did not adapt to display size, causing overlap/uneven layout.

Fix (CSS only, no JS/Go changes):
- components.css: robust, scrollable, responsive `.modal`/`.modal-backdrop`; added `.form-row` styling (grid, inputs, focus, checkbox targets); added cookie-consent fixed card styles.
- pages.css: `.admin-kpis` and `.admin-grid` changed from fixed columns to `repeat(auto-fit, minmax(...))` for dynamic responsiveness across resolutions and popups.

Branch: feat/advanced-admin-panel. Embedded static requires Go rebuild + server restart (done locally).

## 2026-11-21 - Overflow fix refinement

Refined the large-number overflow fix on `feat/advanced-admin-panel`: `formatNumber` now inserts a ZWS after NBSP thousands separators, player detail balance uses it, `.kpi-card strong` gained wrap rules, and `.detail-showcase` stacks below 980 px. Verified at 1026x921 and 1324x931. Checks: go build/vet, go test ./web/, node --check pass.

## 2026-12-06 - Real native extraction (fix/native-extraction)

`ExtractNatives` now unpacks the game's native libraries instead of only creating
the directory, so `-Djava.library.path` points at real DLLs and LWJGL can load
them.

- `launch/NativePlatform.{h,cpp}`: `classifyNativesPath()` maps a library path to
  `Windows`, `WindowsArm64`, `Linux`, `MacOS` or `Other` from the standard
  `-natives-*` suffixes; arm64 is matched before x64. It reads the **file name
  only** (`/` and `\` both count as separators), because a directory segment
  containing a classifier token must not decide the platform of the file inside
  it. `hostNativePlatform()` and `hostNativeFileSuffix()` (`.dll` / `.so` /
  `.dylib`) describe the build host.
- `launch/PathGuards.{h,cpp}`: the former `ResolveLibraries.cpp` anonymous-namespace
  guards `isSafeRelativePath()` and `pathInside()` moved here unchanged. They are
  the single implementation; do not add a second predicate for a new caller.
- `ResolveLibraries` honours `"natives": true` on a library entry and exposes
  `nativeJars()`: jars that were resolved, exist, and classify to this host.
  Download and SHA-1 verification stay exclusively there.
- `ExtractNatives(LaunchTask*, MinecraftInstance*, ResolveLibraries* = nullptr)`
  cleans the natives directory first (only after confirming it is `nativesDir()`
  under the instance root, and only files with the host native extension), then
  extracts each jar. An unsafe entry name or an entry over 64 MiB fails the
  launch; an entry with a non-native extension is logged and skipped.
- Qt 6.6 has no public zip API: `QZipReader`/`QZipWriter` come from
  `Qt6::CorePrivate`, linked `PRIVATE` on `launcher_minecraft` and the GUI
  executable, with the private includes confined to `.cpp` files. No third-party
  zip dependency exists and none should be added.
- Testing hazard: both `QZipWriter` and `QZipReader` normalise `..` away, so a
  traversal test must write a raw stored zip. The name that survives both is
  `a/../../evil.dll`; see `launcher/tests/test_extract_natives.cpp`.
- Suite: 34/34 (`ctest --test-dir build-sync`), was 33/33.

Still open: nothing was executed on a real macOS or Windows-arm64 host, and the
GUI does not show extraction progress.

## 2026-12-06 - Admin permissions enforced server-side (fix/admin-permission-enforcement)

The admin permission model is now real. `RequirePermission` used to be defined
and never used; every `/api/admin/*` route sat behind one binary gate, so any
admin credential could do anything. Now:

- `server/api/admin_routes.go` is the single route -> permission table. Each
  route names the permission it needs; `mountAdminRoutes` mounts it behind
  `requireAdminPermission` and panics on an empty permission or a duplicate.
  There is no per-handler admin check left to forget.
- `server/api/rbac.go` defines the ten permission constants (identical to
  `server/web/static/assets/js/core/permissions.js`), the `adminPrincipal`
  context value, and `requireAdminPermission`.
- The outer gate is `adminAuthMiddleware`: shared `X-Admin-Token` OR a bearer
  account holding `admin.access`. A user admin then needs the route permission;
  a denial is `403` with `code=permission_denied` and the permission name.
- The shared token is a superuser and is not permission-checked (DECISION-012).
  `adminAuthorized` remains only for `/api/v1/proxy/auth`.
- The database seeds the ten real permissions instead of the single `admin`
  one; the seeded roles match the UI exactly: `owner` holds all ten, `admin`
  holds eight (no `accounts.delete`, no `server.manage`), `moderator` and
  `support` hold the documented subsets. Seeding is idempotent and unlinks the
  legacy `admin` grant.

Not done: the admin UI still derives the displayed role client-side; that is
presentation, and the backend now re-checks every action.

## Launcher GUI foundation + backend preparation (feat/launcher-gui-foundation, 2026-12-08)

The redesigned launcher GUI has started, per `docs/LAUNCHER_GUI_DESIGN.md` and
DECISION-014. Q1-Q5 are answered: Qt 6 stays, the backend stores an optional
e-mail and display name, the server list/theme is data from
`GET /api/v1/launcher/config`, the launcher enforces the 3-16 username rule and
the settings button belongs bottom-right.

New, tested building blocks in `launcher/gui/`:
- `Theme` holds the exact dark/light tokens of chapter 6 and generates the
  stylesheet from them, so the two themes cannot drift. `contrastRatio` is the
  same measurement the tests pin (every text pair is >= 4.5:1).
- `WindowGeometry` is pure geometry for 5.4/5.5: 1024x576 first open, 90% shrink
  on small work areas, 480x300 minimum, and restore clamping that keeps a
  160x48 strip visible on the nearest monitor.
- `AuthView` is the 7.1 card: one form at a time, username-or-e-mail, eye
  toggles, five-criteria local password meter, per-field errors, e-mail and
  throwaway-address rejection. It performs no network calls; it emits
  `loginRequested`/`registerRequested`.
- `ServerConfig` re-validates the config payload client-side (https-only,
  unknown fields ignored, minimum-launcher-version rule).

Backend: `accounts.email` and `accounts.display_name` are added through the
existing idempotent migration; registration validates them, refuses disposable
domains and duplicate e-mails; login resolves an identifier containing `@` as
an e-mail; `/api/v1/account/me` returns both plus an `admin` presentation flag.

**Current state (2026-12-10):** the GUI redesign is live (frameless title bar,
hub, settings overlay, 3D skin stage, skin editor, real `LaunchTask` pipeline).
On top of it, the **per-server instance milestone** is in place: one game
instance per server id, provisioned from Mojang piston-meta + meta.fabricmc.net
metadata (`minecraft/VersionManifestBuilder`), with jar content fingerprints
(`minecraft/JarFingerprint`), an integrity snapshot builder
(`minecraft/IntegritySnapshot`), `minecraft/InstanceProvisioner`,
`core/ServerInstance`, and `LauncherWindow` gating Play on the active server's
prepared instance. The design, source chain, descriptor schema and threat model
are in `docs/INSTANCE_PROVISIONING.md` (DECISION-022).

Backend: `GET /api/v1/launcher/servers/{id}/instance` serves an HMAC-signed
desired state (separate `AUTH_INSTANCE_SIGNING_KEY`, files under
`AUTH_INSTANCE_CONFIG_DIR`, only servers in the public config);
`POST /api/v1/integrity/report` stores a snapshot only when the digest changes
and records tripwires, with a per-account budget (30 s floor, 40 per 10 min) so
100 players cost ~3 req/s.

Checks as of this state: `go build ./...`, `go vet ./...`, `go test ./...` green
in `server`; launcher CTest 39/39, including `test_instance_provisioning`
(11 cases). Note the moc pitfall: JSON raw strings before the `Q_OBJECT` class
make moc emit nothing, so fixtures live in `instance_provisioning_fixtures.h`.

Not implemented yet: Java auto-provisioning (Adoptium, phase 5) and the in-game
Fabric integrity reporter (phase 3, needs a real client and proxy). Jar checks
are tripwires, not a wall against ghost clients or OS-level automation.

**Local development backend (dev-only):** `tools/dev-backend/server.mjs` is a
Node built-ins-only mock of the launcher HTTP contract (auth, account, launcher
config, news, skins, crash reports, the instance descriptor and the integrity
report), bound to `127.0.0.1:8787`. It is not product code and the launcher has
no auth bypass; the mock is the authority that accepts the login. Seeded
account: `teszt` / `Teszt1234` (override with `DEV_BACKEND_SEED_*`). The
instance descriptor is signed with a fixed dev-only key
(`DEV_BACKEND_INSTANCE_SIGNING_KEY`). State is in-memory and resets on restart.
See `tools/dev-backend/README.md`.

**Procedural backdrop Go port (2026-12-23):** `launcher/backdrop-runtime/` (module `backdropruntime`) contains the Go port of the long `dynamic-long` scenes. s01 (Havas allomas) is complete: 480x270 logical canvas art + 18 layers, per-loop randomised timeline (T 180-195 s, anchored event timings, fresh snow/flock/star layout), `Scene`/`Backdrop` runtime with loop rollover and nearest-neighbour cover/stretch scaling. `cmd/backdrop` renders stills (`-scene 1 -theme light|dark -t 20 -w 960 -h 540 -out x.png`) and serves a live MJPEG preview (`-serve 127.0.0.1:8722`). The logical canvas adapts to the window aspect ratio (`LayoutFor`: 480x270 core centred, scene extended around it; `Backdrop.Resize` rebuilds with the same seed and playhead), and the live `/frames` + `/api/size` preview reflows on resize without restarting the loop or cropping/stretching/repeating. Loops vary per cycle: the train is rare (stopping train + boarding stories ~45%, express-only ~20%, quiet ~35%; at most one train per loop) with small per-cycle randomness in snow, clouds, flocks, shooting star and timings; the preview opens with a random seed. Foreground pines are a top `foreground` layer drawn above all actor/train layers (below weather), so the train, passengers and station master pass behind them. Fence birds sit behind the platform actors (layer right after `house`), and the snowball fight draws rimmed snowballs with trails, visible hit puffs and a shoulder-attached throwing arm. s02-s10 and the cgo DLL + Qt `HubBackdrop` wiring remain. See `launcher/backdrop-runtime/README.md`.

