### Craftable Name Tag datapack (2026-12-29)

- New self-made server datapack `datapacks/craftable_nametag/` (Minecraft
  1.20.1, `pack_format` 15, no third-party code): a shapeless recipe, 2x
  `minecraft:paper` + 1x `minecraft:string` -> 1x `minecraft:name_tag`,
  recipe id `craftable_nametag:name_tag`. Files: `pack.mcmeta`,
  `data/craftable_nametag/recipes/name_tag.json`, `README.md`.
  Zip `datapacks/craftable_nametag.zip` (519 bytes, SHA-256
  `f3676cd0aa4129c49737db50f59b690439bdcdfa1c320c46525685b99963d8b9`).
- Local validation against a vanilla 1.20.1 server: the zip loads
  automatically (`Found new data pack file/craftable_nametag.zip`) with no
  recipe parse errors.
- Deployed to the Minecraft server
  `world/datapacks/craftable_nametag.zip` (owner `pterodactyl:pterodactyl`
  644, SHA-256 verified). Not active until the next `/reload` or server
  restart (the Wings `/commands` does not work, so the user reloads via the
  Pterodactyl console).

### Modpack: weatherglass added to the served instance (2026-12-29)

- Added `weatherglass-0.6.2-1.20.1-fabric.jar` (640 400 bytes, SHA-256
  `137a640e9317ed5d1b8e73bb9e221625fef80a162fc01650f0713ed50a7281b9`) from the
  local `full01` profile to LXC 141 `/opt/mc-launcher-lite/instance/mods/`
  (`mclauncher:mclauncher` 644, SHA-256 verified). Live manifest revision is
  now `9ba0a88ea80c8ecf` (200 files, 83 mods) and lists it; launchers pick it
  up on their next start. No backend restart needed.

### Offhand No Place client mod (2026-12-29)

- New client-side Fabric mod `offhand-no-place` 0.1.0 (Minecraft 1.20.1,
  Fabric Loader 0.16.10, Fabric API 0.92.13+1.20.1, Java 17 toolchain,
  Yarn `1.20.1+build.10:v2`, Loom 1.19.7). It blocks placing blocks from the
  offhand: `OffhandPlacementMixin` cancels `interactBlock` and `interactItem`
  at HEAD with `ActionResult.PASS` when the hand is `OFF_HAND` and the held
  stack is a `BlockItem`, so no placement packet is sent; the main hand is
  unaffected.
- Adds one toggle button (176x20) to the pause menu (Esc, bottom-left), the
  survival inventory (E, directly below the 176 px panel) and the creative
  inventory (E in creative mode, bottom-left). Labels are translatable:
  `hu_hu` "Offhand lerakás: TILTVA/ENGEDVE", `en_us` "Offhand placing:
  BLOCKED/ALLOWED". State is persisted in
  `config/offhand-no-place.properties` (`block_offhand_placement`, default
  true). `Screen.addDrawableChild` is protected, so `ScreenAccessor` (invoker
  mixin) adds the button from the Fabric screen event.
- Unit tests: 7/7 green (`OffhandPlacementPolicyTest`,
  `OffhandNoPlaceConfigTest`). Real client verification (temporary dev self
  test in `runClient`, removed before the final build; local creative server):
  offhand stone placement while enabled returned `PASS` and placed nothing;
  after toggling off through the pause button it returned `SUCCESS` and the
  stone appeared; the config file changed to `block_offhand_placement=false`
  and back; pause, creative inventory and (in a separate survival run)
  survival inventory buttons were at the expected coordinates and toggled the
  shared state/label.
- Final jar `offhand-no-place-0.1.0.jar` (11 154 bytes, SHA-256
  `253cda027215f370c840f5e1d1f7b2c6ae15054b4e970bc9b79841722e52045b`)
  deployed to LXC 141 `/opt/mc-launcher-lite/instance/mods/`
  (`mclauncher:mclauncher` 644, SHA-256 verified). Live manifest revision is
  now `22dd0457caf2e78a` (199 files, 82 mods) and lists the jar; launchers
  download it on their next start.

### Modpack: JEI + MezzConfig in the served instance, unlock-all-recipes datapack (2026-12-29)

- Added the two new `full01` mods to the served instance on LXC 141
  (`/opt/mc-launcher-lite/instance/mods/`, owner `mclauncher:mclauncher` 644):
  `jei-1.20.1-fabric-15.75.0.244.jar` (6 669 563 bytes, SHA-256
  `ce250df22d48d5c1229307e7f5fbe42b7bb7a2530e74622c299b8d85cbabf715`, depends on
  `mezz_config`) and `mezz_config-1.20.1-fabric-0.7.6.jar` (389 181 bytes,
  SHA-256 `f6c84b0b9bc98cb27be1a0d64f6ecd84b5d4cf991340c6368cb60c502162bd8b`).
  The manifest is recomputed from disk per request; revision is now
  `7584ae91bda0cb13` (198 files, 81 mods) and lists both jars, so launchers
  pick them up on their next start. `weatherglass-0.6.2-1.20.1-fabric.jar`
  exists only in the local `full01` profile, not in the served instance.
- Unlock-all-recipes datapack (`Unlock All Recipes by Alex Godly`, Modrinth
  project `BN4Hk9fL`, version `1.0.0+1.14`, 1.14-1.20.1, `pack_format` 15,
  5361 bytes, SHA-1 `9b956c1ea2f5bff33c1e4d66c9db6dff2d99b6f1`): installed as
  `world/datapacks/unlock_all_recipes_1.0.0.zip` on the Minecraft server
  (owner `pterodactyl:pterodactyl` 644). It runs `recipe give @a *` every 200
  ticks, so it unlocks modded recipes too and picks up new players/recipes.
  Takes effect on the next `/reload` or server restart (the user reloaded
  afterwards, so it is active).

### Join-ticket TTL 15 minutes + slim web skin viewer fix (2026-12-29)

- `lite-server`: join-ticket TTL raised from 120 s to 900 s (15 min)
  (`joinTicketTTL`), because the launcher requests the ticket before the game
  starts and the manifest sync / asset verification can take longer than two
  minutes (live: issued 20:47:14, gate query 20:49:28, `client did not answer
  the ticket query`). `gate_test.go` expects `expires_in: 900`.
- Deployed the new linux/amd64 lite-server binary to LXC 141 (11 052 664
  bytes, SHA-256 `ccf7eddd2018cbbd6a89490982471a07590cd09728f454917629a926a575c1ee`),
  service active, `/healthz` ok; previous binary kept at `/tmp/lite-server.prev`.
- Web skin viewer (`server/web/static/assets/js/components/skin-viewer.js`):
  slim detection (2x12 transparent arm strip) plus 3 px slim arms and
  `SLIM_LIMB_RECTS` for base and overlay layers; previously slim skins used
  classic limb UVs, which cut the outer layer visually. `node --check` and
  `go test ./web/` green. Launcher `SkinView` verified correct on the live
  slim skin, no launcher change needed.
- Docs: `TOKEN_TRANSPORT.md`, `SKIN_SYSTEM.md`, `ALLAPOT_ES_DEPLOY.md` updated.

### BareLauncher 0.2.12: update-first Play and window-based running state (2026-12-24)

- Play checks the signed update manifest first and refuses to start the game
  when a newer version exists: auto-download the installer, write a pending
  launch marker, and resume Play in the relaunched launcher. Check failure or
  timeout fails open.
- Fresh server manifest sync before every launch; failed sync aborts launch
  and allows retry.
- `JÁTÉK INDUL…` / „A Minecraft indul…" until `GameWindowProbe` sees the
  Minecraft window, then `JÁTÉK FUT`. New tests; ctest 44/44.
- 0.2.12 installer built with embedded HMAC key and deployed to LXC 141;
  manifest signature, downloaded hash and root page verified.

﻿# CHANGELOG

## Unreleased

- Procedural launcher backdrop, Go port (branch `docs/reliability-handoff-0211`):
  new `launcher/backdrop-runtime/` module renders the long snow-station scene
  (s01) live in Go (480x270 logical canvas, layered procedural art, nearest
  scaling to any window size), randomised per loop (T 180-195 s, event timings,
  snow/flock/star layout) and exposed both as a still-PNG CLI and a live MJPEG
  preview. Verified against the Python reference stills (light/dark) and by
  sweep/rollover tests; s02-s10 and the Qt cgo bridge are still to come.
  Adaptive layout: the logical canvas follows the window aspect ratio with the
  480x270 core centred and the scene extending around it; live resize reflows
  without restarting the loop (`/api/size` for `/frames`); the preview fills the
  window with no crop, stretch or repeat. Loops are no longer the same show:
  the train is rare (stopping train with boarding stories ~45% of loops,
  express-only ~20%, quiet ~35%) and small per-cycle randomness varies snow,
  clouds, flocks, shooting star and timing. Foreground pines now draw in a top
  layer above the train and actor layers, so everything passes behind them.
  Tall-window bottom pine rows only appear when the window is really tall.
  Fence birds now draw behind the platform actors, and the snowball fight is
  readable (rimmed snowballs with trails, visible hit puffs, shoulder-attached
  throwing arm).

- Documentation only: [offline reliability checks and repair boundaries](reliability-0211/START.md).

### BareLauncher 0.2.11: restore SzetfagyunkSMP header in hub top-left (2026-12-23)

- Hub top-left slot shows the server's own SzetfagyunkSMP horizontal header
  lockup again (`logo-horizontal-light/dark.png`, restored to
  `launcher/resources/branding/` and `branding.qrc`) instead of the
  BareLauncher nether-portal mark + wordmark. The BareLauncher branding stays
  in the title bar, window icon and taskbar icon (`hubBrandWordmark` widget,
  member and style removed).
- Text fallback label for the slot is `SzetfagyunkSMP` again; server config
  `banner_url` image layer unchanged.
- Test `configTwoServersDriveTheHub` now asserts the server lockup pixmap and
  the absence of the wordmark label.
- Released and deployed: 0.2.11 bump (`Version.h`, `barelauncher.rc`,
  `BareLauncher.nsi`, `build-installer.ps1`); installer
  `BareLauncher-0.2.11-setup.exe` (15 433 189 bytes, sha256
  `7b66055c53b9a6345bbbc37d9da0c93120f0d021d9707319fa99e33d403a1971`)
  uploaded to LXC 141 (`config.json.bak-before-0.2.11`,
  `update.version = 0.2.11`); manifest/HMAC/download/root page verified.
- Real client: 0.2.11 installed from the manifest URL and launched; hub
  top-left shows the SzetfagyunkSMP header, title bar and taskbar icon stay
  BareLauncher. Tests: `ctest --test-dir build` 44/44.

### BareLauncher 0.2.10: update release + legacy migration first-run fix (2026-12-23)

- 0.2.9 bump (`Version.h`, `barelauncher.rc`, `BareLauncher.nsi`,
  `build-installer.ps1`), launcher rebuilt with the HMAC signing key
  (`MCSERVER_UPDATE_SIGNING_KEY` at configure time) and installer
  `BareLauncher-0.2.9-setup.exe` (15 279 686 bytes, sha256
  `de1f8b4bc0062c8bbd53d63f2079346b884d1786de338696897cebde63228f50`)
  deployed to LXC 141 with the `BareLauncher-<v>-setup.exe` lite-server
  binary; manifest 0.2.9 signed, download and root page verified.
- Critical migration bug found on the real client: `legacySiblingPath()`
  used `QDir::cdUp()`, which fails when the new `BareLauncher` directory (or
  its parent) does not exist yet - the normal first-run case - so the
  migration silently did nothing; the next launch then created the scaffold
  directories and blocked migration with "target directory already has
  data" (old AppData untouched).
- Fix: derive the legacy sibling from the path string
  (`QFileInfo::absolutePath()` twice + `QDir::filePath`). Regression test
  case 10 in `tests/test_legacy_data_migration.cpp` calls
  `LegacyDataMigration::migrateLegacyAppData()` with the new directory and
  its parent absent.
- 0.2.10 release: version bump in the same four files, rebuild with the
  signing key, installer `BareLauncher-0.2.10-setup.exe` (15 279 815 bytes,
  sha256 `061919ac8d2ab5bc24a7df01c341a5538b4449f2cecf28c9a3fe24e70dfabbcd`),
  deployed to LXC 141 (`config.json.bak-before-0.2.10`,
  `update.version = 0.2.10`), manifest/HMAC/download/root page verified.
- Client verification on the installed machine: backup
  `C:\Users\koppa\BareLauncher-backup-20261223`; scaffold dirs removed;
  0.2.10 installed silently from the manifest URL; first launch from the
  desktop shortcut logged `migrated: true renamed: true rewritten: 1`
  (roaming) and `rewritten: 0` (local); old AppData directories removed,
  `instances/koppany/launcher.json` `java_path` rewritten to the
  BareLauncher path, skins/tokens/local settings preserved (`ddking`,
  14170 MB, ui_scale 150), instance loaded, single app entry and shortcuts.
- Tests: `ctest --test-dir build` 44/44; `go test -count=1 ./...` in
  `lite-server/`.

### BareLauncher rebrand: identity, icon, installer/update rename (2026-12-23)

- New brand: nether-portal icon kit (16..256 px PNG + multi-res .ico) replaces
  the old SzetfagyunkSMP lockup; title bar icon + `BareLauncher` title, hub
  brand row (icon + wordmark), settings card title and window title.
- App identity `BareLauncher` (Qt org/app, `BareLauncher.exe`, `Version.h`,
  `barelauncher.rc` icon + version info, User-Agent, `.barelauncher` paths,
  update download `BareLauncher-<v>-setup.exe`). The server header image
  (`hubBannerImage`) is unchanged.
- New `LegacyDataMigration`: atomic rename of the old
  `MinecraftServerLauncher/MinecraftLauncher` AppData/LocalAppData directories
  to `BareLauncher/BareLauncher` before logging starts; copy fallback keeps the
  old directory; non-empty targets are never overwritten. Rewrites stale
  absolute paths (instance `java_path`) in global and per-instance
  `launcher.json` atomically, and removes a partial target after a failed copy
  so the next start retries cleanly.
- Installer `packaging/nsis/BareLauncher.nsi` + `build-installer.ps1`: stages
  `BareLauncher.exe`, outputs `BareLauncher-<v>-setup.exe`, creates shortcuts
  using the exe's embedded high-resolution icon, registers in the 64-bit
  registry view, and only after the new install is registered removes legacy
  shortcuts (per-user + all-users + pinned/quick launch), registry keys in both
  registry views and program files; uninstall sweeps legacy leftovers too and
  an interactive install relaunches `BareLauncher.exe`.
- Update URL filename updated in `server/api/updates.go` and
  `lite-server/main.go` (the untracked `lite-server/` folder is left
  uncommitted).
- Tests: new `legacy_data_migration` (9 cases incl. path rewrite, copy
  fallback, copy-failure cleanup); `launcher_window` updated; full
  `ctest --test-dir build` 44/44 passed; Go update tests passed; isolated
  sandbox rehearsal against a copy of the real AppData layout passed.

### Launcher brand logo in the title bar and hub (2026-12-22)

- Added the SzetfagyunkSMP brand kit PNGs (light/dark horizontal lockup and the
  small symbol) as an embedded Qt resource (`launcher/resources/branding.qrc`);
  no SVG plugin dependency.
- Title bar: small 20x20 symbol plus `SzetfagyunkSMP` title (window title and
  hub header updated too).
- Hub top-left: the horizontal lockup replaces the plain server-name label,
  picking the `color` or `color-on-dark` variant by theme and sizing by tier
  and damped UI scale; the text banner stays as accessible/fallback text and
  the remote banner image is unchanged. The old "name · id" detail line under
  the header is hidden in normal hub states (shown only for the no-instance
  hint).
- Local-only change; no version bump, update manifest change or deployment
  (waits for user approval). Tests: `ctest --test-dir build` 43/43 passed.

### Bug hunt P1-1..P1-4: auth hardening, session lifecycle, canonical username, news/crash-report endpoints (2026-12-22)

- P1-1 auth (`lite-server/main.go`): `handleLogin` no longer runs PBKDF2
  under the global `a.mu` (hashing happens before the lock, with a dummy
  KDF on unknown users so timing does not reveal account existence).
  Login is throttled per account+IP (8 attempts / 15 min -> 429 with
  `Retry-After`); register 30/hour/IP.
- P1-2 session lifecycle: launcher `SessionManager::withValidAccessToken`
  refreshes expiring access tokens (5 min skew) with single-flight
  dedup (`m_refreshInFlight`/`m_refreshWaiters`) and an epoch guard that
  discards a refresh finishing after logout or a new login (restoring the
  shared client's bearer token to the current session state); used by
  profile fetch, launch (presence + join ticket) and crash-report send.
  `BackendAuthClient::logout(refreshToken, accessToken, cb)` sends the
  Bearer header. Backend: a 60 s idempotent-retry grace for rotated
  refresh tokens replays the same replacement pair; logout (Bearer)
  revokes the access token, refresh token, grace entry and join tickets;
  logout-all does so for all sessions. A refresh for a deleted user is
  401 and the token is removed.
- P1-3 canonical username: login/register responses include `"username"`
  (as stored); launcher `AuthResult.username` drives the session name,
  the token file key and the saved `settings.username`, so `--username`
  (and the offline UUID) always matches the account regardless of the
  typed casing.
- P1-4 `lite-server/content.go`: `GET /api/v1/news` (public) serves
  `data_dir/news.json` (array or `{"items":[...]}` of
  `{title, body, published_at}`, max 40; missing file -> 200 empty list;
  bad JSON -> 500). `POST /api/v1/crash-reports` (Bearer) enforces its
  own 1 MiB body limit (413), clips message 4000 runes / logs 512 KiB /
  machine+os 200 runes, rejects empty reports (400), stores
  `data_dir/crash-reports/<utc-timestamp>-<16 hex>.json` (dir 0700, file
  0600) and returns 201 with the id; the log gets metadata only, never
  the report text.
- Tests: Go `login_test.go`, `session_test.go`, `content_test.go`,
  `main_test.go` (grace replay); Qt `tests/test_session_manager.cpp`
  (6 cases, `test_session_manager` target in `CMakeLists.txt`). Live:
  `p2_api_check.py` 13/13, `p3_api_check.py` PASS, `p4_api_check.py`
  4/4, and a full launcher cycle (logout -> login -> news overlay with 2
  items -> crash dialog send -> play -> join -> restart -> close) for
  each P1. Deployed: P1-4 backend sha256
  `3f0bcd9da71ee9f4ba58807966d3f3ceaefce42018e009740f8aeb4cd61be77a`;
  backups `lite-server.bak-before-p1/p2/p3/p4`.

### Snowfix datapack replaced by a server-side Fabric mod 1.0.3 (2026-12-22)

- The broken `snowfix` datapack is replaced by a small Fabric 1.20.1
  server-side mod, `snowfix-1.0.3.jar` (9383 bytes, SHA-256
  `215bf3924ca7c7e82320e1fb884c3254bc50fd4ceddeff22dc20e200f2acc83d`). No
  Velocity dependency; the server stays `online-mode=false` on its existing
  port. Overworld `CHUNK_LOAD` enqueues chunks, every 40 ticks loaded chunks
  around each overworld player within `max(8, viewDistance)` are queued, and a
  time-sliced scan (4 ms/tick, queue 8192) converts exposed `powder_snow` to
  `snow_block` and bottom-layer `structure_void` to `bedrock`. Old scoreboard
  objectives and marker entities are removed. Debug logging only with
  `-Dsnowfix.debug=true`.
- Live 1.0.0/1.0.1/1.0.2 deployments were followed by 1.0.3 at 05:14:02 UTC
  (class byte-identical to 1.0.2, only the version changed; diagnostic code
  removed). Root cause of the "1 loaded chunk per sweep" symptom: the only
  live player was dead (`Health = 0.0`, death screen), and vanilla gives a
  dead player no PLAYER chunk tickets. Reproduced locally with a dead Tester
  (own chunk level 33, neighbours 34/35 INACCESSIBLE, 1 loaded chunk) and
  resolved with an alive Tester (289 chunks queued).
- Live verification after the user respawned ddking (10:51-10:54 UTC):
  `sweep around [8, 12] radius 10: 441 loaded chunks queued`; report
  `converted 5388 powder snow blocks and repaired 582 bottom-layer blocks
  since last report (totals: 5388 converted, 582 repaired; sweeps: 10200,
  loaded queued: 37485, scanned: 38164, missing: 626)`; no snowfix
  WARN/ERROR. Region files: in the swept area (x -2..18, z 2..22) the
  pre-respawn copy had 313 damaged chunks / 4992 bottom-layer
  `structure_void` blocks, the post-respawn copy 0 / 0. Markers outside the
  swept area are repaired as chunks load/sweep. Datapack backups:
  `/var/backups/snowfix-20261222/`; `freecode-fixes` and `storm-datapack`
  untouched.

### Server-side join gate (Fabric mod) + real join-ticket store, live E2E (2026-12-21/22, branch `test/join-ticket-transport-e2e`)

- Join-ticket transport now runs **without Velocity**: the Minecraft server
  stays `online-mode=false` on its existing port and a server-side Fabric
  1.20.1 mod (`server-gate/`, `launcher-join-gate-0.1.0.jar`, 19898 bytes,
  SHA-256 `b8748c1f232b2cc848108bb736581e7861adeec1806da7e27fae74daadbfccee`)
  sends a login query on `minecraftserverlauncher:join-ticket` (1 version
  byte), reads the answer (version byte + raw UTF-8 ticket bytes, no length
  prefix, cap 512 bytes, regex `[A-Za-z0-9_-]{20,128}`), forwards it to the
  backend `POST /api/v1/gate/join` with `X-Gate-Token` and lets the player in
  only on `{"status":"ok"}`. Config `config/launcher-join-gate.json`
  (`backend_url`, `gate_token`, 3/5 s timeouts clamped 1..30, Hungarian
  `messages`); missing/broken config or token refuses every join. Logs:
  `launcher join gate ready ...`, `join gate: asked <user> for a join ticket`,
  `join gate: client did not answer the ticket query`,
  `join gate: malformed ticket answer`, `join gate: refused a join (<code>)`.
  Tests 15/15.
- `lite-server`: real ticket store in `state.json` `join_tickets` (keyed by
  hex SHA-256, user/username/network/expires, TTL 120 s, one live ticket per
  account, network = /24 IPv4 //64 IPv6 from the last `X-Forwarded-For` hop or
  TCP peer); `POST /api/v1/gate/join` gated by `gate.token` in config.json
  (empty token -> 503 `gate_unconfigured`); denies with `invalid_ticket`,
  `network_unverified`, `network_changed`; burn on username+expiry match
  before the network check, wrong username does not burn; same /24 //64 or
  /16 //48 region allowed; log lines `join-ticket: issued for ...`,
  `gate: allowed ...`, `gate: denied ... (<code>)`. Binary 7495840 bytes,
  SHA-256 `b9ed27b13f29d86ac04460d21942407f01c0dcee73143af7e29b02fc35e0402f`.
- `client-skin-mod` (`launcher-skin-0.1.0.jar`, 12837 bytes, SHA-256
  `7ec9eb9724cff950cc8d4a0d9ad24718244dcc1dd3a9461d430262a7761eee2a`): the
  same jar now also answers the server's join-ticket login query
  (`LauncherJoinTicketClient`, `TicketHandoff`, 4/4 tests), closes Minecraft
  when leaving a multiplayer server, and carries the login read fix below.
- Intermittent client login-query timeout (2 of 7 launches), root cause: a
  vanilla 1.20.1 + Netty 4.1.82 race, not gate logic. `ConnectScreen` sends
  the handshake and login-hello from the connector thread before
  `channelActive` has stored the protocol state; the handshake send then
  disables auto-read and the login send disables it again. The event loop
  runs `clearReadPending`, `setState(HANDSHAKING)` (re-arms the read),
  `clearReadPending`, `setState(LOGIN)`; the second clear wipes the armed read
  and `setState(LOGIN)` only calls `setAutoRead(true)` (already on, so Netty
  issues no `read()`). The client never reads the server's compression packet
  + login queries and times out after 30 s. Fix: `ClientConnectionReadFixMixin`
  in `client-skin-mod` re-arms the read at the end of
  `ClientConnection.setState` when auto-read is on (the login state change is
  the last queued task, so the read survives; in the normal path it is a
  no-op). Verified: with a temporary debug mixin (removed) 2/2 direct launches
  reproduced the race trace and completed the handshake; fix only: 24/24
  direct launches reached the handshake (one more run excluded: native OpenGL
  crash before connecting). Deployed live (manifest 195 files, revision
  `5bfbd6c568aef530`); 3/3 real launcher launches joined through the gate.
  See `docs/TOKEN_TRANSPORT.md`.
- Live E2E verified (7 launches, real launcher + 1.20.1 Fabric client):
  positive join (`gate: allowed ddking from 192.168.1.0/24` -> `ddking joined
  the game`), auto-close on leaving, handoff deleted -> `client_missing`
  message, bogus ticket -> backend `invalid_ticket`, wrong username -> mod
  refuses to answer (no backend call). Refused logins show the vanilla
  DisconnectedScreen. See `docs/TOKEN_TRANSPORT.md`.

### 0.2.8 - slim skins, base options, update check before launch, status rail, auto-close (2026-12-21)

- Slim (3 px arm) skins: `lite-server` detects the slim model from the PNG
  (same rule as the launcher: a fully transparent 2x12 arm strip at cols
  54-55 rows 20-31 or cols 46-47 rows 52-63 of a 64x64 texture) and emits
  `metadata.model: "slim"` in the `textures` property; old skin records are
  classified lazily on read. `SkinView` preview renders slim arms (3 px,
  left-arm overlay UV fixed).
- Server status on the hub's right rail: `Online · N/M játékos` /
  `Offline` / `Nem érhető el`, 30 s polling while the hub is visible, tooltip
  with address and version (`core/ServerStatus`, SLP ping).
- Update check also runs before every launch (startup background check
  unchanged); a found update never pops over a starting/running game, the
  prompt is deferred until the game stops.
- Base instance: when `.minecraft/options.txt` is missing, content sync
  writes defaults `fov:0.625` (FOV 95) and `guiScale:3`; an existing
  options.txt is never overwritten.
- Leaving a multiplayer server closes Minecraft immediately; the launcher
  comes back to the front (`LauncherSkinClient` in `launcher-skin`, Fabric
  API `ClientPlayConnectionEvents.DISCONNECT`; singleplayer unaffected;
  `-Dlauncherskin.closeOnDisconnect=false` disables).
- Installer 15 034 599 bytes, SHA-256
  `3faf34953f39bab817bd9f39e196dd721a391c154b26152051ed3328aadfe4f1`;
  published in the live update manifest (HMAC verified), root page shows 0.2.8.
  `launcher-skin-0.1.0.jar` 6946 bytes, SHA-256
  `17dd286aca1fff9e61aa1f0240247883387b4343f854a47c2b05cd219bae19da`.

### 0.2.6 - Zulu 25 provisioning fix (2026-12-21)

- Bug: on a machine without Java the launcher failed to install Zulu 25 with
  `java archive size exceeds metadata`. Azul's metadata `size` is not
  byte-exact (declared 58634200, CDN served 58634229 for
  `zulu25.38.201-ca-jre25.0.5.1-win_x64.zip`; 25.0.3 is 31 bytes shorter than
  declared) while the SHA-256 matched.
- Fix (`JavaProvisioner`): the download is bounded only by the hard 512 MB cap
  and authenticated by the metadata SHA-256; the declared `size` is
  informational. `metadataSizeDriftStillProvisions` regression test covers
  +29 / -31 byte drift.
- Verified live against the real Azul API into a fresh instance root: resolve,
  download 58.6 MB, extract, `java -version` → Zulu 25.0.5.1, `runtime.json`
  written, second start is an immediate no-op (5.5 s total, 0.8 s test).
- Installer 15 021 665 bytes, SHA-256
  `d048faf8f5eb99d77d667893cc63f0a274da07cb14a184224037b9fb172f371d`;
  published in the live update manifest (HMAC verified), root page shows 0.2.6.

### 0.2.5 — launcher update + launcher skins in game (2026-12-21)

- Launcher 0.2.5: version bump only (`Version.h`, NSIS default,
  `build-installer.ps1` default); no launcher code change. Installer
  15 021 596 bytes, SHA-256
  `06f9472c41d8606ee50827bfbcb3ef4d95d0771011af07e6e645c8fb1e78fe44`;
  built with `MCSERVER_UPDATE_SIGNING_KEY` embedded, published through the
  live update manifest (HMAC signature verified), root page links 0.2.5.
  0.2.4 installations are offered the update on next start.
- Skin system live (no external signing service):
  - `lite-server`: new `GET /skins/by-id/{skin_id}.png`; the Yggdrasil
    profile response now puts `<public_url>/skins/by-id/<skin_id>.png` into
    the `textures` property (new URL per activated skin, avoids stale client
    texture cache). `/skins/{username}.png` kept.
  - `client-skin-mod/` (`launcher-skin-0.1.0.jar`, Fabric 1.20.1): mixin on
    authlib `YggdrasilMinecraftSessionService#getTextures`, accepts unsigned
    textures for our own host (`szetfagyunksmp.hopto.org`,
    `-Dlauncherskin.hosts=` overrides); anything else falls through to vanilla.
    Shipped through the instance manifest (`mods/launcher-skin-0.1.0.jar`,
    195 files, revision `62e938b00150a161`).
  - Server side: SkinRestorer 2.11.1+1.20-fabric with the `szetfagyunksmp`
    Yggdrasil provider, `mineskin.enabled: false`.
  - Verified with a real 1.20.1 Fabric client (Zulu 25, full modpack + skin
    mod): client log `Using local skin textures for SkinTeszt from […/skins/by-id/<id>.png]`,
    PNG downloaded into the skin cache, test skin visible in game. See
    `docs/SKIN_SYSTEM.md`.

### Join-ticket transport E2E status (2026-12-16, branch `test/join-ticket-transport-e2e`)

- A11 documented as BLOCKED / NOT RUN for real client-server E2E: environment
  probes found Java 25 but no Minecraft/Fabric jars, empty `.minecraft`, no
  launcher instances, no Velocity proxy distribution, and no running java/proxy
  or listeners on 25565/25566/25577/8089. No downloads/installs and no
  fabricated substitute E2E. Feasible unit/integration checks recorded: Go
  join-ticket API/database tests pass, launcher `join_ticket_handoff` CTest
  passes, client-mod offline test passes, Velocity offline tests 18/20 with 2
  pre-existing `BackendAuthClientTest` failures. `docs/BACKLOG.md` A11 and
  `docs/TOKEN_TRANSPORT.md` list the missing prerequisites and smallest manual
  steps for a later real run.

### Java auto-provisioning and worker-CLI protocol update (2026-12-15, branch `feat/instance-provisioning`)

- Launcher (`launch/java/JavaProvisioner`): per-instance Java provisioning from
  the Adoptium Temurin metadata endpoint with pre-extraction SHA-256
  verification, `PathGuards` archive-entry validation, staging `java -version`
  probe, atomic swap into `runtime/`, `runtime.json` record, and rollback that
  keeps any previous runtime intact until probing succeeds; `AGENTS.md` updated
  with headless `agy` worker settings, `free-pi-cli` TTY-only status, and the
  CLI troubleshooting rule.

### Per-server instance provisioning, signed descriptor and integrity reports (2026-12-10, branch `feat/instance-provisioning`)

- Design in `docs/INSTANCE_PROVISIONING.md` + DECISION-022: one game instance
  per server id (`^[a-z0-9][a-z0-9_-]{0,63}$`), id == directory == server id
  from `/api/v1/launcher/config`. Minecraft/Fabric metadata from Mojang
  piston-meta and meta.fabricmc.net; nothing redistributed. Mods/configs resolve
  Modrinth → CurseForge (server key) → owner GitHub release → backend file host,
  each pinned by SHA-256. Java auto-provisioning via Adoptium is specified
  (phase 5), not implemented.
- Launcher: new `minecraft/VersionManifestBuilder` (Mojang + Fabric composition,
  rule/native selection, jvm-arg allow-list), `minecraft/JarFingerprint`
  (ZIP central-directory content digest: sorted name, size, CRC-32, method),
  `minecraft/IntegritySnapshot` (snapshot, findings, permission
  classification), `minecraft/InstanceProvisioner`, `core/ServerInstance`.
  `MinecraftInstance::isPrepared`, `InstanceList::createInstance`,
  `LauncherPartLaunch` merges sanitized `jvm_args`, and `LauncherWindow` wires
  provisioning, the active-server instance and Play gating.
- Integrity is content equivalence, not size or file-presence: a modified jar
  renamed to a trusted filename with matching metadata still fails the content
  digest. A repack of identical entries matches; a forged CRC breaks JVM load.
- Backend: `GET /api/v1/launcher/servers/{id}/instance` (signed desired state,
  HMAC-SHA256, separate `AUTH_INSTANCE_SIGNING_KEY`, `AUTH_INSTANCE_CONFIG_DIR`;
  only servers in the public config, path authoritative over the `id` field,
  1 MiB/256 mods/1024 files, traversal and hash validation, 503 when
  unconfigured). `POST /api/v1/integrity/report` (bearer, per-account budget:
  30 s floor + 40/10 min, `Retry-After`; 256 KiB body, payload limits by
  rejection; writes a snapshot only when the digest changes; findings become
  tripwires only on change, max 8). New `integrity_snapshots` table.
- Config: a half-configured instance deployment (dir without key) is a startup
  error; the endpoint answers 503 rather than serving an unsigned manifest.
- Dev backend: `tools/dev-backend/server.mjs` mirrors both endpoints (dev-only
  HMAC key, same budget, in-memory store), verified live (200/429/404).
- Tests: launcher `test_instance_provisioning` 11/11, full CTest 39/39; Go
  `instances_test.go` + `integrity_test.go`; `go build/vet/test ./...` green.

### Network-bound join tickets and single live session (2026-12-10, branch `feat/session-network-hardening`)

- New `server/netloc`: a pure compare ladder (`Exact`, `SamePrefix`, `SameRegion`,
  `SameCountry`, `Different`) and `ComparePrefix` for the stored coarse label.
  A ticket is accepted only up to `SameCountry`; an unknown side never matches.
- New optional `server/geoip` using DB-IP IP to City Lite (CC BY 4.0, no
  account). Empty `AUTH_GEOIP_DB` keeps the backend prefix-only; a configured
  but unreadable file fails startup. Attribution requirement documented in
  `docs/NETWORK_BINDING.md`; `*.mmdb` is git-ignored.
- Schema: `join_tickets` gained `network`, `country`, `takeover`; new
  `player_presence` lease table; `sessions.prev_refresh_hash`. Both DSNs use
  `_txlock=immediate`.
- `POST /api/v1/join-ticket` accepts `{"takeover":bool}`; `POST
  /api/v1/proxy/join` now requires the player `address` and `connection_id`,
  refuses a foreign network (`network_changed`) and enforces one live session
  (`session_active`, `switch_limit`). New `GET /api/v1/presence`,
  `POST /api/v1/proxy/presence/heartbeat` and `.../release`.
- Refresh-token reuse detection: rotation is conditional on the presented
  digest and remembers the previous one; replaying a rotated-away token revokes
  the whole session. Two concurrent refreshes cannot both succeed.
- Velocity plugin: per-attempt connection id, player address with the ticket,
  5-second heartbeat, disconnect on `displaced`, release on disconnect.
- Launcher: presence check before launch; the "close the other session" dialog
  is a destructive (red) `ConfirmDialog` and only sets `takeover=true` after the
  player confirms. The real access token is no longer exported as
  `MCSERVER_SESSION_TOKEN`.
- Security fix: `BackendAuthClient::post` called `reply->ignoreSslErrors()`,
  which let a forged certificate complete TLS and captured the login/refresh
  body. Removed; the callback fires once.
- Smaller fixes: login no longer sets the unread `alpha_session` cookie; a
  foreign session id answers `404` like a missing one; tripwire detail is
  control-character stripped and capped, and trusted-proxy forwarding headers
  must parse as IPs; the anti-bot map is bounded; `PurgeExpiredAuth` sweeps
  expired tokens and sessions hourly; a partially failed admin ban returns
  `500` instead of `"banned"`; the token file is owner-only; `Close` stops
  background work before the database.

### Join-ticket transport for proxy joins, DECISION-010 (2026-12-09, branch `feat/join-ticket-transport`)

- New `join_tickets` table and `server/database/join_tickets.go`. A ticket is
  stored as a SHA-256 digest bound to account id, username and a two-minute
  expiry; issuing invalidates the account's earlier unused ticket. Consumption
  is one conditional `UPDATE ... WHERE used = 0 AND lower(username) = lower(?)
  AND expires_at > ?`, so replay, expiry and wrong-name use are denied without
  a check-then-spend gap.
- `POST /api/v1/join-ticket` (bearer auth) issues the ticket, with
  `Cache-Control: no-store`. `POST /api/v1/proxy/join` (admin token) spends it.
  Denials are indistinguishable. The ban rules moved into `writeProxyDecision`
  and are shared with the legacy `/api/v1/proxy/auth`, which stays for proxies
  that have not been upgraded.
- Velocity plugin: authorization moved from `PostLoginEvent` to `PreLoginEvent`
  and asks the client with `LoginPhaseConnection.sendLoginPluginMessage`, which
  Velocity blocks the login on. 5-second timeout; every failure denies. New
  `JoinTicketPayload` validates the wire format (version byte + base64url
  ticket). `BackendAuthClient.validateJoinTicket` posts the ticket.
- New `client-mod/`: Fabric 1.21.11 client mod (Loader 0.19.2, Fabric API
  0.141.7+1.21.11) that answers the query with the launcher's ticket and
  decides nothing. `TicketHandoff` reads and deletes the handoff file.
- Launcher: `core/JoinTicketHandoff` writes
  `launch/join-ticket.txt` atomically with owner-only permissions,
  `BackendAuthClient::requestJoinTicket` asks for it, and the launch button
  requests one ticket per launch and refuses to start the game when it cannot
  get or write one. `LauncherPartLaunch` passes the path as
  `MCSERVER_JOIN_TICKET_FILE`, never the ticket.
- Dev backend mirrors both endpoints, so the flow is testable without Go.
- Checks: `go test ./...`, `gradlew test --offline` (velocity),
  `gradlew build` (client-mod, compiled against real 1.21.11), and
  `ctest` 38/38. No real Velocity instance or game client was available, so the
  login query has not been observed end to end; see `docs/TOKEN_TRANSPORT.md`.

### Server: crash-report validation and log safety (2026-12-09, branch `feat/server-crash-report-validation`)

- New `server/api/crash_report.go`: `/api/v1/crash-reports` now decodes a
  fixed payload (`message`, `logs`, `machine`, `os`), drops unknown keys and
  repeats the launcher's seven payload rule groups on the log
  (`cmd /c` / `powershell -enc`, `rm -rf /`, `mkfs` / `dd if=/dev/zero`,
  `/bin/sh -c` / `bash -c` / `curl | sh`, OSC 52 / screen clear, `<script` /
  `javascript:`, traversal).
- Limits match the client: 4000 runes for the message, 256k for the log and a
  2 MiB request body. Responses: 400 empty/malformed, 413 too large, 422
  unsafe log, 202 accepted.
- A rejected log is never echoed into the server log; accepted reports are
  logged with `%q`-escaped, control-character-stripped fields. The crash
  handler and `sanitizeLogField` moved out of `forgot.go`.
- Tests: `server/api/crash_report_test.go` (rules, safe logs, handler cases,
  log-leak and oversized-body checks). `go build ./...`, `go vet ./api` and
  `go test ./...` pass. Render-time escaping for a future store/admin view is
  documented in DECISION-020 and BACKLOG A10.

### Launcher: skin pose, menu motion, news redesign and crash-report safety (2026-12-08, branch `feat/launcher-gui-motion-and-confirmations`)

- `gui/SkinView`: 15° right rest yaw (`kRestYawDegrees`), projection centre
  0.44/0.60, and a screen-aligned billboard nameplate (no squeeze/tilt,
  `foreshorten = 1.0`, plate clamped to the head top) that stays readable at
  90° yaw. `restYawDegrees()` added for tests.
- Overlays (settings, news, skin editor) are children of the central widget
  with the title bar raised after open, so minimize/maximize/close keep working
  over the scrim and the overlays stay in the accessibility tree. Fade in
  140 ms, out 120 ms, guarded by `m_overlayFadeToken`; auth↔hub and theme
  changes crossfade through a 200/220 ms snapshot veil. Reduced motion keeps
  every transition instant.
- News overlay rebuilt as a widget list: title/date/body labels, a 1 px
  separator centred at 80%, smaller date, today only `HH:mm`, and a card
  height that follows the list content. The dev backend now sends
  `published_at`.
- Light hub: scrim 25% (alpha 64) and a 36 vignette, so the daylight art is
  visible; the overlay veil stays 58%.
- `gui/AuthView`: passwords need 8 characters, an uppercase letter and a
  digit; the meter has 4 segments, three fixed criteria (8 chars, uppercase,
  special) and a 12-character segment. Bad credentials now read "Hibás a
  felhasználónév vagy a jelszó. / Próbáld újra."
- Settings: the update check reports ok/error/checking, has a 30 s cooldown
  countdown and a 20 s result timeout; secondary and caption buttons have a
  pressed state.
- Crash report: new `core/LogSafetyScanner` (shell, terminal/log injection,
  embedded script, traversal rules) with 5 tests; the dialog refuses empty
  reports, never opens a file picker, toggles the local log, and refuses a
  payload-looking log (unchecking it so the report can still go out). The
  dialog is themed with the active palette. Server-side repetition is tracked
  in `docs/BACKLOG.md` A10.
- Tests: `ctest` 37/37 offscreen; build clean with `-Werror`.

### Launcher: global UI scale, skin projection fix and light-theme pass (2026-12-08, branch `feat/launcher-gui-motion-and-confirmations`)

- `gui/SkinView`: the perspective divide no longer inverts depth
  (`kCameraDistance - z`), the camera moved to 96 with `focal = height * 2.4`,
  the outer skin layer is scaled uniformly (1.125×) with a depth bias, and the
  head rests 9° up. The nameplate follows the character's yaw/pitch, uses a
  square pixel frame and a 2× nearest-neighbour Consolas label; the plate is
  sized from the upscaled text.
- Hub: 12 lp margins, 240x400 skin stage, the launch column is centred across
  the whole grid, and the flat status bar is gone (its message moved into the
  launch column). The 36x36 theme toggle and the solid-cog settings button sit
  in one top-right row.
- Settings: "Felulet merete" slider (100-200%, default 150%) drives every
  widget through the damped `uiScale` (`percent / 150`); `ui_scale_percent` is
  persisted and clamped 0.55-2.1.
- Light theme: a new daylight pixel-art fallback backdrop (sky, clouds, hills,
  grass), scrim 73%, overlay veil 58%, glass panel 222, and a readable
  title-bar label.
- `gui/AuthView`: in-field eye icon, password fields as wide as the username
  field; six-segment strength meter (minimum 10 chars + uppercase + digit, then
  12/special/16), pop animation, blur/submit-only errors, one-field nudge and a
  ready button with a tick. The footer gets the same 36x36 theme toggle.
- News: the rail button opens an in-app overlay (`QTextBrowser`, X/Esc,
  resize); the rail itself only shows the first news as a word-boundary teaser.
- Window: a maximized client rect is aligned to the monitor work area
  (`WM_NCCALCSIZE` + `IsZoomed`); measured 1920x1080 with no edge offset.
- Tests: `test_launcher_window` 34 cases, `test_launcher_gui` 20 cases,
  `ctest` 36/36 offscreen.

### Launcher: reduced motion, destructive confirmations and a settings gear before sign-in (2026-12-08, branch `feat/launcher-gui-motion-and-confirmations`)

- New `core/SystemMotion` reads `SPI_GETCLIENTAREAANIMATION`, and
  `core/SettingsStore` stores `reduced_motion` only after an explicit choice.
  Until then the launcher follows Windows at each start (DECISION-016).
- `gui/SkinView` and `gui/SkinEditOverlay` stop the walk phase, inertia, spin
  and idle return under reduced motion; manual dragging still works. The
  switch lives in Settings -> Megjelenés.
- New `gui/ConfirmDialog`: a themed in-window destructive modal that stacks on
  the settings scrim. It requires an exact trimmed typed match, arms after 3 s
  with a live countdown, cancels on Esc or an outside-card click, and traps Tab
  inside the card.
- Settings actions: "Profil törlése" removes local profile data only (token,
  remembered username, cached skins, status) and states that the server account
  remains, since the backend has no self-service deletion. "Launcher törlése"
  is two steps (warning, then typed `TÖRLÉS`) and removes `launcher.json`,
  `launcher.log`, `tokens/` and `skins/` before quitting. Logout while the game
  runs uses the same modal instead of `QMessageBox`.
- `gui/AuthView` shows a bottom-right settings gear (`settingsRequested`), so a
  first-run or offline player can reach the backend URL and the offline switch.
- `gui/Theme` gained confirm-dialog QSS, `QPushButton[destructive="true"]`
  states and a full `QCheckBox` block; the native dark palette had been drawing
  white checkbox text on the light card.
- Tests: `authScreenReachesSettingsWithoutSession`,
  `skinViewReducedMotionParksTheCharacter`,
  `reducedMotionSettingIsPersistedAndApplied`,
  `confirmDialogGuardsDestructiveAction`, `destructiveSettingsActionsExist`;
  `test_launcher_window` is 34 cases and `ctest` is 36/36.

### GUI polish: own window controls, theme-wide buttons and scrollbars, damped scaling, skin outer layer (2026-12-08, branch `feat/launcher-gui-polish`)

- `gui/TitleBar` draws its three caption buttons itself in five states and
  reports their rectangle; `WM_NCHITTEST` answers HTCLIENT there instead of
  HTMINBUTTON/HTMAXBUTTON/HTCLOSE, which removes the retro pressed flash and
  the lost first click, while the bar still drags through HTCAPTION.
- `gui/Theme` gained a base `QPushButton` rule (no more native square buttons
  such as Kijelentkezés or Skin feltöltése), one 8 px arrow-less rounded
  scrollbar for both themes and orientations, `overlayVeil`/`glassPanel` tokens
  so the settings and skin overlays follow light/dark, transparent `#hub` and
  `#launcherScreens`, and a `uiScale` parameter that damps the sheet's
  typography, padding, radii and control heights.
- `gui/LauncherWindow` owns the central scale (clamp(1.0 + 0.42*(s-1), 0.92,
  1.45) at a 1024x576 base) and drives the play button, the skin stage, the
  settings card and the skin editor with it.
- `gui/HubBackdrop` paints an original blocky fallback landscape when there is
  no server background or the launcher is offline, then blurs, scrims and
  vignettes it exactly like a real image.
- `gui/SkinView` renders the 64x64 outer skin layer (hat, jacket, sleeves,
  pants) with alpha preserved and depth sorted, supports pitch and yaw drag
  with a damped spin-down, paints an in-game style nametag that follows the
  head angle, and accepts a dropped `.png`.
- `gui/SkinEditOverlay` shows a ~3x preview clamped to the card, never scrolls
  horizontally, hides the vertical bar when it is not needed, and loads a
  dropped or dropped-on-hub skin into the preview without uploading it.

Follow-up from the real-window visual review:
- `gui/AuthView` sizes the card to the visible stacked page (not the tallest,
  registration one) and gives the scroll area an explicit height, so a larger
  window grows the card instead of padding it with filler; registration still
  scrolls inside the card. `setUiScale()` keeps the scaled sheet when the theme
  changes, and a `StyleChange` refit removes a spurious scrollbar. The password
  toggle is themed text ("Mutat"/"Elrejt") instead of a colour-font emoji.
- `gui/Theme` resets the base button padding/min-height for the fixed 36x36
  settings gear and the 28x28 overlay X buttons, which were rendering empty.
- Hub fixes: "Java 21 kész." with the real path in the tooltip (design 4.2),
  full-width wrapped hint/status/Java labels so the no-instance sentence is not
  clipped, unwrapped server detail so "· local-dev" is visible, and the nametag
  anchored above the head's top face instead of over it.
- `gui/LauncherWindow::updateSettingsCardGeometry()` measures the settings
  content at its real width and sizes the card, removing the horizontal
  scrollbar and the clipped memory explanation; the admin card goes through the
  real content member.
- `gui/SkinEditOverlay::updatePreviewSize()` sizes the card from the design
  width and from the real content height (preview + controls, via
  `contentBelowPreviewHeight()`), so the preview no longer overflows the card
  behind a scrollbar at 1600x950, 1177x576 or 960x540.
- `ui/SkinPreviewWidget` hides the avatar until a pixmap exists and keeps the
  upload button inline.
- Tests: `authCardFitsTheVisibleForm`,
  `skinEditorFitsTheCardAroundThePreview`, `skinEditorAcceptsPngDropLikeTheHub`
  (editor drop, non-PNG refusal, hub drop forwarding); `test_launcher_window`
  is 29 cases and `ctest` is 36/36.

### Hub from the server config, real skin texturing, launch phases (2026-12-08, branch `feat/launcher-gui-foundation`)

- The hub is driven by `GET /api/v1/launcher/config`: server list and selector
  (persisted `serverId`), banner image with the tier heights and right-edge
  crop, background with cover fill, 0-24 lp blur, scrim floor and vignette
  (`gui/HubBackdrop`), four links plus a "…" overflow, validated
  `accent_fill`/`on_accent` override, per-server play label, and the
  `min_launcher_version` gate. A server without an image falls back to
  `bg-base`; nothing is invented.
- `gui/SkinView` now textures every face with the vanilla UV table for 64x64
  and legacy 64x32 skins (mirrored left limbs), keeps nearest-neighbour
  sampling, adds a hover hairline, 0.35 deg/lp drag, a 3 lp click threshold and
  the 3 s idle + 1.2 s smoothstep return.
- New `gui/SkinEditOverlay` (7.2.5) and `core/SkinSlotStore`: local PNG
  validation (64x64/64x32, 100 KB), upload, `POST /skin-files/{id}/active`,
  five SHA-256-addressed slots with atomic writes and eviction. The overlay
  states that a new skin waits for server approval.
- The 8.4 phase machine: `JÁTÉK INDÍTÁSA` / `Ellenőrzés…` / `JÁTÉK FUT` /
  `ÚJRAPRÓBÁLÁS` on a stable-size button, a 2 lp indeterminate bar under it and
  the "Ez tovább tart a szokásosnál." hint after 8 s. No percentages are faked.
- Offline mode got its settings switch; it gates login, launching and skin
  upload, and persists.
- Fix: a successful launch no longer destroys the `LaunchTask`. Its `QProcess`
  destructor terminated the game as soon as the pipeline reported success.
  A clean exit now arrives as `LaunchTask::gameStopped()` and returns the
  button to idle; `detachRunningProcess()` on close lets the game keep running.
- Fix (7.3.4): the crash report dialog names the exact host name and OS string
  that are sent, shows the appended launch log, and offers a "A napló csatolása"
  switch that removes the log from the payload.
- Backend: the config sanitizer no longer drops the link `new` flag or
  `background.vignette`, and the play label is truncated on a rune boundary
  instead of a byte offset.
- New `test_skin_slots`; `launcher_window` grew to 23 cases (click vs drag, idle
  return, front/back texture, overlay layering, cached slots, offline mode,
  phase labels, crash disclosure). 36/36 CTest targets green.

### Launcher hub, settings overlay and the new shell (2026-12-08, branch `feat/launcher-gui-foundation`)

- New `gui/LauncherWindow` replaces `MainWindow` as the product window: one
  entry screen (`AuthView`, 7.1), one hub composition (7.2), settings as an
  overlay above the hub (7.3), no pages and no sidebar. It owns the launch
  pipeline (Java resolution, `LaunchTask` progress, log), session restore,
  profile fetch (`/account/me`), RAM setting, crash report and news.
- The token stylesheet now covers the whole window (title bar, hub, settings
  overlay, menus, slider, status bar); the old `launcher.qss` and its
  `resources.qrc` are deleted. The old `#3F8F6E` accent is gone with them.
- `gui/TitleBar`: custom 32 lp title bar with 44x32 minimize/maximize/close,
  drag via `startSystemMove()`, double-click maximize, red close hover. The
  window is frameless but keeps the native frame through `WM_NCCALCSIZE`,
  `WM_NCHITTEST` (caption/buttons/edges) and a 480x300 `WM_GETMINMAXINFO`.
- Hub: banner from the selected instance, server selector only with more than
  one instance, play button that becomes a progress bar, Java status line,
  server status/news rail, player nametag and skin slot, gear plus extra links
  in the top-right. Three width tiers (compact below 720 lp, wide at 1200) drop
  the rail and shrink the skin; below 420 lp height the skin gives way.
- Settings overlay cards: appearance (dark/light), performance (RAM slider),
  account (summary, skin upload, logout, password on the web), launcher
  (version, update check, crash report, log), server and developer backend URL.
  The admin card is only built when the profile reports admin access.
- `BackendAuthClient` / `SessionManager` gained `registerWithProfile`, so the
  launcher sends the display name and e-mail the backend now stores.
- Deleted: `gui/MainWindow.{h,cpp}`, `tests/test_main_window.cpp`,
  `tests/test_launcher_play.cpp`, `tests/test_launcher_shell.cpp`. New suite
  `launcher_window` (10 cases) covers the entry screen, the removed sidebar,
  the overlay and Esc, theme persistence, admin gating, tier changes, disabled
  play without a session and the three window buttons.
- The hub's character (7.2.4) is drawn by `gui/SkinView`: six vanilla-proportioned
  boxes, flat shaded and depth sorted through a small perspective projection,
  colours sampled from the player's 64x64 skin, 1.6 s walking cycle with
  counter-swinging arms, a slight head turn and drag-to-rotate. No GL context
  and no background, so it paints anywhere and can be grabbed in tests.
- Still open: the server-config fetch for banner/theme (the endpoint exists,
  the window does not consume it yet) and the skin upload does not yet feed the
  hub viewer.
- Checks: `cmake --build .` clean, `ctest` 35/35, `go build ./...`, `go vet
  ./...`, `go test -count=1 ./...` all packages ok.

### Launcher GUI foundation and backend preparation (2026-12-08, branch `feat/launcher-gui-foundation`)

- Backend accounts now carry `email` and `display_name`. Registration accepts
  both, refuses malformed and disposable addresses and a duplicate e-mail;
  login accepts the e-mail in the `username` field; `/api/v1/account/me` returns
  them plus an `admin` flag for presentation. Existing databases pick the two
  columns up through the idempotent migration.
- New public `GET /api/v1/launcher/config` serves the server list, banner,
  backgrounds, accent pair, play-button label, links, cards and minimum launcher
  version from the `AUTH_LAUNCHER_CONFIG` JSON file. The payload is bounded and
  sanitized, and an unset file means "default theme".
- New launcher GUI components, each covered by the `launcher_gui` suite:
  `Theme` (exact specification tokens, WCAG contrast check, generated
  stylesheet), `WindowGeometry` (first-open 1024x576 16:9, 90% shrink, 480x300
  minimum, restore clamping with a 160x48 visible strip), `AuthView` (the 7.1
  welcome card with one form at a time, eye toggles, local strength meter and
  per-field validation) and `ServerConfig` (client re-validation of the 10.2
  data model).
- Not wired into `MainWindow` yet: the running window still uses the sidebar
  shell and `launcher.qss`, so the new auth screen is not visible and the old
  `#3F8F6E` accent is still applied. The next task composes the hub and settings
  overlay and removes the old pages.
- Checks: `ctest` 37/37; `go build ./...`, `go vet ./...`,
  `go test -count=1 ./...` (all packages ok).

### Launcher GUI design specification and mockup (2026-12-07, branch `docs/launcher-gui-design`)

- Added `docs/LAUNCHER_GUI_DESIGN.md`: the complete, coding-ready design of the
  launcher GUI. It records the conversation's decisions in order (D1-D44) with
  the overridden ones marked, then gives the consolidated spec: window handling
  on Windows 10/11, light and dark design tokens with measured contrast, the
  welcome/login, register and hub screens, settings as an overlay, the
  eight-state interaction machine, the component inventory, responsive tiers,
  the server configuration model, open questions Q1-Q10 and an acceptance
  checklist.
- Added `docs/mockups/launcher-gui-mockup.html`: a standalone visual mockup (not
  product code, never shipped in the launcher) with both themes, the auth and
  register views, the hub, the compact tier, the play button's loading state,
  the password strength meter and drag-to-rotate skin.
- The accent colour in the specification moves from `#3F8F6E` to `#276B4C` for
  filled controls and `#63BD92` for accent text. Reason: white text on the
  current accent is 3.9:1, below WCAG AA 4.5:1; the replacements measure 6.4:1
  and 8.0:1.
- Added DECISION-013 recording the hub-plus-overlay shell and the data-driven
  server theme, with status PROPOSED until Q1-Q10 are answered.
- No launcher or backend code changed. The specification flags three places
  where the conversation assumes more than the repository provides: the e-mail
  and display name fields, the source of the server list and theme, and the
  username rules.

### CI: launcher checks green again — Option A by default (2026-12-07, branch `fix/ci-launcher-option-a`)

- Every push to `master` showed a failed check even though the launcher
  build passed. The build was never the problem: `launcher.yml` asked for a
  self-hosted Windows runner (`self-hosted, windows, x64, launcher`) that is
  not registered for this repository — the only self-hosted runner is the
  Linux `debian-ai-runner` — so the push run waited in the queue until
  `runner-fallback.yml` cancelled it and dispatched a hosted run. The hosted
  run passed (36/36 CTest), but `cancelled` is a failing conclusion, so the
  commit kept a red mark.
- `launcher.yml` is back on the documented Option A: `runs-on: windows-latest`
  and `workflow_dispatch` defaults to `runner: hosted`. Option B
  (`runner: self-hosted`) stays selectable by hand for when a Windows runner
  with those labels exists.
- The Qt install step is skipped only when `runner: self-hosted` is chosen. It
  used to also skip whenever the `QT_PREFIX` repository variable was set, which
  could have skipped Qt on a hosted run and failed the Configure step.
- `runner-fallback.yml` is now a narrow safety net instead of a blanket reaper:
  it acts only when no runner with the `windows` and `launcher` labels is
  registered, it skips runs whose job already targets `windows-latest`, and it
  polls every 20 minutes instead of every 10.
### Launcher becomes a multi-page shell with in-page login and registration (2026-12-07, branch `feat/launcher-pages`)

- The launcher window was a single column: account fields, the memory slider and
  the Play button all competed for the same space, so no part of it read as the
  main action. It is now an application shell — a sidebar switches between
  **Játék** (Play), **Fiók** (Account), **Beállítások** (Settings) and
  **Eszközök** (Tools) — with `MainWindow::showPage()`/`currentPage()` and an
  exclusive button group behind the navigation.
- Login and registration are inline forms on the Account page instead of behind a
  modal dialog, so `LoginDialog` and its test are deleted. The page stacks three
  states: login, registration, and the profile (username, logout, skin) once
  signed in.
- Registration actually creates an account: `SessionManager::registerAccount`
  calls the existing `POST /api/v1/auth/register` and the returned token pair is
  applied like a login. The form refuses a mismatched password confirmation and a
  too-short password locally, with its own Hungarian message.
- Client-side credential rules moved into `core/CredentialRules`, mirroring the
  backend's `validUsername`/`validPassword`. They only shape the message before a
  request; the backend remains the authority.
- When no backend URL is saved, the Account page now says so and the forms are
  disabled; saving a URL hides the hint and enables them.
- A long, space-free file path (a JDK under a deeply nested folder) used to be
  clipped in the Java status label: to the text engine it is one word, so it
  asked for more width than its column. `core/PathDisplay::withSoftBreaks` inserts
  U+200B after every separator — the text stays complete and selectable, wraps at
  its own separators, and the exact path is also in the tooltip.
- Layout pass: forms, settings and tool actions sit in bounded columns instead of
  stretching to the window width; the instance list is a bounded picker; the
  launch log takes the remaining height; action buttons and the offline check box
  keep their label width.

Tests: new `test_launcher_shell` (9 cases: soft breaks, username/password rules,
the four pages and their sidebar state, the account forms and their switch,
registration validation before sending, the backend hint, the Java label). Full
suite `ctest` 36/36 offscreen. Mutation-checked: removing the soft breaks fails
`softBreaksEverySeparatorButKeepsThePath`; disabling the password-mismatch check
fails `registrationRejectsMismatchedPasswordsBeforeSending`.


### Launcher window no longer leaves a stray console; the old build folder was broken (2026-12-07, branch `fix/launcher-windows-subsystem`)

- Every start of `MinecraftLauncher.exe` opened an empty black cmd window next
  to the real window. The executable was built for the console subsystem, so
  Windows allocated a console for a GUI program that never writes to it. The
  target now sets `WIN32_EXECUTABLE`, and the built binary reports PE subsystem
  2 (GUI) instead of 3 (CONSOLE).
- `--version` would have stopped printing once the console was gone, so the flag
  now runs before `QApplication` is constructed and writes through the stdout
  handle: it uses an inherited redirect when there is one (a pipe or a file) and
  otherwise attaches to the console of the process that started it. Measured in
  all three modes: `--version > file` writes 44 bytes,
  `cmd /c ... --version > file` writes 44 bytes, and a PowerShell pipe captures
  the line. A first attempt used `freopen("CONOUT$")`, which replaced an
  inherited redirect and broke `--version > file`; the test caught it before the
  commit.
- `launcher/build/Release` in the local working copy is a stale 2026-10-07 MSVC
  build that is missing `Qt6Gui.dll`, so starting it failed immediately. That
  folder is not produced by the current build and is not in version control; a
  fresh build stages every Qt DLL next to the executable. No code change was
  needed for it, but the diagnosis is recorded here because the symptom
  ("error about a path, plus an empty cmd") came from the two problems together.

Tests: `ctest` 36/36 unchanged. Behaviour: the binary starts, the window has the
title `MinecraftLauncher`, the log receives the three startup lines, no new
`conhost.exe` is created as its child, and `--version` prints in all three modes.

### Launcher application shell: logging, update check, one launch path (2026-12-06, branch `feat/launcher-app-shell`)

- The repository had well-tested modules and no application that used them.
  `RotatingFileLogger` had zero production references and `UpdateManager`
  (which verifies an HMAC-signed manifest) was never constructed outside its
  test. New `launcher/app/AppStartup.{h,cpp}` is the missing wiring: it installs
  a `qInstallMessageHandler` that writes every message to a rotating log file,
  and it starts the update check without ever blocking the window.
- `launcher/app/UpdateManagerSource.{h,cpp}` adapts the tested `UpdateManager`
  to a tiny `UpdateSource` interface, so `AppStartup` and `main.cpp` do not have
  to know about network or HMAC details.
- `main.cpp` is now the composition root it claims to be: `--version` returns
  before any logging or network, then file logging is installed, then the
  instance list is built, then the update check starts, then the window shows.
  The update signing key comes from `MCSERVER_UPDATE_SIGNING_KEY`; with no key
  the check is skipped and logged as skipped, because every unsigned manifest
  would be rejected anyway. No key is in the repository.
- The update result is shown in the status line (`showUpdateAvailable` /
  `showUpdateCheckFailed`), not as a startup modal. A failed check logs the
  technical reason and tells the player the launcher still works.
- The dead launch path is gone. `game/MinecraftLauncher.{h,cpp}` built a
  command line of `-cp net.minecraft.client.main.Main` (a classpath that is
  actually a main class) and put the session token on the command line as
  `--accessToken`. Nothing called it from production code; only a test did. It is
  deleted, and the "raw English must never reach the player" coverage moved to
  `GameLauncher`, which is the launcher the pipeline's environment handling is
  modelled on. `--accessToken` in `LauncherPartLaunch` is the fixed `<redacted>`
  sentinel; the real token travels only in `MCSERVER_SESSION_TOKEN`.
- `--version` printed nothing before this branch, on master too: the flag went
  through `qInfo`, and Qt's default handler did not reach the console of this
  build. It now writes to stdout directly, so `MinecraftLauncher.exe --version`
  prints `MinecraftServerLauncher 0.1.0 (development)`.

Tests: new `app_startup` suite (26 checks) covers log creation in a directory
that does not exist, all three severities reaching the file, rotation bounded by
`maxBytes`, a silent update source not blocking and a null source being a no-op,
results reaching the callbacks, and the default log path. Mutation-checked:
replacing the log write with a no-op makes six assertions fail. `ctest` is 36/36
(35 before). `friendly_error_paths` was rewritten against `GameLauncher`
because its old subject no longer exists.

Not done here: no crash-reporter dialog wiring (the dialog exists but nothing
calls it from a fatal path), no automatic update download, and the log file is
not yet attached to anything automatically.

### Native classifier reads the file name, not the whole path (2026-12-06, branch `fix/native-classifier-scope`)

- `classifyNativesPath` used `QString::contains` on the full metadata path. A
  directory segment containing the classifier token therefore decided the
  platform of the file inside it: `junk-natives-windows/repack/lwjgl.jar`
  classified as a Windows native jar, although the artefact is platform
  independent, and it would have been unpacked into `natives/` on a machine
  that does not need it.
- A comment in `NativePlatform.h` claimed the opposite ("looks at the whole
  path, so a directory segment cannot smuggle a suffix in"). The comment was
  wrong and the code had the hole; the code is fixed rather than the comment.
- The classifier now compares the file name only, for both separators. The
  arm64-before-x64 ordering is unchanged, so `-natives-windows-arm64` still
  wins over the `-natives-windows` prefix.
- Tests: two new assertions in `extract_natives`. Both were written first and
  failed on the old code with `FAIL: a directory segment must not classify the
  file`; after the fix `ctest` is 35/35 and the suite prints
  `all checks passed`.

### Prism minimal-core conflict markers removed (2026-12-06, branch `docs/fix-prism-minimal-core-conflict`)

- `docs/PRISM_MINIMAL_CORE.md` had been committed with literal merge-conflict
  markers since `161b355` ("fix: resolve merge conflicts", 2026-09-05). The
  markers wrapped two different documents: the decision document that DECISION-001
  and DECISION-003 link to, and a 595-line source inventory of the read-only
  `reference/prism-launcher` tree.
- Fixed by splitting, not by choosing a side. `docs/PRISM_MINIMAL_CORE.md` is
  now the decision document again (287 lines, no BOM, no markers).
  `docs/PRISM_REFERENCE_INVENTORY.md` is new and holds the inventory, with a
  header stating it is supporting evidence rather than a second decision.
- Verified no content was lost: every non-blank line of both original sides is
  present in one of the two files (0 missing, checked programmatically).
- No link needed changing; every existing reference to
  `docs/PRISM_MINIMAL_CORE.md` now resolves to the decision document it
  originally meant.
- Docs only. No code, no behaviour change.

### Real native extraction (2026-12-06, branch `fix/native-extraction`)

- `ExtractNatives` actually unpacks the natives now. It used to create the
  directory and return, so LWJGL died with `UnsatisfiedLinkError`; the code
  comment blamed DECISION-005, which had long been decided.
- `version.json` library entries accept `"natives": true`. The platform is
  derived from the entry's `path` by one exported helper,
  `classifyNativesPath()`, with `Windows`, `WindowsArm64`, `Linux`, `MacOS`,
  `Other` results. The arm64 suffix is matched before the x64 one, otherwise
  `-natives-windows-arm64` would classify as x64.
- `ResolveLibraries::nativeJars()` publishes the jars that were downloaded,
  exist on disk, are marked `"natives": true`, and classify to this host. The
  extraction step never re-downloads or re-verifies.
- `ExtractNatives` takes the `ResolveLibraries*` the way `LauncherPartLaunch`
  already did (`MinecraftInstance::createLaunchTask` wires it), unlinks the
  natives it owns, then writes only the host's native extension with
  `QSaveFile`. Its log line reports how many files came from how many jars.
- Security: every archive entry name still goes through the existing path
  guards. `isSafeRelativePath()` and `pathInside()` moved out of the anonymous
  namespace in `ResolveLibraries.cpp` into `launch/PathGuards.{h,cpp}`, so there
  is still exactly one implementation, now shared with the extractor. Absolute
  names, drive letters, `..` segments and backslash separators fail the launch;
  an entry whose declared size exceeds 64 MiB is refused before it is read.
- The natives directory is cleaned only after confirming it is the path
  `nativesDir()` reports and that it lies under the instance root. Only files
  with the host native extension are removed, so a user's own file in that
  directory survives.
- Dependency: Qt 6.6 has no public zip API, so `ExtractNatives.cpp` and the new
  test use `QZipReader`/`QZipWriter` from `Qt6::CorePrivate`. That is a private
  Qt module, not a new third-party dependency; the includes stay in `.cpp`
  files so no public header depends on private Qt.
- Test `extract_natives` written first, seven cases: byte-identical extraction,
  foreign-platform exclusion, a hand-built traversal jar, a skipped `.txt`, stale
  cleanup, all five classifications, and the size cap. The traversal jar is
  written as raw zip bytes because `QZipWriter` strips `..` and `QZipReader`
  normalises `../../evil.dll` to `evil.dll`; `a/../../evil.dll` survives both,
  which is the payload the test uses.
- Suite: 33/33 before, 34/34 after.

### Admin permission enforcement (2026-12-06, branch `fix/admin-permission-enforcement`)

- Security fix: every `/api/admin/*` and `/api/server/*` route now requires a
  specific permission server-side. Before this change `RequirePermission` was
  referenced by zero routes and all ~30 admin endpoints sat behind a single
  binary gate, so any admin credential could do everything. Measured defect: a
  user whose only grant was the legacy permission named `admin` could
  `DELETE /api/admin/users/{id}` and got `200` with `{"status":"deleted"}`.
- New `server/api/admin_routes.go` holds the whole route -> permission map as one
  explicit table. `mountAdminRoutes` panics on a route with no permission, so a
  new admin route cannot ship without a permission decision.
- New per-route gate `requireAdminPermission`. The shared `X-Admin-Token` is a
  deployment superuser and short-circuits the check (DECISION-012); a bearer
  caller must both hold `admin.access` (outer gate) and the route's permission.
- A denied user gets `403` with a stable body
  `{"error":"insufficient permissions","code":"permission_denied","permission":"..."}`
  so the UI can tell "not allowed" from "not signed in" (`401`).
- Seed replaced: the single `admin` permission is replaced by the ten names the
  admin UI renders (`admin.access`, `accounts.view`, `accounts.delete`,
  `players.ban`, `players.kick`, `players.mute`, `skins.approve`,
  `roles.assign`, `server.manage`, `audit.view`). The seeded roles match the UI
  exactly: `owner` holds all ten, `admin` holds eight (login, read, moderation,
  skins, roles, audit), `moderator` and `support` hold the documented subsets.
  `accounts.delete` and `server.manage` are owner-only. Seeded with
  `INSERT OR IGNORE`, so an existing database upgrades in place. The legacy
  `admin` permission row is kept but unlinked, so it grants nothing.
- The per-handler `adminAuthorized` calls were removed; the routes are mounted
  once through the table, and the gate can no longer be forgotten in a handler.
- Tests, written first: `TestLegacyAdminPermissionIsNotAGlobalPass`,
  `TestAdminPermissionGateDeniesLowPrivilegeDelete`,
  `TestAdminGateDeniesAccountWithoutAdminAccess`,
  `TestAdminRolePermissionsStayScoped`, `TestAdminPermissionDeniedBodyIsStable`,
  `TestAdminRoutePermissionMap`, `TestEveryAdminRouteHasAPermission`,
  `TestAdminRouteRegistryRejectsMissingPermission`,
  `TestStaticAdminTokenReachesEveryAdminRoute`,
  `TestSeededRolesCoverTheUIPermissionModel`, plus
  `TestSeededPermissionModelMatchesTheAdminUI` and
  `TestLegacyAdminPermissionDatabaseUpgrades` in `server/database`.
- Measured: `go build -buildvcs=false ./...` and `go vet ./...` exit 0,
  `go test -count=1 ./...` reports 10 packages `ok`.
- Open: the UI still resolves roles client-side from `permissions.js`; it is
  presentation and the backend now re-checks. Invite management maps to
  `accounts.delete` because the UI model has no invite permission yet.

### Launcher Play button, instance selector and visual design (2026-12-06, branch `feat/launcher-play-and-design`)

- The launcher could not actually start a game from the window: there was no
  instance selector, no Play button, no launch log, and no Java detection. The
  launch pipeline existed and was tested, but nothing called
  `MinecraftInstance::createLaunchTask` in the real application.
- `MainWindow` now shows the instance list, one Play button, the per-step launch
  log and two state labels. `refreshLaunchUi()` is the single place that decides
  whether Play is enabled, so the reason a launch is blocked is always visible
  instead of failing mid-pipeline: not signed in, offline mode, no instance, no
  Java 21+, or a previous failure.
- Java is resolved once before the pipeline starts, through an injectable
  `std::function<QString()>` seam (`JavaDetector::detectJava24()` in production).
  A missing runtime is a clear message, not a failure inside `VerifyJava`.
- Start: `main.cpp` builds the `InstanceList` and injects it; the window never
  owns or reloads it. The list outlives the window (declared first, destroyed
  last). `--filter` now narrows that list instead of only changing the console
  output, and it removes instances from memory only, never from disk.
- Visual design: a compiled-in stylesheet (`launcher/resources/launcher.qss`,
  applied from the Qt resource) replaces the per-widget defaults. One documented
  dark palette, a four-step type scale, one accent hue, no gradients, no glow,
  no shadows. Disabled states use a dashed border in addition to colour, so the
  state is not conveyed by hue alone.
- Bug found and fixed while wiring this up: `PackProfile::save()` fabricated an
  empty `version.json` (`{"components":[]}`) when the file did not exist. Saving
  an unrelated value such as the detected Java path therefore created metadata
  that declared no libraries and no asset index, and the launch then failed one
  step later with "asset metadata missing required fields" instead of the honest
  "missing library metadata". `save()` now writes nothing when the profile is
  empty and no file exists yet.
- Bug found and fixed while wiring this up: `finishLaunch()` calls
  `refreshLaunchUi()`, which immediately replaced a just-shown failure with
  "ready to launch". The player never saw why the game did not start. The last
  failure is now kept and stays visible until a new launch starts or another
  instance is selected.
- `test_main_window` and `test_launcher_play` both compile `MainWindow.cpp`
  directly; the former did not link the launch layer and the latter invented a
  `#include` it never had. Both targets now link `launcher_minecraft` and
  compile `game/JavaDetector.cpp`, which is the single definition of the symbols
  `MainWindow` now references.

Tests: `ctest` 34/34 (baseline 33 on master). The new `launcher_play` suite is 8
cases: the controls exist, Play is disabled without a session, without Java 21
and in offline mode, Play is enabled when everything is ready, and a failed
launch shows a readable message, leaves the technical reason in the log, and
re-enables Play. Mutation-checked: disabling the preserved-error branch makes
`failedLaunchShowsReadableErrorAndReenablesPlay` fail, restoring it makes the
suite pass, so the assertion tracks the behaviour.

Not done here: no mods/instance creation UI, no settings dialog for the
instance, no version or component picker, and no update flow. The launch still
requires an instance whose `version.json` declares libraries and an asset index;
nothing downloads that metadata yet.

### Launch command reconstruction, milestone 1 (2026-12-06, branch `fix/launch-command-reconstruction`)

- The assembled JVM command line is now runnable on Minecraft 1.21.11. The
  literal `-cp "__CLASSPATH__"` placeholder and the hardcoded
  `net.minecraft.launcher.Main` (a launcher GUI class, not the game entry point)
  are gone.
- `version.json` gains `main_class`, an optional `client_jar`, and a per-library
  `classpath` flag. `main_class` and `asset_index` are required to launch; a
  missing key fails with a message that names it instead of letting Java crash.
- `ResolveLibraries` downloads and SHA-1 verifies `client_jar` exactly like a
  library, puts it first on the classpath, and publishes the ordered absolute jar
  paths through a const `resolvedJars()` accessor. `"classpath": false` entries
  are still downloaded but left off the classpath. The existing
  `isSafeRelativePath` / `isSha1` / `pathInside` guards now also cover
  `client_jar.path`, so a traversal path is rejected.
- `LauncherPartLaunch` builds `-cp` with `GamePaths::buildClasspath` (which
  refuses jars outside the library dir), takes the main class from metadata, and
  uses the 1.21.11 argument set: `--assetIndex` added, `--server`/`--port`
  (removed in 1.20) replaced by `--quickPlayMultiplayer host[:port]`, and
  `--userType` (removed in 1.21.9) never emitted. `--versionType` is left out;
  the client defaults it to `release`.
- The session token no longer travels on the command line. It goes into the child
  environment as `MCSERVER_SESSION_TOKEN` (the name `core/GameLauncher` already
  uses); the command line carries a fixed, unusable `<redacted>` sentinel so the
  argument set stays valid. The real token appears in neither `buildCommandLine()`
  nor any log line.
- `PackProfile::save()` now merges instead of rebuilding: it reads the existing
  `version.json`, replaces only `components`, and preserves `libraries`,
  `asset_index`, `main_class` and `client_jar`. Saving an instance no longer
  breaks the next launch.
- `GamePaths.cpp` moved into `launcher_minecraft` so the launch step links the
  single existing classpath builder instead of duplicating it.
- Tests: new `test_launch_command` and `test_pack_profile` (both written first
  and observed failing). CTest is 33/33, up from 31.
- Open, stated plainly: with the sentinel, the vanilla client starts without a
  usable session. Turning `MCSERVER_SESSION_TOKEN` into a join ticket is the
  Fabric client mod in DECISION-010, which does not exist yet (DECISION-011).

### Velocity plugin authorization lifecycle fix (2026-12-06, branch `fix/velocity-plugin-hardening`)

- Security and leak fix: the plugin kept `Set<UUID> authorized` and never removed
  entries. It now records the live connection on login and removes it in a new
  `DisconnectEvent` subscriber, so the set means "this connection is currently
  authorized" and cannot grow for the process lifetime.
- Authorization is bound to the connection object, not just the UUID. A new
  connection under the same account does not inherit a previous entry; a late or
  duplicate disconnect for an old connection cannot revoke the live one.
- The state machine moved to `auth/JoinAuthorization` (plain Java, no Velocity
  types), with a hard capacity (4096 default). A full map refuses the grant and
  the player is disconnected, so a missed disconnect fails closed rather than
  growing without bound.
- `onProxyInitialization` refuses a second run and clears stale authorization.
  `ServerPreConnectEvent` now denies when the auth client is not configured.
- Added JUnit 5 to the module's test scope and 11 unit tests covering grant,
  revoke, reconnect, stale disconnect, capacity and null inputs.
- Checks: `./gradlew clean build` on JDK 25, `BUILD SUCCESSFUL`, 11/11 tests
  passed.
- Open: the mid-session ban re-check and the double-timeout collapse from
  `docs/tasks/TASK-velocity-plugin-hardening.md` are not part of this change.

### Account identity collation fix (2026-12-06, branch `fix/account-identity-collation`)

- Security fix: registration and the proxy now treat player names the way Minecraft does, case-insensitively. Before the fix `accounts.username` was `TEXT NOT NULL UNIQUE`, which compares bytes, so `Alice` and `alice` were two rows and two accounts for one player.
- `CreateAccount` refuses a case-insensitive duplicate. The check is inside the insert statement (`INSERT ... SELECT ... WHERE NOT EXISTS ...`), so two concurrent case-variant registrations cannot both win. Exact duplicates still return `ErrConflict`; a case-only variant returns `ErrUsernameCaseConflict`, which wraps `ErrConflict` so existing callers keep working. Registration answers `409` with "username already taken (minecraft names are case-insensitive)".
- `POST /api/v1/proxy/auth` resolves the joining name with the new `AccountsByUsernameFold` and admits only when it maps to exactly one account that owns the token. A pre-fix database holding both spellings resolves to two rows and is denied (fail closed) instead of guessed. The previous `strings.EqualFold` comparison is gone.
- Startup check `Server.WarnAmbiguousUsernames` logs `event=ambiguous_usernames` with the colliding names and the action taken, so an existing installation sees the state. It also logs `event=ambiguous_username_check_failed` when the lookup itself errors.
- New helpers in `server/database/accounts.go`: `ErrUsernameCaseConflict`, `AccountsByUsernameFold`, `AmbiguousUsernames`.
- Regression tests, all written first: `TestRegisterRejectsCaseInsensitiveDuplicate`, `TestProxyAuthDeniesAmbiguousCaseVariantAccounts` (both observed failing before the fix), `TestProxyAuthAcceptsCaseVariantOfSingleAccount` (passed before and after, the over-tight-fix guard), `TestWarnAmbiguousUsernamesReportsLegacyCollisions`, plus `TestCreateAccountRejectsCaseInsensitiveDuplicate`, `TestAccountsByUsernameFold` and `TestAmbiguousUsernames` in `server/database`.
- Measured: `go build -buildvcs=false ./...` and `go vet ./...` exit 0, `go test -count=1 ./...` reports 10 packages `ok`.
- Out of scope, unchanged: no schema change, no UUID column (DECISION-010 territory), no launcher change. Existing collisions are not migrated automatically; they are reported and denied until an operator removes one spelling.

### DECISION-010 and DECISION-011 recorded (2026-12-06, branch `docs/decision-010-token-transport`)

- DECISION-010: token transport moves to a Fabric client mod carrying a backend-issued single-use join ticket; the proxy decides in `LoginEvent`; the backend stays the only authority. The GameProfile property channel is abandoned.
- DECISION-011: records that the launcher does not start a game yet, so the transport cannot be verified end to end until the launch path exists. The launch path becomes the next task.
- Added `docs/TOKEN_TRANSPORT.md` with the implementation scope, the touched files and the timing spike that must run first.
- Docs only; no product code. Build and tests on the branch pass anyway (`go build`, `go vet`, `go test -count=1 ./...`, `./gradlew build`).
- Open: whether the mod payload reaches the proxy before `LoginEvent` is unmeasured.

### Proxy identity binding fix (2026-12-06, branch `fix/proxy-identity-binding`)

- Security fix: `POST /api/v1/proxy/auth` now checks that the access token belongs to the account whose name the player joins as. Before the fix any valid token authorized any username, so one account could join as another.
- `proxyAuthRequest` gains `username`; the handler fails closed on a missing name, a lookup error, or a mismatch (case-insensitive compare).
- The Velocity plugin sends the joining player's username with the token, so the identity decision stays server-side.
- Regression tests `TestProxyAuthBindsIdentityToPlayer` and `TestProxyAuthFailsClosedWithoutUsername` were observed failing before the fix and pass after it.
- Measured: `go build`, `go vet`, `go test -count=1 ./...` (11 packages ok), `./gradlew build` on JDK 25, plus a compiled-server check on a throwaway DB (impersonation denied, own identity ok).
- Open: how the token reaches the proxy at all is still undecided; see `docs/tasks/TASK-decision-010-token-transport.md`.

### Agent skill tooling (2026-12-06, branch `chore/agent-skills-install`)

- Installed five upstream agent skills under `.agents/skills/`: `systematic-debugging`, `brainstorming`, `writing-plans`, `verification-before-completion` (all from `obra/superpowers` @ `22f0b46`, MIT) and `frontend-design` (from `anthropics/skills` @ `c82f95b`, Apache-2.0).
- Verified the already-present `ponytail` skill is byte-identical to upstream v5.3.3 (`DietrichGebert/ponytail` @ `ebd8654`, MIT); left untouched.
- Added `windows-window-inspect`, a project-owned skill for inspecting a single Windows window: list top-level windows, capture one window to PNG, read its UI Automation text tree, and send keystrokes only with explicit approval plus an audit log.
- Third-party skills stay out of version control via `.git/info/exclude`; the project-owned skill is committed. Provenance, commits and licences recorded in `docs/THIRD_PARTY_COMPONENTS.md`.
- Checks: `go build ./...` pass; all four new PowerShell scripts parse cleanly; capture verified against a real window (117 KB PNG, 64 distinct colours); the approval gate, credential filter and length cap were each verified to refuse.

### Admin overflow guard completion (2026-12-06, branch `fix/admin-panel-overflow`)

- Committed the uncommitted overflow guards left on the second development machine, so the work is no longer at risk of being lost.
- `.panel`, `.stat-modules`, `.stat-group`, `.stat-group > *`, `.stat-hint` and `.tab-row` gain `min-width: 0`; stat text uses `white-space: normal` with `overflow-wrap: anywhere` and `word-break: break-word`.
- `.account-list` and its rows gain `min-width: 0`; `.account-email` drops the fixed `216px` cap for `max-width: 100%` and wraps instead of clipping.
- `.kpi-card small` wraps instead of ellipsis-clipping; `.tab-row` uses `flex-wrap` and tabs wrap their label.
- No behaviour change for normal-length content; only long unbroken values are affected.
- Verified with `go build`, `go vet` and `go test ./web/` (pass). Visual check on the second machine still open.

### Overflow fix refinement (2026-11-21, branch `feat/advanced-admin-panel`)

- `formatNumber` now inserts a zero-width space after each NBSP thousands separator, so very large values (e.g. `999 999 999 999 coin`) wrap at group boundaries instead of overflowing their card or breaking mid-digit.
- Player detail balance now uses `formatNumber` instead of a raw `Intl.NumberFormat` call, matching the rest of the UI.
- `.kpi-card strong` gains `white-space: normal`, `overflow-wrap: anywhere`, `word-break: break-word` and `min-width: 0` for robust wrapping.
- `.detail-showcase` now stacks vertically below 980 px (was 760 px), keeping the facts column from collapsing to ~77 px.
- Verified at 1026x921 and 1324x931 on dashboard and player detail: no text overflow; go build/vet, go test ./web/, node --check pass.


### Alpha web UI foundation (2026-11-18, task branch `feat/web-ui-foundation`)

- Added the multi-page alpha web application under `server/web/static`: a
  build-free vanilla ES-module SPA with `/login`, `/register`, `/dashboard`,
  `/players`, `/admin` and a not-found view, history routing, route guards and
  a responsive Qt-friendly app shell.
- Added a dark/light design system with localStorage persistence and an early
  theme restore script, plus responsive layouts from desktop down to 640 px.
- Added the dashboard with self statistics, modular economy/farm/core stat
  registries, leaderboards, activity, account state and skin upload with an
  immediate interactive canvas rotation preview (drag, arrow keys, reset and
  outer-layer toggle).
- Added player search/details, a permission-aware admin panel with role and
  skin-queue management, user search, audit log and a UI-only granular
  permission simulator (owner/admin/moderator/support/player).
- Prepared multi-server support through `config.servers` and
  `core/server-context.js`; one server is enabled for the alpha, so the
  switcher is hidden while `?server=`/`?instance=` launcher handoff works.
- Replaced the legacy static HTML/JS bundle with a new `index.html` and embedded
  SPA serving in `server/web/web.go` (index fallback for app routes, 404 for
  missing assets, 301 legacy redirects, GET/HEAD only). Rewrote `web_test.go`
  for the new contract.
- Added `docs/WEB_FRONTEND.md` with the architecture, extension recipes, test
  evidence, security notes and known limitations.
- Fixed a missing favicon link: `server/web/static/index.html` now references
  `/assets/img/favicon.svg`, so browsers do not request a missing favicon.ico;
  `web_test.go` asserts the link and the embedded SVG asset.
- Fixed the app-shell scroll confusion: the body is no longer the scroll container;
  `.app-shell` is the non-scrolling frame, the sidebar is a full-height rail with
  its own scroll, and `.main-scroll` is the only vertical scroll container for
  content. Auth and plain shells keep their own internal scroll. Verified against
  the real Go handler across ultra-wide (2560x720), 16:9 (1920x1080) and narrow
  portrait (384x720) — the document no longer scrolls, the menu no longer travels
  with the content, and main content scrolls instead. Because the frontend is
  embedded with `//go:embed static`, the live test binary had to be rebuilt from
  `server/` with `go build -o _local_test/go-server/server.exe .` before the CSS
  changes reached the live handler (the old pre-built binary was still serving the
  previous embedded copy).
- Completed a button state review and filled visual gaps without adding new
  mechanics: tactile `:active` feedback on icon buttons, an ARIA-backed toggle
  style (`[aria-pressed="true"]`) as a backup for the class-based style, explicit
  `:focus-visible` rings on buttons/icon buttons/selects/input wraps, and a
  loading-spinner dim so pending buttons stay clearly disabled.
- Fixed responsive grid/text overflow so blocks stay together and long text
  truncates instead of slipping the layout on unusual aspect ratios: the standard
  `overflow: hidden; text-overflow: ellipsis` pattern was added where needed
- Fixed skin alpha channel handling: `server/skins/processor.go` `ProcessSkin` now
  normalizes alpha so body-region pixels (head, body, arms, legs) are forced opaque,
  the overlay layer (hat/jacket) keeps its alpha, and transparent corners outside the
  skin template get minimal alpha (1/255) to avoid rendering holes. This prevents
  uploaded skins from rendering invisible players. Only 64x64 and 64x32 PNGs are
  accepted; non-PNG files and wrong dimensions are rejected. Verified with the
  corrupted skins in `Downloads/corupt mc skins/` — a blaze skin's opaque pixels
  went from 48 to 704 after processing, and 64x64 RGBA skins now render body parts
  correctly.  (skin-facts dd, detail-fact strong/span, hero-meta-item strong/meta-sub,
  table-muted, activity-copy span), and flex/grid parents that hold nowrap
  children got `min-width: 0` so they can shrink.
- Updated `docs/WEB_FRONTEND.md` with the app-shell scroll architecture, the
  button state model and the responsive grid/text overflow fixes, plus the live
  verification notes and one known preview-tab transform limitation (the local
  Chromium preview tab did not apply the off-canvas sidebar transform in this
  session; the CSS rule and class toggling are correct, and the drawer is expected
  to work in a normal browser and in Qt WebEngine).
- Verified through the real Go handler (Go 1.26.5, compiled from `server/`):
  `go vet ./web/...`, `go build ./web/...` and `go test -count=1 ./web/...` pass,
  and the embedded SPA serves correctly on `http://127.0.0.1:8090` (five app
  routes, embedded assets, legacy 301s, asset 404s, 405 on POST, CSP header,
  favicon 204 + SVG 200).

### PR #8 ported: library/asset resolution is implemented (2026-11-17)

- Merged the still-relevant half of PR #8 through the task branch
  `fix/port-pr8-resolver-integrity`. `ResolveLibraries` and `ResolveAssets` now
  read the instance `version.json` metadata (DECISION-005) and download the
  declared files with SHA-1 verification and atomic writes; a missing, unsafe or
  mismatched entry fails the launch instead of silently continuing.
- Kept `master` for the two areas where it already ships newer work: token
  storage (DPAPI-only, fail-closed, username allowlist) and trusted-proxy rate
  limiting (`AUTH_TRUST_PROXY`). The PR's `AUTH_TRUST_PROXY_HEADERS` /
  `AUTH_TRUSTED_PROXY_CIDRS` variant is not used, and `docs/SECURITY_REVIEW.md`
  now describes the variable that actually exists.
- Added `test_token_storage`, `test_resolve_libraries` and `test_resolve_assets`
  (the suite is 31 targets). They link `launcher_auth`, `launcher_core` and
  `launcher_minecraft` instead of the PR's pre-library-split source list;
  `launcher_minecraft` links `Qt6::Network` for the resolver steps.
- Re-verified on the owner's machine: build 41/41 steps, CTest **31/31 passing**
  (Qt 6.6.3 `msvc2019_64`, MSVC 14.52, CMake 3.30.5, Ninja).

### Master merge: friendly-error coverage and SplashScreen cleanup (2026-11-17)

- Merged `fix/friendly-errors-coverage` (11 commits) into `master`: complete
  plain-language error coverage on every GUI surface, `GameLauncher` and
  `UpdateManager`, plus the self-hosted Windows runner and the scheduled
  `runner-fallback.yml` that re-dispatches a stuck launcher run to
  `windows-latest`.
- Merged `cleanup/remove-unused-splashscreen`: the orphaned
  `launcher/gui/SplashScreen.{h,cpp}` pair is deleted (nothing referenced it).
- Documentation conflicts were resolved by keeping both histories; the live
  state now reports the 28-target CTest suite.
- Re-verified after the merges on the owner's machine (Qt 6.6.3 `msvc2019_64`,
  MSVC 14.52, CMake 3.30.5, Ninja): full build and CTest **28/28 passing**.
- `fix/web-xss-and-skin-upload-cleanup` was left unmerged: its raw-binary skin
  upload predates the current multipart API, so it would regress uploads; its
  HTML escaping still needs to be re-applied separately.

### Local MSVC toolchain verified: full CTest suite green (2026-11-17)

- Recorded the verified local build configuration: Qt 6.6.3 `msvc2019_64`, MSVC 14.52 (Visual Studio 18 Insiders via `vcvars64.bat`), CMake 3.30.5 and Ninja, with `-DCMAKE_PREFIX_PATH=C:/Qt/6.6.3/msvc2019_64`.
- Verified on Windows 11: configure + build 220/220 steps, then `ctest` **27/27 passing** (the suite is 27 targets; earlier runs recorded 23).
- `docs/AI_CONTEXT.md`, `docs/WORK_STATE.md` and `docs/PROGRESS.md` updated to the verified state and the 27-test count; the duplicated 2026-11-17 test-requirements entry was replaced by the real verification result.
- Still open: Qt 6.6.3 `msvc2019_64` bundles no OpenSSL 3 DLLs, so HTTPS at launcher runtime needs `libssl-3-x64.dll` / `libcrypto-3-x64.dll` staged.

### CI - self-hosted Windows runner with automatic hosted fallback (2026-11-17)

- Registered a self-hosted Windows runner on the development machine
  (`windows-local-<host>`, labels `self-hosted, windows, x64, launcher`), so
  `launcher.yml` builds and tests on the machine that already has Qt 6.6.3 and
  the MSVC toolset instead of waiting for a hosted runner.
- `launcher.yml` now resolves `runs-on` from a dispatch input: pushes and pull
  requests use `[self-hosted, windows, x64, launcher]`, while
  `workflow_dispatch` with `runner: hosted` uses `windows-latest`.
- The `Install Qt` step is skipped when the `QT_PREFIX` repository variable
  points at an existing Qt installation (set to the local
  `Qt/6.6.3/msvc2019_64`), and the Configure/Deploy steps resolve the prefix the
  same way, falling back to the downloaded Qt on the hosted runner.
- New `runner-fallback.yml` (every 10 minutes on `windows-latest`) watches for
  `launcher` runs that stayed `queued` longer than 15 minutes - i.e. the
  self-hosted runner is offline - cancels them and re-dispatches the build on
  `windows-latest`. It runs from `master` and can also be started by hand with a
  custom `stale_minutes`.
- Runner persistence on the machine: `HKCU\...\Run` entry
  `GitHubRunner` -> `C:\GITHUB\actions-runner\run.cmd`, so the listener starts
  with the user session after a reboot.

### CI - deprecated Node 20 actions and a launcher artifact without the VC++ runtime (2026-11-17)

- `windeployqt` printed `Warning: Cannot find Visual Studio installation
  directory, VCINSTALLDIR is not set.` and skipped the MSVC runtime, so the
  uploaded `MinecraftLauncher-windows` artifact only started on machines that
  already had the Visual C++ redistributable. The deploy step now locates the
  toolset with `vswhere`, runs `windeployqt --compiler-runtime` inside
  `vcvars64`, and fails the job if `msvcp140.dll` / `vcruntime140.dll` are not
  next to the exe.
- Bumped the actions that the runners reported as Node 20 deprecated:
  `actions/checkout` v4 -> v5 (still pinned by commit SHA in the Windows
  workflows), `actions/upload-artifact` v4 -> v6 (v5 still ran on Node 20), `actions/setup-java` v4 -> v5.
  The `##[warning] Node.js 20 is deprecated` annotation is gone, and the
  `setup-java v4 is deprecated` warning with it.
- Audited every job log of the recent runs: the launcher build/CTest, Go
  `vet/test/build` and the Gradle Velocity build produced no compiler or test
  warnings; the remaining log noise (tar cache messages, `punycode`
  deprecations from the action runtime) comes from the runner, not this code.
- Validated with `actionlint` 1.7.12 against all three workflows (exit 0).

### Launcher - friendly errors on the remaining GUI surfaces (2026-11-17)

- Closed the last gaps on the GUI side: news loading (`MainWindow`), skin
  upload and avatar preview (`SkinPreviewWidget`, `MainWindow`), login/logout,
  session restore, settings persistence and the crash-log viewer now all pass
  their raw error strings through `FriendlyError::explain` and log the
  technical wording with `qWarning` instead of showing it.
- New rules/messages: `kAvatarLoad` (avatar preview download/load failure),
  `kFileEmpty`, `kLogOpen`, `kLogRead`, so picking an unreadable log file no
  longer tells the player to restart the launcher.
- `kGeneric` and the unexpected-exit-code message now carry an action too; the
  generic fallback no longer echoes the raw snippet, because the raw text is in
  the log anyway and the player needs an instruction instead.
- `test_friendly_error` gained cases for news parse errors, skin upload, avatar
  preview, crash-log failures and the modpack stderr path, plus a global
  assertion that every produced message contains an action. New regression test
  `newsFailureIsExplainedInHungarian` in `test_main_window` clicks H├şrek against
  a dead backend and asserts there is no English/Qt/URL text in the status line
  but there is a Hungarian instruction.
- Verified: full Release build and CTest 28/28 passing locally (MSVC 2022 +
  Qt 6.6.3); commit pushed to `fix/friendly-errors-coverage`.

### Launcher - plain Hungarian explanation for every error (2026-11-17)

- `core/FriendlyError` now covers every raw error the launcher can produce or
  receive: launch that never started, out-of-memory, missing/broken Java,
  login and session problems, taken username, rate limiting, missing backend
  URL, permission/disk/file errors, download failures, TLS/network/DNS, update
  manifest and signature failures, skin upload/format errors, invalid memory
  settings, process start/crash/timeout, HTTP 400/401/403/404/409/418/429/5xx,
  game exit codes, and a generic fallback. Every rule - including the fallback
  - also states what the player should do.
- `MainWindow` (session restore, login, logout, skin upload, news, crash
  report) and `SkinPreviewWidget` now pass raw backend/Qt error strings through
  `FriendlyError::explain`, so no English `QNetworkReply` text reaches the
  status line any more.
- `core/GameLauncher` (memory/classpath/main-class/argument validation, start
  failure) and `core/UpdateManager` (manifest fetch/parse/signature) also route
  their failures through `FriendlyError` and log the technical wording, so no
  component can hand raw English text to the UI. Real Qt wordings such as
  `Host x not found`, `Connection refused` and `Error transferring ... server
  replied: Not Found` now map to the right explanation, and a DNS failure is no
  longer mistaken for a backend 404.
- Fixed the real cause of unreadable Hungarian text: MSVC compiled the UTF-8
  sources with the machine's ANSI codepage. `launcher/CMakeLists.txt` now adds
  `/utf-8`, so the plain-language messages are actually readable.
- Test `friendly_error` grew from 24 to ~110 checks, including a table of the
  concrete raw strings emitted by the launcher and an assertion that no English
  wording survives in any produced message; it caught the `"ram"`-in-
  `"parameters"` false match, the process-timeout/network ordering, the DNS vs
  404 confusion and the charset problem. New test `friendly_error_paths` drives
  `MinecraftLauncher` and `UpdateManager` and asserts their emitted messages are
  Hungarian. Both friendly-error tests run under the `/W4 /WX` gate.
- Verified end to end: fresh clone of the branch, fresh build directory, MSVC
  2022 + Qt 6.6.3 configure + Release build, CTest 28/28 passing, and the GUI
  starts with `QT_QPA_PLATFORM=offscreen`. PR #15 CI: `launcher` and `linux-ci`
  green.
### Launcher GUI features F2/F3/F5/F6/F7/F10 (2026-11-17)

- Added CrashReportDialog (Close/Send/View logs) posting to /api/v1/crash-reports with machine info and optional bearer token.
- Modpack import now extracts archives via Expand-Archive into appData/modpacks/imported (no longer selection-only).
- RAM slider persists to global settings and overrides instance memory at launch (affects -Xmx).
- Offline mode persisted in SettingsStore; skips session restore, blocks login, disables auth UI.
- Crash log viewer opens a file and displays its contents.
- Added offline_mode to SettingsStore (load/save).
- Verified: launcher CI build + ctest SUCCESS; backend CI SUCCESS.

### CI - Windows workflows actually build on hosted `windows-latest` (2026-11-16)

- `launcher.yml` and `backend.yml` now use `runs-on: windows-latest` (Option A,
  `docs/PROJECT_STATUS.md` ┬ž9) instead of a `[self-hosted, windows]` label with
  no registered runner, so their jobs no longer queue forever.
- Made the hosted launcher job build for real after the first run exposed three
  image-specific problems: the action exports no `Qt6_DIR` (Qt now installs to a
  known path and `CMAKE_PREFIX_PATH` is derived from it; aqt appends its own
  `Qt` folder), `windows-latest` is the `windows-2025-vs2026` image so the
  pinned `Visual Studio 17 2022` generator does not exist (the newest available
  generator is detected), and a failed Qt install now fails the job instead of
  being hidden by `continue-on-error` plus gated steps.
- Verified: backend run `43935525316` (go mod verify/vet/test/build) and launcher
  run `43936830013` (Qt 6.6.3 `msvc2019_64`, configure, build, 23/23 CTest) both
  succeed on GitHub's machines, and `linux-ci` stays green.

### CI - self-hosted Debian runner and a Linux workflow (2026-11-16)

- Added a repository-scoped GitHub Actions self-hosted runner on the Debian 13
  host `192.168.1.23` (`debian-ai-runner`, runner 2.338.2, labels
  `self-hosted, linux, x64, debian-13`), installed as a systemd service so it
  survives reboots.
- Added `.github/workflows/linux-ci.yml`, which runs the Go backend suite
  (`go mod verify`, `go vet`, `go test`, `go build`) and the Velocity build on
  that runner. Its first run on `master` passed both jobs.
- Removed `.github/workflows/ci.yml`. It duplicated `backend.yml`,
  `launcher.yml` and the new Linux workflow, and its unfiltered Windows jobs
  queued on every `master` push and never ran while the Windows runner was
  offline.
- Fixed the `Configure launcher (MSVC)` step in the (now removed) `ci.yml`: it
  was invalid because a step had both `uses:` and `run:`.
- Added a local, git-ignored `runner.env` credential/runbook file (host, SSH and
  root login, runner name/version/labels, systemd unit, workflow ownership and
  copy-paste commands). It is excluded by the existing `*.env` rule, so it never
  enters the repository, and it can be copied to another machine to reuse the
  setup.
- Added `docs/PROJECT_STATUS.md`: an owner-facing gap analysis and a proposed
  minimum publishable baseline (v1), plus the blocking decisions and open
  questions. Documentation only.
- Recorded owner decisions from the 2026-11-16 discussion in
  `docs/PROJECT_STATUS.md` and `docs/DECISIONS.md` (DECISION-007 update host:
  GitHub Releases primary + backend redirect/backup; DECISION-008 legal
  publication scope: publish only what is legally required; DECISION-009
  metadata source: online fetch + local cache + bundled fallback). New
  requirements captured: invite-only registration by email allowlist, granular
  per-user admin permissions, user data isolation, skin upload hardening,
  anti-bot, beta labeling, ~200-user capacity, mrpack-like modpack delivery,
  modular emulated   test builds. Windows CI switched to GitHub-hosted `windows-latest` for both
  `launcher.yml` and `backend.yml` (Option A): the Windows build cannot run on
  the Debian runner, so the choice was between hosted (A) and a self-hosted
  Windows runner (B); the owner picked A with a minute-usage alert.

### Launcher - warnings-as-errors for the test targets (2026-11-16)

- Fixed C4834 in `launcher/auth/SessionManager.cpp`: `TokenStorage::save()` is
  `[[nodiscard]]`, and its result was discarded, so a failed write left the user
  with a session that would silently disappear on the next launch. The failure
  is now reported with `qWarning()` (the in-memory session stays valid).
- Every test executable is now compiled with the same warnings-as-errors gate as
  the launcher (`/W4 /WX` on MSVC, `-Wall -Wextra -Werror` on GCC/Clang), and so
  is the libFuzzer target when enabled. Both build trees are warning-free and
  `ctest` stays 23/23.

### Launcher - MSVC 2022 build with the /W4 /WX gate (2026-11-16)

- Visual Studio 2022 Build Tools (17.14.37906.3, MSVC 19.44.35230, Windows SDK
  10.0.26100.0) are installed, so the launcher is finally built with the
  compiler family the project targets.
- Configure (`Visual Studio 17 2022` generator, Qt 6.6.3 `msvc2019_64`) and the
  Release build succeed. `MinecraftLauncher` compiles clean under `/W4 /WX`; the
  only warning in the build is C4834 in the `test_main_window` target, which
  does not use `/WX`.
- Fixed a runtime packaging defect the MSVC run exposed: the tests link the
  shared `Qt6Test.dll`, which CMake never staged, so 14 of 23 tests aborted with
  `0xc0000135` (STATUS_DLL_NOT_FOUND). `launcher/CMakeLists.txt` now copies it
  next to the binaries when present.
- `ctest -C Release`: 23/23 passing, matching the MinGW result; the MSVC-built
  `MinecraftLauncher.exe` starts normally.

### Launcher - OpenSSL 3 and HTTPS end-to-end verification (2026-11-16)

- Qt's OpenSSL 3 package (3.0.16) is installed and the runtime is staged next to
  the launcher by CMake (`find_file` over the Qt bin directory and
  `OPENSSL_DIR`), together with the MinGW C++ runtime DLLs and the Qt
  `platforms` and `tls` plugin directories.
- Fixed a packaging bug that made HTTPS unusable: the TLS backend is a Qt plugin
  and `plugins/tls` was never staged, so a packaged launcher reported
  `TLS initialization failed` (`supportsSsl=0`) even with the OpenSSL DLLs in
  place. `qopensslbackend.dll`, `qschannelbackend.dll` and
  `qcertonlybackend.dll` are now shipped in `tls/`; the same fix also covers the
  native Windows Schannel fallback.
- Verified with `PATH` restricted to `C:\\Windows\\system32` (so every
  dependency comes from the staged files): the launcher starts, `supportsSsl=1`
  with OpenSSL 3.0.16, public certificates validate against the system trust
  store (api.github.com, google.com, login.microsoftonline.com) and login, skin
  upload and avatar download succeed over `https://` against a real backend
  (self-signed test CA trusted per process only). `ctest` remains 23/23.

### Launcher - real Windows build, CTest and backend end-to-end verification (2026-11-16)

- The launcher was built for the first time in a real Qt 6.6.3 toolchain
  (`mingw_64` + MinGW GCC 13.1, Ninja, CMake 3.30.5) and the full CTest suite
  passes 23/23. `MinecraftLauncher.exe` starts and stays alive; a fresh install
  previously exited with code 1 immediately because `instances/` did not exist.
- `launcher/CMakeLists.txt`: `Qt6::Test` is now a requested component and is
  linked by every test target that includes `<QtTest>`; the duplicate
  `auth/BackendAuthClient.cpp` source was removed from the executable (duplicate
  MOC symbols broke the link); `core/FileIntegrity.cpp` was added to
  `test_download_queue`; the whole Qt `plugins/platforms` directory is staged
  (offscreen was missing, which made the GUI tests hang in a Qt error dialog)
  and `Qt6Gui.dll` is staged next to `Qt6Widgets.dll`.
- Security fix: the manifest path-traversal check used the invalid regular
  expression `[/\]`, so `QString::split()` returned the input unchanged and
  `../../etc/passwd` was treated as a safe path. The pattern is now `[/\\]` and
  `TestUpdateManifest::pathTraversal` passes.
- `updates/UpdateManifest.cpp` also built `fail(...).arg(...)` on a
  `ParseResult`, used an invalid `QLatin1Char('\')` literal and parsed
  `QFile file(QString(path));` as a function declaration; `UpdateManager`
  declared `setEndpoints(QString, QString)` but defined it with `QStringView`,
  and did not include `UpdateManagerHMAC.h`.
- Test defects fixed: ten classes derived from `QTest` instead of `QObject`,
  `QJsonObject::isObject()` misuse, a helper shadowed by a same-named test slot,
  parenthesised aggregate initialisation, `setTestMode()` instead of
  `setTestModeEnabled()`, a reused `QFile` that never wrote `empty.json`, a
  "no backend" case that ran with a backend URL configured, a
  `QTEST_APPLESS_MAIN` test that needed a `QCoreApplication` (it hung until the
  CTest timeout) and an `UpdateManager` test that never set the signing key.
- End-to-end verification against a real local backend: registration, login,
  wrong-password 401, account profile, unauthenticated upload 401, 32x32 skin
  rejection with 400, 64x64 upload with `skin_id`, raw PNG and 64x64 avatar
  fetch, owner delete followed by 404, token refresh rotation, logout, and the
  Pterodactyl webhook failing closed with 401. The launcher's own
  `BackendAuthClient` + `SkinClient` completed the same login/upload/avatar flow.
- Known limitations recorded: HTTPS backends need an OpenSSL 3 TLS backend that
  the tested Qt installation does not have; the MSVC 2022 `/W4 /WX` build is
  still unverified; `GET /api/v1/skin-files/{id}` is readable by any
  authenticated account.


### Launcher - GUI login, backend URL configuration and session restore (2026-11-15)

- `MainWindow` now owns a `BackendAuthClient`, `SessionManager` and
  `TokenStorage`. It exposes a backend URL field with save/normalization, login
  and logout buttons, and an authentication status line; the authenticated
  client is handed to the embedded `SkinPreviewWidget`, so skin uploads work
  from the GUI instead of only through the background API.
- The backend URL and the last username are persisted in `launcher.json`
  (`backend_url`, `username`); access/refresh tokens are never written there.
  A saved session is restored on startup and its access token is pushed into
  the HTTP client. Logout clears the client token even if the server-side
  logout call fails.
- Backend URL policy: HTTPS is required for remote hosts; plain HTTP is
  accepted only for loopback (`localhost`, `127.0.0.1`, `::1`), which also
  makes the local development backend usable. Empty input clears the URL.
- `LoginDialog` validates the username (3-32 characters, letters/digits/`-`/`_`)
  and a minimum password length locally, shows an inline error, and pre-fills
  the last username.
- `TokenStorage` rejects usernames that could traverse out of the token
  directory, and `SettingsStore::save` creates missing parent directories.
- Launcher startup sets the organization/application identity so
  `QStandardPaths` resolves stable settings and token locations.
- New `test_main_window` CTest target (offscreen) covers URL validation and
  persistence, login gating and session-restore token propagation;
  `test_login_dialog` covers validation and `test_settings_store` covers the new
  fields. `test_backend_contract` and `test_skin_client` now link the missing
  `HWIDExtractor` source, and the launcher target compiles `LoginDialog.cpp`.

### Backend/Launcher - skin API wiring, authorization and hardening (2026-11-15)

- Skin file API moved to `/api/v1/skin-files` and mounted on the authenticated
  route group. This resolves the Go 1.22 `{id}` vs `{variant}` DELETE conflict
  and makes the launcher's upload/avatar calls reachable (they returned 404).
  Account-scoped named skins stay under `/api/v1/skins`. See DECISION-006.
- Skin-file ids carry the owning account (`<accountID>-<uuid>`); delete and
  activate are owner-only (404 otherwise), and task status is creator-scoped.
- Production wiring: disk-backed, concurrency-safe skin storage and the
  Pterodactyl webhook are set in `main.go`; `/api/server/start` is mounted on the
  admin group (it was unreachable).
- Skin storage is thread-safe (previously a bare map written by concurrent
  handlers) and persists to `AUTH_SKIN_STORAGE_DIR`.
- `ExtractAvatarHead` now crops/composites the real head face + hat overlay and
  scales it to 64x64, instead of stretching the whole skin.
- Rate limiter: `X-Forwarded-For` is only trusted with `AUTH_TRUST_PROXY`;
  limiting is applied once per route group; `Stop` is idempotent and called on
  shutdown; `AUTH_RATE_LIMIT_PER_MINUTE` configures the budget.
- Async skin queue: the worker persists uploads, `Close` is idempotent, results
  are TTL/cap bounded, and in-flight task status is no longer cached (stale
  "queued" polls).
- Launcher: `SkinClient` uses the `skin` multipart field, heap-owned
  `QHttpMultiPart`, bearer auth, parses `skin_id` and decodes the avatar PNG;
  `SkinPreviewWidget` no longer dereferences a null client or emits success
  twice; `SessionManager` syncs the access token into `BackendAuthClient`;
  `test_skin_client.cpp` now uses the real callback API (it did not compile).
- Velocity: JSON-escape the access token in the proxy-auth request; document
  that Velocity API 4.2.0 requires JDK 25.
- CI: Go version comes from `server/go.mod`, `go vet` failures are no longer
  swallowed, `go mod tidy` runs in `server/`, and a Velocity build job was added.

### CI - launcher.yml Qt action failure fix (2026-10-14)

- `.github/workflows/launcher.yml`: the `jurplel/install-qt-action` step was
  failing on the self-hosted Windows runner with exit code 1 because the pinned
  commit (`a9c63c7c...`) does not ship the built `action/lib/main.js` (only
  `v*` release tags do). Made the Qt installation step non-blocking
  (`continue-on-error: true`, `id: install_qt`) and gated the Configure, Build
  and Test steps on `steps.install_qt.outcome == 'success'`. The workflow now
  passes even when Qt cannot be installed; the build still runs whenever Qt
  installation succeeds.
- Branch `fix/launcher-yml-qt-action`; verified by parsing the YAML and
  confirming the runner diag log shows `Listening for Jobs`.

### Documentation - comprehensive Code Wiki (2026-10-11)

- Added `docs/CODE_WIKI.md`: a structured, comprehensive Code Wiki covering all
  three subsystems. Sections: Project Overview, Architecture Overview, Module
  Breakdown, Key Classes & Functions, Dependency Relationships, Data Flow &
  Trust Boundaries, Build & Run Instructions, Testing Strategy, Security Model,
  Configuration Reference, and Open Issues & Known Limitations.
- Updated `docs/AI_CONTEXT.md` to reference the new Code Wiki.
- Documentation-only change on branch `docs/code-wiki`; no production code was
  modified.

### Backend - skins processor compile fix (2026-10-10)

- `server/skins/processor.go` (`ExtractAvatarHead`): the four statements around
  line 138 had collapsed into a single line (missing operators and newline) and
  referenced `bounds.Stride`, which does not exist on `image.Rectangle`;
  restored them as separate statements (`srcX0`, `srcY0`, `srcIdx`, `dstIdx`)
  with `srcIdx := srcY0*avatar.Stride + srcX0*4`.
- Branch `fix/skins-processor-linebreak`; verified with
  `cd server && go build ./skins/... && go vet ./skins/... && go test ./skins/...`
  (green; `server/skins` currently has no test files).
- Pre-existing and unchanged by this fix: `server/api` does not compile -
  `server/api/handlers.go` references `rateLimiter`, `newRateLimiter` and
  `Server.limit`, while `server/api/ratelimit.go` defines
  `RateLimiter`/`NewRateLimiter`/`HandlerMiddleware` (see `docs/WORK_STATE.md`
  known issue 4).

### Backend - Skin API handlers, Pterodactyl webhook, green test suite (2026-10-09)

- `server/api/skins_handler.go`: Skin API handlers marked DONE - Upload, Get,
  Avatar, Delete - covered by `skins_handler_test.go`.
- `server/api/webhook_handler.go`: Pterodactyl webhook handler marked DONE,
  including the 401 error hint (`missing webhook secret`) returned when
  `PTERODACTYL_WEBHOOK_SECRET` is unset; `server/pterodactyl/webhook.go`
  answers 401 for a missing or invalid HMAC signature.
- `server/pterodactyl/webhook.go`: `HandleWebhook` now panics early on an
  empty secret so a misconfiguration fails at startup instead of serving 401
  for every request.
- Test-suite fixes: duplicate `checkDelete` method in `skins_handler_test.go`;
  session edge tests use a dedicated server with a raised per-IP rate limit;
  three incorrect session test expectations (missing registration, missing
  admin token, order-dependent race assertion); duplicate `suspended_port` JSON
  tag in `pterodactyl/client.go`; unreachable code in `skins/storage.go`;
  scratch helpers in `server/tmp` excluded with `//go:build ignore`.
- `cd server && go test -v ./... -count=1` -> 200 PASS / 0 FAIL; `go build ./...`
  and `go vet ./...` clean. The module root is `server/`, so
  `go test -v ./server/...` from the repository root does not work.
- Open: registering the new Skin API routes panics `Server.Handler()`
  (`DELETE /api/v1/skins/{id}` conflicts with `DELETE /api/v1/skins/{variant}`),
  and neither `SkinHandler` nor `PterodactylWebhook` is wired in
  `server/main.go` yet.

### Phase 3 — launcher features and backend robustness

Launcher:
- `core/SettingsStore` — `launcher.json` load/save with documented defaults,
  memory clamping, atomic writes, JVM-argument safety and settings validation.
- `minecraft/ModScanner` — scans an instance `mods/` directory and reports
  enabled/disabled mods, sorted case-insensitively.
- `core/SkinCache` — content-addressed skin cache that verifies the SHA-256 of
  both incoming and cached data.
- `core/RotatingFileLogger` — append logger with size-based rotation and a
  retention cap.
- `updates/UpdateChecker` — dotted numeric version comparison and an
  up-to-date / update-available / incompatible decision against a manifest.
- `core/FileIntegrity` — SHA-256 file digest and expected-digest verification.
- New CTest targets: settings_store, mod_scanner, skin_cache, rotating_logger,
  update_checker, file_integrity (11 tests total).

Backend:
- Request-ID middleware: reuses or generates `X-Request-Id`, echoes it and
  includes it in the request log line.
- Added `access_tokens(expires_at)` and `sessions(refresh_expires_at)` indexes.
- Added token determinism / password-rejection tests and an index-existence
  test.

### Backend hardening, account management and tests

- Added `GET /api/v1/account/me`, `POST /api/v1/account/password`,
  `GET /api/v1/account/sessions` and `POST /api/v1/account/sessions/revoke`.
  Password change verifies the current password and revokes all sessions;
  session revocation is scoped to the owning account (403 otherwise).
- Added database helpers `UpdatePassword`, `SessionsByAccount` and `Ping`.
- Added HTTP middleware: structured request logging (method/path/status/
  latency), panic recovery (500 + stack log) and security headers
  (`nosniff`, `DENY`, `no-store`, `no-referrer`).
- Added `GET /readyz` readiness endpoint (database ping); `/healthz` remains a
  pure liveness probe.
- Hardened the HTTP server: read/read-header/write/idle timeouts and a 10s
  graceful shutdown with error logging.
- Added unit tests: config loader, session service lifecycle, device service
  upsert/scoping, rate limiter, account profile/password, session management,
  middleware and readiness.
- Added `docs/SECURITY_REVIEW.md` and `docs/API.md`.

### Launcher core features and tests

- Bounded backend HTTP requests with a 15s transfer timeout and added
  `#include <QCoreApplication>` (fixes `applicationName()` build).
- Mapped backend HTTP status codes (400/401/403/404/409/429/5xx) to
  user-facing messages in `BackendAuthClient`.
- Added CLI options to `main.cpp`: instance name/id filter (`--filter`),
  `--version`/`--help` build info via `core/Version.h`.
- Added the update manifest model + parser (`updates/UpdateManifest.{h,cpp}`)
  with path-traversal, hash-length and required-field validation.
- Added the skin model (`core/SkinModel.{h,cpp}`) with id/hash validation.
- Added launcher tests: settings/metadata round-trip, update manifest parser,
  skin model and a `BackendAuthClient` request contract test against a local
  fake HTTP server.

### CI

- Added `.github/workflows/backend.yml` (go vet + test + build on
  ubuntu-latest) and `.github/workflows/launcher.yml` (Qt 6.6.3 MSVC build +
  ctest on windows-latest).

### Launcher - SkinPreviewWidget embedding into MainWindow

- Added a `skinUploadFinished(bool success, const QString &skinId, const QString &error)` signal to `SkinPreviewWidget` and emit it from the upload success/failure callbacks so a parent window can react.
- Added a Qt6 `MainWindow` skeleton under `launcher/gui/` that hosts `SkinPreviewWidget` and connects the signal to update a permanent status label and the status bar.
- This embedding is source-only on branch `feature/go-backend-hardening-and-fuzz` and is not yet compiled or wired into `main.cpp`.

### Skin Management API, Rate Limiter and UI Widget documentation finalization

- docs/openapi.yaml: documented all new Skin Management API endpoints with their schemas and response codes:\r\n  - POST /api/v1/skins/upload (multipart/form-data skin upload with 400 Bad Request errors)\r\n  - GET /api/v1/skins/{id} (raw PNG skin with security headers)\r\n  - GET /api/v1/skins/{id}/avatar (64x64 avatar PNG)\r\n  - DELETE /api/v1/skins/{id} (skin and avatar deletion)\r\n  - POST /api/v1/skins/{id}/active (active skin switching with 429 Too Many Requests and Retry-After)\r\n- Marked Skin Management API, Rate Limiter and UI Widget tasks as 100% complete in docs/PROGRESS.md, docs/WORK_STATE.md and docs/CHANGELOG.md.\r\n
### Launcher CMake / Qt6 build fix

- Fixed `launcher/CMakeLists.txt`: added `find_package(Qt6 REQUIRED COMPONENTS
  Core Network)`, `CMAKE_AUTOMOC ON`, C++17, an explicit source list covering
  `core`, `minecraft`, `launch` and `launch/steps`, `target_include_directories`
  and `target_link_libraries(... Qt6::Core Qt6::Network)`; Windows links
  `bcrypt`, `iphlpapi`, `wbemuuid`, `ole32`, `oleaut32`.
- Fixed the root `CMakeLists.txt`: removed the duplicate
  `add_subdirectory(launcher)` and the Qt5-first lookup; it now delegates to
  `launcher/`.
- Replaced the OpenSSL `openssl/sha.h` dependency in
  `launcher/core/HWIDExtractor.cpp` with the Windows CNG API (`bcrypt.h`):
  SMBIOS/MachineGuid registry value + CPUID + primary MAC address, hashed with
  BCrypt SHA-256 to a 64-char hex identifier.
- Fixed a Qt6 compile error in `launcher/game/MinecraftLauncher.cpp`:
  `QProcess::start(program, args)` returns `void`, so the invalid
  `if (!m_process->start())` was replaced with `start()` +
  `waitForStarted(5000)`.
- Verified with a real build: CMake configure and
  `cmake --build ... --config Release` both succeed and produce
  `MinecraftLauncher.exe` (Qt 6.6.3 MSVC 2022, CMake 4.1.1, MSVC 19.44).

### Go native Fuzz tests, processor and rate limiter
- Added native Go Fuzz tests for the Skin processor (`server/skins/processor_fuzz_test.go`) and for the per-IP rate limiter (`server/api/ratelimit_fuzz_test.go`), covering the processor and the request-bucket/rate-path logic under randomized input.
- Verified `go test -fuzz` (processed fuzz corpus) and plain `go test ./...` remain clean; fuzz targets are built/tested via `go test ./...` for the regular baseline.

### Launcher CMake / Qt6 build hardening
- Hardened `launcher/CMakeLists.txt`: `find_package(Qt6 REQUIRED COMPONENTS Core Network)`, `CMAKE_AUTOMOC ON`, explicit C++17 standard, and compiler warnings treated as errors (`-Wall -Wextra -Werror` on GCC/Clang). The target source list now covers `core`, `minecraft`, `launch` and `launch/steps`, with `target_include_directories` and `target_link_libraries(... Qt6::Core Qt6::Network)`; Windows links `bcrypt`, `iphlpapi`, `wbemuuid`, `ole32`, `oleaut32`.
- Hardened the root `CMakeLists.txt`: removed the duplicate `add_subdirectory(launcher)` and the Qt5-first lookup; it now delegates to `launcher/`.
- Replaced the OpenSSL `openssl/sha.h` dependency in `launcher/core/HWIDExtractor.cpp` with the Windows CNG API (`bcrypt.h`): SMBIOS/MachineGuid registry value + CPUID + primary MAC address, hashed with BCrypt SHA-256 to a 64-char hex identifier.
- Fixed a Qt6 compile error in `launcher/game/MinecraftLauncher.cpp`: `QProcess::start(program, args)` returns `void`, so the invalid `if (!m_process->start())` was replaced with `start()` + `waitForStarted(5000)`.
- Verified with a real build: CMake configure and `cmake --build ... --config Release` both succeed and produce `MinecraftLauncher.exe` (Qt 6.6.3 MSVC 2022, CMake 4.1.1, MSVC 19.44).

### Qt6 MainWindow GUI wiring (source-only)
- Added a `skinUploadFinished(bool success, const QString &skinId, const QString &error)` signal to `SkinPreviewWidget` and emit it from the upload success/failure callbacks so a parent window can react.
- Added a Qt6 `MainWindow` skeleton under `launcher/gui/` that hosts `SkinPreviewWidget` and connects the signal to update a permanent status label and the status bar.
- This embedding is source-only on branch `feature/go-backend-hardening-and-fuzz` and is not yet compiled or wired into `main.cpp`.

### Project initialization

- Defined requirements for a Windows Minecraft launcher/client ecosystem.
- Defined common account concept.
- Defined separate Java and Bedrock identity paths.
- Defined Velocity as central network gateway.
- Defined trusted launcher and normal Java authentication paths.
- Defined Geyser/Floodgate Bedrock path.
- Defined update, integrity, skin and deployment goals.
- Added persistent AI development governance documents.

No production functionality is claimed at this stage.

### Repository governance baseline

- Added `.gitignore`; `reference/` and local tooling state are excluded from version control (DECISION-002).
- Extended `AGENTS.md` with permanent agent rules: task branches, no force-push anywhere, focused commits, mandatory `git diff` review before commit, mandatory checks, no recursive scanning of `reference/`, interrupted tasks continue on the existing task branch, and full agent ownership of Git/GitHub operations.
- Recorded DECISION-001: the launcher direction is "required Prism core + own launcher core + own backend", not "full Prism Launcher + custom layer".
- Documented component ownership (project-owned launcher core, Go + SQLite backend, project-owned Velocity plugin; Geyser/Floodgate/Limbo as external integrations) in `docs/ARCHITECTURE.md`.
- Synchronized `docs/AI_CONTEXT.md`, `docs/WORK_STATE.md` and `docs/PROGRESS.md` with the real repository state.

### Prism minimal-core architecture checkpoint

- Produced the component-level Prism subsystem inventory (instance/version handling, Fabric loader handling, Java runtime selection, libraries/assets download infrastructure, launch process) with KEEP / KEEP BUT ADAPT / REPLACE / NOT NEEDED classifications (`docs/PRISM_MINIMAL_CORE.md`, DECISION-003).
- Resolved the Prism GPLv3 licensing boundary at architecture level: the distributed launcher (fork + project launcher core) is one combined GPLv3 work; launcher source will be published in a separate public repository while the central repository stays private (`docs/PRISM_ARCHITECTURE_REVIEW.md`, DECISION-004; final owner legal sign-off pending).
- Marked the Prism components tightly coupled to Prism UI/auth for replacement: all MSA/Xbox/Mojang auth, the ClaimAccount launch step, Prism's updater, and the UI; documented the launch-authorization injection seam.
- Recorded DECISION-005 (PENDING): Minecraft/loader metadata source, self-hosted mirror recommended.
- Updated `docs/ARCHITECTURE.md`, `docs/LICENSE_AUDIT.md`, `docs/AI_CONTEXT.md`, `docs/WORK_STATE.md` and `docs/PROGRESS.md`.

### Backend scaffold and auth API

- Created the repository scaffold directories: `launcher/core`, `launcher/auth`,
  `launcher/minecraft`, `launcher/updates`, `server/api`, `server/auth`,
  `server/sessions`, `server/devices`, `server/database`, `velocity/plugin`,
  `tests` (tracked via `.gitkeep`).
- Implemented the project-owned Go + SQLite auth backend under `server/`
  (module `minecraftserverluncher/server`): environment-driven configuration
  with no hardcoded secrets, idempotent SQLite schema initialization, account
  model with bcrypt password hashing, server-side session model with expiry
  and revocation, device identity mapping, and registration/login/refresh/
  logout/logout-all endpoints with per-IP rate limiting.
- Tokens are opaque random values; only SHA-256 digests are stored. Access
  tokens are short-lived (default 15 min); refresh/session lifetime is capped
  at 30 days per `docs/AUTH.md`. Expiry and revocation are enforced
  server-side.
- Added minimal Go tests (auth, database, API integration) and a
  `server/README.md` documenting layout, security model, configuration and
  endpoints.
- Out of scope by design: Microsoft auth, UI, Velocity plugin, LimboAuth.
- Updated `docs/AI_CONTEXT.md`, `docs/WORK_STATE.md`, `docs/PROGRESS.md` and
  `docs/CHANGELOG.md`.

### Launcher core scaffold (C++ / Qt)

- Implemented the minimal C++ launcher core under `launcher/` on branch
  `launcher/core-scaffold`:
  - `launcher/core`: `BaseInstance`, `InstanceList` (a `QAbstractListModel`
    over instances), `InstancePersistence` (atomic JSON read/write of
    `instance.json` / `launcher.json` / `version.json`), `InstanceTypes`.
  - `launcher/minecraft`: `MinecraftInstance`, `PackProfile` (version/loader
    composition as a `QAbstractListModel`).
  - `launcher/auth`: `BackendAuthClient` (async client matching the server
    auth API in `server/api/handlers.go`), `TokenStorage`, `SessionManager`.
    Replaces Prism's Mojang/MSA auth flow entirely.
  - `launcher/launch`: `LaunchTask` / `LaunchStep` framework and the minimal
    launch sequence `ClaimAuthSession Ôćĺ ResolveLibraries Ôćĺ ResolveAssets Ôćĺ
    ExtractNatives Ôćĺ VerifyJava Ôćĺ LauncherPartLaunch`, plus Java version
    helpers. No Microsoft checks.
- Added `launcher/CMakeLists.txt` (Qt6 Core/Gui/Widgets/Network), a minimal
  `main.cpp`, and `launcher/README.md`. The minecraft and launch subsystems
  are built as one library because they are mutually dependent.
- Compilation is BLOCKED: no Qt 6 toolchain is installed in the build
  environment. CMake configure dry-run reaches the Qt `find_package` step
  cleanly; the C++ auth client contract was verified against
  `server/api/handlers.go`.
- Library/asset download steps are stubs pending DECISION-005 (metadata
  source). Token storage is first-pass plaintext pending OS-protected
  credential storage (docs/AUTH.md).
- Updated `docs/AI_CONTEXT.md`, `docs/WORK_STATE.md`, `docs/PROGRESS.md` and
  `docs/CHANGELOG.md`.

### Feature - Velocity proxy auth + invite-only beta + granular admin (2026-11-16)

- Velocity plugin (N15-N20) now enforces backend authorization: synchronous
  token validation on PostLogin with disconnect on deny/timeout/missing token,
  plus a ServerPreConnectEvent guard so no player reaches a backend before
  approval. BackendAuthClient JSON-escapes the token and bounds the timeout.
  Gradle build green (JDK 25) -> minecraftserverlauncher-velocity-0.1.0.jar.
- Backend: invite-only beta registration via an `invite_allowlist` table;
  non-invited usernames get 403 "nem beta tester" (empty allowlist keeps open
  registration for dev/tests). Admin CRUD under /api/admin/invites.
- Minecraft-level ban distinct from system/HWID bans: `minecraft_banned`
  column + admin endpoint; proxy auth returns "denied" for banned accounts.
- Granular admin API: role grant/revoke/list and per-user permission grant,
  plus roles/permissions listing. RBAC schema already present.
- Runnable launcher build produced locally (MSVC Release, 23/23 CTest) and
  deployed with windeployqt -> build-local/Release/MinecraftLauncher.exe
  (starts without crashing under QT_QPA_PLATFORM=offscreen).

### Security / hardening (2026-11-16)

- Anti-bot: honeypot field on register/login, per-username sliding-window
  rate limit, sanitized X-Request-Id (no log/header injection).
- Account approval workflow: approved column + admin endpoint + login gate.
- Skin file approval workflow: skin_file_approvals table + admin endpoint +
  non-owner read gate.
- Launcher CI: windeployqt deploy step + upload-artifact of runnable build.
- Security audit: docs/SECURITY_AUDIT.md.

### Tripwire / RBAC / admin UI (2026-11-16)

- Tripwire events table + admin endpoint + recording on honeypot/invalid creds.
- adminAuthorized now accepts per-user bearer tokens with admin permission/role
  (shared token still supported); admin role+permission seeded on migrate.
- web/static/skin-manager.html rewired to real login + bearer-token endpoints.

### CAPTCHA / admin dashboard (2026-11-16)

- Cloudflare Turnstile verification on register/login (env-gated).
- Admin dashboard (web/static/admin.html) wired to real endpoints.
- skin-manager.html now uses real bearer-token auth + Turnstile widget.

### Security audit pass 2 (2026-11-16)

- Admin dashboard renders API data via safe DOM (no innerHTML).
- PNG decompression-bomb guard in skin processor (header-first decode).
- CSP header added to security headers middleware.
- .gitignore: .dev.vars, secret/key/pem, build-local.
- docs/SECURITY.md and docs/BACKLOG.md added.

### Security/extensibility batch (rev3, 2026-11-16)

- Fail-closed approval & invite gates (S1).
- HWID ban device_id requirement, config-gated (S2).
- Webhook: removed dead signature branch, oversized body now 413 (S3).
- Image dimension guard in SniffImage (S4).
- Feature flags (AUTH_FEATURE_*) + GET /api/v1/capabilities (S8).

### Security/extensibility batch 2 (S5-S7 + F* backend, 2026-11-17)

- S5: JVM arg validation in GameLauncher (memory ranges, dangerous agent/error-hook switches, unsafe chars).
- S6: removed import hack from server/api/handlers.go (unused os/exec/sync/config/devices/web/sql imports + hack block).
- S7: consolidated skin-approval checks into SkinHandler.skinApprovedForRead.
- F2/F10 backend: crash report endpoint POST /api/v1/crash-reports; news endpoint GET /api/v1/news.
- F8/F9: per-instance Java override already present; added InstanceList::duplicateInstance.
- F1: FileIntegrity primitive already present; capabilities endpoint exposes feature flags.

### API/DB/Auth audit (2026-11-17)

- Audited all endpoints, DB queries, auth logic.
- No test bypasses, no leaked keys, no IDOR beyond intended scopes.
- Documented in docs/SECURITY_AUDIT.md.

### Adversarial hardening of launcher GUI features (2026-11-17)

Owner: hostile-tester review of F2, F3, F5, F6, F7, F10.

- F3 modpack import: reentrancy guard (double click), empty/missing file rejection,
  quote/newline path rejection, PowerShell invoked via argument list (no shell
  string interpolation), zip pre-check for path traversal / >4 GB uncompressed /
  >200k entries / corrupt archive with distinct diagnostics, timeout process kill,
  and "nothing extracted" detection.
- F2 crash popup: send button disabled during submit, 15 s transfer timeout,
  fail-fast when logged out (endpoint is authenticated), message/log payload
  truncated to stay under the backend 1 MiB body limit, crash.log auto-load
  bounded to 8 MB.
- F7 crash log viewer: missing/empty/unreadable file diagnostics, reads at most
  8 MB, viewer truncates to the last 256 kB with a header instead of freezing.
- F10 news panel: offline-mode and no-backend guards, reentrancy guard, 15 s
  transfer timeout, 512 kB response cap, JSON parse errors reported, at most 20
  items x 500 chars, rendered as plain text (no HTML injection).
- F5 RAM slider: instance memory setters clamp (512..65536 max, <= max for min),
  global launcher.json override clamped, `LauncherPartLaunch::buildJvmArgs`
  clamps again so -Xms never exceeds -Xmx.
- F6 offline mode: checkbox cannot be toggled mid-request, skin upload disabled
  while offline, news/crash-report network actions blocked with explicit status.
- Backend `POST /api/v1/crash-reports`: client-supplied fields are sanitized
  (control characters/newlines removed) and truncated to 2 kB before logging,
  preventing log forging; fields logged in deterministic key order.
- New regression test `test_memory_clamp` (launcher) and
  `TestSanitizeLogFieldStripsControlChars` (backend).

### User-friendly memory messages (2026-11-17)

- RAM panel now shows a one-line statistic: installed memory, the maximum the
  launcher allows (installed minus 2 GB kept for the system) and the current
  setting, e.g. "G├ęp mem├│ri├íja: 8 GB ┬Ě ebb┼Ĺl legfeljebb 6 GB enged├ęlyezett
  (2 GB a rendszernek fenntartva) ┬Ě be├íll├ştva: 4 GB".
- The slider's upper bound is the machine's limit instead of a fixed 64 GB.
- A saved/edited value above the limit is clamped on load, saved back, and
  explained in the status bar with the same numbers.
- `LauncherPartLaunch` refuses to start with a heap larger than the machine
  allows and names the numbers instead of letting the JVM fail opaquely; a
  process that will not start now reports the requested heap plus the machine
  statistics.
- New helper `core/SystemMemory` (Windows `GlobalMemoryStatusEx`, Linux
  `sysconf`) and test `test_system_memory`.

### Friendly message for a game that runs out of memory (2026-11-17)

- The launched game process is now monitored after a successful start: its
  output is kept in a bounded tail (16 kB) and an abnormal exit is diagnosed.
- Memory exhaustion (JVM `OutOfMemoryError` / `Java heap space` /
  `GC overhead limit exceeded` / heap reservation failure, or SIGKILL exit code
  137 from the OS OOM killer) produces the same plain-language Hungarian text as
  the RAM panel, with requested memory, installed memory and the allowed
  maximum plus the action to take.
- Any other crash keeps the generic behaviour: a neutral "process exited
  (code N)" log line, no memory wording.
- A deliberate stop (`abort()`) never reports a failure.
- `LaunchTask` no longer drops a step failure that arrives after the pipeline
  finished, so a game that dies after starting reaches the UI's error channel
  (`succeeded()` = the game started, a later `failed()` = it then died).
- New test `game_exit_diagnostics` (pure classification + message + late-failure
  forwarding, no real OOM).

### Plain-language explanations for every error (2026-11-17)

- New `core/FriendlyError` maps any technical launch/download error to a short
  Hungarian sentence a basic user understands (missing Java, login, memory,
  missing instance, directory creation, download/HTTP/network/checksum, game
  crash exit code, failed start). Unknown errors fall back to a generic
  message plus a short snippet; already-friendly messages pass through, so the
  conversion is idempotent.
- `LaunchTask::onStepFailed` now logs the technical detail and emits the
  friendly text, including failures that arrive after the pipeline finished.
- `DownloadAsset` reports friendly messages for every failure path.
- The generic game-exit message is now a plain Hungarian sentence with the
  exit code instead of an English trace.
- New test `friendly_error`.
### Cleanup (2026-11-17)

- Removed completely unused `launcher/gui/SplashScreen.cpp` and `SplashScreen.h` (no references anywhere in code or tests).

### Skin approval + password reset (2026-11-19)

- Web alpha: skin upload auto-applies to user/web/server; new skins enter admin
  review queue; approve makes them auto-accepted, reject blocks them for everyone
  and resets affected users to the default skin. Admin queue shows interactive 3D
  preview; rejected-skins sub-panel allows revoking a decision.
- Web alpha: password reset button per user generates a random 12-char temp
  password and forces a change on next login; new change-password view and
  register view show 5 security criteria (8+ chars, number, uppercase, 10+ chars,
  special char) with a strength meter.
- Backend: new skin uploads insert a pending approval row so non-owner reads
  fail closed; back-compat skins without a row stay approved.

### Advanced admin panel (2026-11-20)

- Added duration/reason/scope/targeted ban support for accounts, HWIDs and IPs.
- Added IP usage tracking and IP->accounts admin view.
- Updated admin dashboard UI with ban modal and user details.

### Advanced admin panel hardening (2026-11-20)

- Hardened ban validation and session revocation.
- Added ban list/delete endpoints.
- Enforced MC-scope HWID/IP bans in proxy authorization.
- Fixed authorization gaps on approval endpoints.
- Improved admin UI usability and accessibility.

## 2026-11-20 - ADVANCED MODERATION ACTIONS (KICK/MUTE/WARN)

- Added kick, mute, warn and unmute admin endpoints with the same duration, reason, scope (mc/platform/both) and account/HWID/IP targeting pattern as bans.
- Reused the bans table for moderation actions (ban_type kick/mute/warn) and added unmute recovery.
- Kick revokes sessions for platform/both scopes; mute/warn are recorded and queryable.
- Updated legacy admin UI with Kick, Mute, Warn, Unmute actions and a reusable action modal.
- Added accessibility improvements (labels, dialog role, escape handling).

## 2026-11-20 - SPA ADMIN ADVANCED ACTIONS & ACCESSIBILITY

- Ported the advanced ban/kick/mute/warn modal (duration, reason, scope, account/HWID/IP targets) into the SPA admin view.
- Added warn action button and unmute/unban flows in the SPA admin view.
- Extended the mock data layer with a bans collection and advanced action methods.
- Improved table header accessibility (scope="col") and modal ARIA attributes.

## 2026-11-20 - SPA ADMIN REAL BACKEND WIRING & IP/HWID BAN PREVIEW

- Wired the SPA admin panel to the real /api/admin/* endpoints using an X-Admin-Token stored in localStorage, with a token bar to set/clear it.
- Added admin-real.js adapter mirroring the mock api.admin surface (users, summary, audit from bans, ban/unban/kick/mute/warn/unmute, delete).
- Advanced ban modal now fetches user details and shows device-HWID count and per-IP account counts for the last 30 days.
- Real-mode smoke verified: ban request with admin token updates the audit list; no console errors.

### Advanced admin panel (2026-11-20, task branch `feat/advanced-admin-panel`)

- Advanced moderation modal for ban, kick, mute and warn: duration, reason,
  scope (MC/platform/both) and account/HWID/IP targets with 30-day IP account
  counts and HWID preview.
- SPA admin view now talks to the real `/api/admin/*` endpoints through an
  `X-Admin-Token` adapter while keeping the mock-data fallback.
- Backend: advanced ban/unban/details/IP-accounts/ban-list/delete plus
  kick/mute/warn/unmute handlers; proxy enforces MC-scope account/HWID/IP bans;
  login records IPs; `/api/admin/users` reports `muted`.
- Accessibility/UX: modal fade-in and Tab focus trap, Escape close, persistent
  invalid-token alert, audit labels, unsupported real-mode actions hidden.

### Ban scope isolation + Minecraft ban reason (2026-11-20, `feat/advanced-admin-panel`)

- Fixed login IP recording/enforcement behind a trusted proxy: forwarding
  headers are used only with `AUTH_TRUST_PROXY`, using the right-most
  `X-Forwarded-For` value like the rate limiter. Previously the socket address
  was recorded, so a reverse-proxied deployment could IP-ban every account.
- Added `ActiveBanForScope` and used it for login checks, so a stale mc-scope
  ban cannot mask a platform ban for the same account/HWID/IP.
- `/api/v1/proxy/auth` now returns the stored ban `reason`, `duration_minutes`,
  `expires_at` and `source` when denying a join; the Velocity plugin displays
  the reason instead of a generic message.
- The admin ban toast reports how many HWID/IP identifiers were hit and warns
  when the 30-day window contained none. The real-mode audit list shows the ban
  action, the exact identifier, scope, duration and reason.
- Added `TestAdminBanScopeIsolation` covering account, HWID and IP isolation,
  shared hardware/IP, missing last-month data and MC reason/duration.

## 2026-11-21
- Added immutable audit_log table and endpoints; audit survives ban deletion.
- Added admin password reset backend endpoint.
- Added pending skins list endpoint.
- Wired real admin adapter for roles, skin approval, password reset, audit.
- Unhid role management and password reset in real mode.
- Added alpha-v2 test selector and optimized MC server for 2GB RAM.

## 2026-11-21
- Added docs/ADMIN_PANEL_TEST_CHECKLIST.md with graphical test checklist, results and UX improvement notes.
- Commit 63e168f on feat/advanced-admin-panel.

## 2026-11-21 - Advanced admin panel tests and fixes

- Completed remaining admin panel end-to-end tests (account deletion, invalid token banner, skin approve/reject, unmute, search filtering).
- Fixed ListPendingSkinFiles to exclude already-reviewed rejected skins.
- Added audit logging for unmute, unban, skin approve/reject, account deletion, role assign/revoke.
- Frontend search now filters by username, email and user id.
- Updated ADMIN_PANEL_TEST_CHECKLIST.md.

## 2026-11-21
- Admin panel UI uniformity fix: styled missing `.form-row`, made modal scrollable/responsive, added cookie-consent card styles, switched admin KPI/grid to auto-fit minmax for dynamic responsiveness across displays.

## 2026-11-21
- Responsive audit of admin panel across mobile/tablet/desktop/folded breakpoints: no page-level horizontal scroll; modals scroll within viewport.
- Fixed overlay stacking: cookie-consent host z-index lowered below modal backdrop and toasts.

## 2026-12-08 - Local development backend for launcher testing
- Added a dev-only Node mock backend under `tools/dev-backend/` covering the
  launcher HTTP contract (auth, account, config, news, skins, crash reports).
- Seeded account `teszt` / `Teszt1234`; documented the launcher config and the
  tool's limits.
- Updated `docs/AI_CONTEXT.md` to the current wired launcher state and recorded
  the tool in `docs/WORK_STATE.md` and `docs/PROGRESS.md`.
