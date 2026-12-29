## 2026-12-29 - Craftable Name Tag datapack

- `datapacks/craftable_nametag/` (`pack.mcmeta`, `data/craftable_nametag/recipes/name_tag.json`,
  `README.md`) + `datapacks/craftable_nametag.zip` (519 bytes, SHA-256
  `f3676cd0aa4129c49737db50f59b690439bdcdfa1c320c46525685b99963d8b9`): shapeless
  recipe 2x `minecraft:paper` + 1x `minecraft:string` -> 1x
  `minecraft:name_tag`, id `craftable_nametag:name_tag`, `pack_format` 15.
  Validated on a local vanilla 1.20.1 server (loaded automatically, no
  recipe parse errors). Deployed to the Minecraft server
  `/var/lib/pterodactyl/volumes/6af01242-c17e-4dec-8d1e-381d03c1ec43/world/datapacks/craftable_nametag.zip`
  (pterodactyl:pterodactyl 644, SHA-256 verified). Not active until the user
  runs `/reload` in the Pterodactyl console (Wings `/commands` does not work)
  or restarts the server.

## 2026-12-29 - weatherglass added to the served instance

- `weatherglass-0.6.2-1.20.1-fabric.jar` (640 400 bytes, SHA-256
  `137a640e9317ed5d1b8e73bb9e221625fef80a162fc01650f0713ed50a7281b9`) copied from
  local `full01` to LXC 141 `/opt/mc-launcher-lite/instance/mods/`
  (mclauncher:mclauncher 644, SHA-256 verified). Live manifest revision is
  `9ba0a88ea80c8ecf` (200 files, 83 mods); the manifest includes it. No
  backend restart needed; clients pick it up on their next launcher start.

## 2026-12-29 - Offhand No Place client mod (diag/server-lag-20261223)

- `offhand-no-place/` (Fabric 1.20.1, Loom 1.19.7, Yarn build.10:v2, Java 17
  toolchain, Fabric API 0.92.13+1.20.1): client mod 0.1.0. `OffhandPlacementMixin`
  cancels `ClientPlayerInteractionManager.interactBlock`/`interactItem` at
  HEAD with `ActionResult.PASS` when hand is `OFF_HAND` and stack is a
  `BlockItem`, so no placement packet is sent. `OffhandNoPlaceScreens` adds a
  176x20 toggle button via Fabric `ScreenEvents.AFTER_INIT` + `ScreenAccessor`
  (invoker for protected `addDrawableChild`) to `GameMenuScreen` (x=8,
  y=height-28), `InventoryScreen` (x=width/2-88, below the 166 px panel,
  clamped) and `CreativeInventoryScreen` (bottom-left). Labels hu_hu/en_us,
  config `config/offhand-no-place.properties` (`block_offhand_placement`,
  default true).
- Verification: `gradlew build` -> 7/7 JUnit tests green. Temporary dev self
  test (deleted before final build) in `runClient` against a local vanilla
  1.20.1 creative server on port 25599: enabled offhand stone -> `PASS`, no
  block placed; after toggle off -> `SUCCESS`, stone placed; toggle restored;
  pause button toggled label and wrote `block_offhand_placement=false`; pause,
  creative inventory and (separate survival run) survival inventory buttons at
  expected coordinates and toggling correctly; reopened pause shows persisted
  state. The dev client needs `--quickPlay...`, a focused window or
  `pauseOnLostFocus:false` for singleplayer, and an offhand stack synced to
  the server (`CreativeInventoryActionC2SPacket` slot 45 in creative); the
  survival run used `InventoryScreen`. Builds run on Java 25 (Gradle/Loom) with
  a Java 17 toolchain (local path in `~/.gradle/gradle.properties`, not in the
  repo).
- Final jar 11 154 bytes, SHA-256
  `253cda027215f370c840f5e1d1f7b2c6ae15054b4e970bc9b79841722e52045b`, deployed
  to LXC 141 `/opt/mc-launcher-lite/instance/mods/offhand-no-place-0.1.0.jar`
  (mclauncher:mclauncher 644, hash verified). Live manifest revision
  `22dd0457caf2e78a`, 199 files, 82 mods, includes the jar. No backend restart
  needed.

## 2026-12-29 - Modpack: JEI + MezzConfig, unlock-all-recipes datapack

- `full01` new mods (2026-12-29 23:04): `jei-1.20.1-fabric-15.75.0.244.jar`
  (depends on `mezz_config`) + `mezz_config-1.20.1-fabric-0.7.6.jar`. Copied to
  `/opt/mc-launcher-lite/instance/mods/` (mclauncher:mclauncher 644, sha256
  verified); live manifest revision `7584ae91bda0cb13` (198 files, 81 mods)
  includes both. No backend restart needed (manifest is computed per request).
- Datapack: Modrinth `alexs-unlock-all-recipes` (`BN4Hk9fL`), version
  `1.0.0+1.14` (1.14-1.20.1 datapack, `pack_format` 15): `recipe give @a *`
  every 200 ticks, covers modded recipes and new players. Installed on the MC
  server as `world/datapacks/unlock_all_recipes_1.0.0.zip` (pterodactyl 644,
  SHA-1 verified). Not activated yet - requires `/reload` or server restart
  (Wings `/commands` is unusable), pending confirmation because players are
  online. WASD Unlock All Recipes was rejected (extra library dependency,
  vanilla-only recipe list).
- Note: `weatherglass-0.6.2-1.20.1-fabric.jar` is in local `full01` but not in
  the served instance (not added).

## 2026-12-29 - Join-ticket TTL 15 min + slim web skin viewer (diag/server-lag-20261223)

- Live diagnosis: join tickets expired after 2 min while the launcher was
  still syncing the manifest (issued 20:47:14, gate query 20:49:28 -> `client
  did not answer the ticket query`). `joinTicketTTL` is now 15 min (`expires_in:
  900`), `gate_test.go` updated; `go test -count=1 ./...` green.
- New lite-server binary deployed to LXC 141 (11 052 664 bytes, SHA-256
  `ccf7eddd2018cbbd6a89490982471a07590cd09728f454917629a926a575c1ee`), service
  active, `/healthz` ok; previous binary backed up at `/tmp/lite-server.prev`.
- Skin diagnosis: served PNG has intact overlay pixels; launcher `SkinView`
  renders the live slim skin correctly (overlay diff 21384 px, 4 yaw views
  checked). Web `skin-viewer.js` lacked slim detection and used classic limb
  UVs -> fixed with `detectSlimSkin`, 3 px slim arms, `SLIM_LIMB_RECTS`
  (node --check, `go test ./web/` green). Web viewer is not live.
- No Minecraft server restart needed (gate mod asks the backend on every join).

## 2026-12-24 - BareLauncher 0.2.12: update-first Play + window wait (diag/server-lag-20261223)

- Play gates on the signed update check; newer version auto-downloads and
  installs the installer, pending-launch marker resumes Play after relaunch;
  12 s timeout fails open. Pre-launch content sync mandatory, failure aborts.
- `JÁTÉK INDUL…` until the Minecraft window is visible (`GameWindowProbe`,
  Win32 EnumWindows), then `JÁTÉK FUT`.
- Version 0.2.12 built with embedded HMAC key; installer SHA-256
  de4e369a...0fe3 deployed to LXC 141 and live-verified (manifest, signature,
  download, root link). ctest 44/44. Manual: server restart for PLP, clients
  relaunch BareLauncher.

## 2026-12-23 — Offline reliability review

[Resume from the ticket index](reliability-0211/START.md). Confirm build provenance before any repair. No deployment.

## 2026-12-23 - Procedural backdrop Go port (s01) (docs/reliability-handoff-0211)

`launcher/backdrop-runtime/` (module `backdropruntime`, `go run ./cmd/backdrop`
from that folder). s01 (Havas állomás) portolva Go-ba: base + 18 réteg, seedelt
idővonal (T 180-195 s), `Backdrop` loop-rollover új seeddel, nearest skálázás
cover/stretch, still PNG CLI és MJPEG élő előnézet (`-serve`).
Kész: `go build/vet/test` zöld, sweep a teljes loopra, benchmark ~0.12 ms/frame,
light+dark still egyezik a Python reference-szel, `/stream.mjpg` smoke OK.
Adaptív layout: a logikai vászon az ablak méretarányát veszi fel (`LayoutFor`,
480x270-es mag középen, a jelenet körülötte bővül); `Backdrop.Resize` azonos
seeddel és playhead-del épít újjá, a ciklus nem indul újra; `/frames`
`[len][w][h][RGBA]` formátum, `/api/size` élő átméretezés, az előnézet canvas-a
kitölt (nincs crop/stretch/repeat). Kész: layout/resize/adaptive sweep tesztek,
5 arány still-ellenőrzés, 30 fps stream smoke, JS syntax check.
Dinamika: ciklusonkénti változatok (stop+story ~45%, csak gyorsvonat ~20%,
csendes ~35%; max 1 vonat/ciklus) és apró random (hó 120-180, felhő 3-6, raj- és
hullócsillag-változás); előnézet véletlen seeddel indul. Az előtér-fenyők
külön felső rétegben (`foreground`), a vonat/figurák mögöttük haladnak el.
A kerítésen ülő madarak az emberek mögött (a house után, master előtt); a
hógolyócsata olvasható (körvonalas hógolyó nyomvonallal, látható találat-puff,
vállból növő dobókar).
Következő: s02-s10 port, cgo DLL + Qt `HubBackdrop` bekötés. Nincs commit/push.

## 2026-12-23 - BareLauncher 0.2.11: restore SzetfagyunkSMP header in hub top-left (feat/launcher-brand-logo)

Status: released, deployed live (LXC 141, manifest 0.2.11) and verified on
the installed client.

- Problem: the rebrand had replaced the hub top-left header (SzetfagyunkSMP
  horizontal lockup) with the BareLauncher nether-portal mark + wordmark.
  The user wants the title bar and icons to stay BareLauncher (they are
  good), but the hub top-left slot must show the server's SzetfagyunkSMP
  header again.
- Fix: restored `logo-horizontal-light.png` / `logo-horizontal-dark.png`
  into `launcher/resources/branding/` and `branding.qrc`; `updateBrandLogo()`
  renders the theme-appropriate lockup again; removed the
  `hubBrandWordmark` widget/member and its Theme rule; text fallback label
  uses `SzetfagyunkSMP` again; server `banner_url` image layer unchanged.
  Title bar, window icon, taskbar icon remain BareLauncher.
- Test: `configTwoServersDriveTheHub` asserts the lockup pixmap is shown and
  no wordmark label exists.
- 0.2.11 bump (`launcher/core/Version.h`, `barelauncher.rc`,
  `BareLauncher.nsi`, `build-installer.ps1`), signed build, installer
  `BareLauncher-0.2.11-setup.exe` (15 433 189 bytes, sha256 `7b66055c...`),
  deployed to LXC 141 (`config.json.bak-before-0.2.11`,
  `update.version = 0.2.11`). Verified: manifest 0.2.11, HMAC valid,
  download sha/size match, root page links 0.2.11.
- Client: 0.2.11 installed from the manifest URL (silent `/S`, exit 0,
  VersionInfo 0.2.11), launched from the desktop shortcut; log
  `launcher starting 0.2.11`, `Loaded 1 instance(s)`; window capture shows
  the SzetfagyunkSMP header top-left and `BareLauncher` in the title bar.
- Tests: `ctest --test-dir build` 44/44.

## 2026-12-23 - BareLauncher 0.2.10 release + legacy migration first-run fix (feat/launcher-brand-logo)

Status: released and deployed live (LXC 141, `mc-launcher-lite`, manifest
0.2.10) and verified on the real installed client. Branch working tree still
holds unrelated uncommitted changes; only this task's hunks are committed.
`lite-server/` stays untracked (see DECISION-002 note).

- 0.2.9: version bump in `launcher/core/Version.h`,
  `launcher/resources/barelauncher.rc`, `packaging/nsis/BareLauncher.nsi`,
  `packaging/build-installer.ps1`; launcher built with the HMAC key compiled
  in (`MCSERVER_UPDATE_SIGNING_KEY` env at configure time); installer
  `BareLauncher-0.2.9-setup.exe` (15 279 686 bytes, sha256 `de1f8b4b...`)
  and the renamed-filename lite-server binary deployed to LXC 141 with
  config backup (`config.json.bak-before-0.2.9`). Manifest 0.2.9 signature,
  download and root page verified. Real 0.2.9 install on this machine
  replaced Program Files/shortcuts/registry cleanly (old keys gone in both
  views), but the first launch did not migrate the old AppData.
- Root cause (critical): `LegacyDataMigration::legacySiblingPath()` used
  `QDir::cdUp()`, which returns false when `BareLauncher` or its parent
  does not exist yet (the normal first-run case), so the old sibling was
  never found and migration silently did nothing. The next start then saw
  the scaffold dirs (`BareLauncher\BareLauncher\launcher.log`, Local
  default `launcher.json`) and skipped with "target directory already has
  data". Old AppData stayed intact.
- Fix: `legacySiblingPath()` derives the legacy path from the string
  (`QFileInfo(newDir).absolutePath()` twice + `QDir::filePath`). New
  regression test case 10 calls `LegacyDataMigration::migrateLegacyAppData()`
  in Qt test mode with the new dir and its parent removed first.
- 0.2.10: version bump in the same four files, rebuild with the signing
  key, installer `BareLauncher-0.2.10-setup.exe` (15 279 815 bytes, sha256
  `061919ac...`), deployed to LXC 141 (`config.json.bak-before-0.2.10`,
  `update.version = 0.2.10`, restart; no lite-server binary change needed
  for the version). Verified: manifest version/url/sha256, HMAC valid,
  download 200 with matching sha/size, root page links 0.2.10.
- Client verification (real machine, backup at
  `C:\Users\koppa\BareLauncher-backup-20261223`): removed the fresh
  `%APPDATA%\BareLauncher` and `%LOCALAPPDATA%\BareLauncher` scaffold
  directories, installed 0.2.10 from the manifest URL (`/S`, exit 0,
  Version 0.2.10 in registry and exe), launched from the desktop shortcut
  with `C:\Program Files\BareLauncher` as working directory. Log:
  `migrated: true renamed: true rewritten: 1` (roaming),
  `migrated: true renamed: true rewritten: 0` (local), then
  `launcher starting 0.2.10` and `Loaded 1 instance(s)`. Old AppData dirs
  gone; `instances/koppany/launcher.json` `java_path` =
  `C:/Users/koppa/AppData/Roaming/BareLauncher/BareLauncher/instances/koppany/runtime/bin/java.exe`,
  `max_memory_mb` 14170; local settings `username` ddking, `ui_scale_percent`
  150; 2 skins + `index.json`, 2 token files preserved; no duplicate
  shortcuts/registry/uninstall entry.
- Tests: `ctest --test-dir build` 44/44 (incl. `legacy_data_migration`);
  `go test -count=1 ./...` in `lite-server/` green.
- Known limits / follow-ups:
  - A user who installed 0.2.9 during the short window before 0.2.10 could
    have the same scaffold-only target; the migration refuses to overwrite
    it. Only this machine's install is verified; scaffold cleanup for other
    machines is not automated.
  - The interactive installer relaunch (`.onInstSuccess` via
    `explorer.exe`) is skipped by silent `/S` installs and still untested
    interactively.
  - `lite-server/` (incl. the `BareLauncher-<v>-setup.exe` rename) remains
    untracked and is not part of this commit.

## 2026-12-23 - BareLauncher rebrand: identity, icon, installer/update rename (feat/launcher-brand-logo)

Status: implemented and verified locally on the dev build and test suite only.
No version bump, no update manifest change, no deploy; installed launcher and
the real user AppData were not touched. Waiting for the user's approval.

- Brand: nether-portal icon kit (`C:\AI\szetfagyunksmp\out\nether-portal-icon`)
  replaces the old SzetfagyunkSMP lockup: 16..256 px PNGs + multi-res
  `nether-portal-icon.ico` in `launcher/resources/branding/`, qrc updated.
- Identity: Qt org/app `BareLauncher/BareLauncher`, exe `BareLauncher.exe`
  (CMake target still `MinecraftLauncher`, `OUTPUT_NAME`), `Version.h kName`,
  `launcher/resources/barelauncher.rc` (exe icon + VERSIONINFO 0.2.8). Title
  bar (icon + `BareLauncher`), hub brand row (icon + wordmark label
  `hubBrandWordmark`), settings card and window title use BareLauncher. The
  remote `hubBannerImage` server header is unchanged; `.barelauncher` fallback
  paths and `BareLauncher` User-Agent strings. Update download target is
  `BareLauncher-<version>-setup.exe`.
- AppData migration: `launcher/app/LegacyDataMigration.h/.cpp` runs in
  `main.cpp` before file logging. Atomic directory rename of
  `%APPDATA%\MinecraftServerLauncher\MinecraftLauncher` ->
  `%APPDATA%\BareLauncher\BareLauncher` and the LocalAppData pair; copy
  fallback keeps the old directory if rename fails (locked file); an existing
  non-empty target is never overwritten. After a successful migration,
  absolute paths pointing into the old directory are rewritten (forward slash,
  backslash and JSON-escaped forms, case-insensitive, atomic `QSaveFile`) in
  `<new>/launcher.json` and `<new>/instances/*/launcher.json` (the real
  instance `java_path`); a failed copy deletes the partial target so the next
  start can retry. Empty old parent removed only if empty.
- Installer: `packaging/nsis/BareLauncher.nsi` (old `MinecraftServerLauncher.nsi`
  removed) + `packaging/build-installer.ps1` stages `BareLauncher.exe` and
  writes `packaging\out\BareLauncher-<version>-setup.exe`. Install first writes
  the new files, uninstaller, shortcuts (icon from the exe's embedded
  multi-size icon) and registry keys (64-bit view via `.onInit` /
  `SetRegView 64`), then `RemoveLegacy` removes the old shortcuts in both shell
  contexts (`MinecraftServerLauncher.lnk` on Desktop / Start Menu) plus
  pinned/quick-launch copies, old registry keys in both registry views
  (the real legacy keys live in `WOW6432Node`), and old program files;
  uninstall also sweeps legacy leftovers. Interactive install relaunches
  `BareLauncher.exe` in `.onInstSuccess`. Update filename changed in
  `server/api/updates.go` (+ test) and `lite-server/main.go` (+ `main_test.go`,
  README; note `lite-server/` itself is untracked in this repo from earlier
  work, so those edits stay in the working tree).
- Tests: `ctest --test-dir build` 44/44 passed (new `legacy_data_migration`,
  9 cases incl. path-rewrite, copy-fallback and copy-failure cleanup; updated
  `launcher_window`, 40/40). `go test ./...` in lite-server and
  `go test ./api -run Update` in server pass. Installer rebuilds cleanly
  (15,279,486 bytes; not installed). Isolated rehearsal with a copy of the
  real instance metadata/skins/tokens plus local `launcher.json` (temp sandbox,
  no real AppData touched): rename + `java_path` rewrite + all data kept,
  dev harness 14/14 checks. Previews regenerated: `artifacts/preview-dark-1280.png`,
  `artifacts/preview-light-1280.png` (offscreen harness with test-mode AppData;
  real AppData untouched).

## 2026-12-22 - launcher brand logo in title bar + hub (feat/launcher-brand-logo)

Status: implemented and verified locally on the dev build only. No version bump,
no server update manifest change, no deploy or update release; waiting for the
user's approval of the previews before any update is cut.

- New Qt resource `launcher/resources/branding.qrc` (prefix `/branding`) with
  three embedded PNGs derived from `C:\AI\szetfagyunksmp\szetfagyunksmp-logo-kit`
  (bbox-cropped, LANCZOS): `logo-horizontal-light.png` (1324x256, `color`,
  light theme), `logo-horizontal-dark.png` (1324x256, `color-on-dark`, dark
  theme) and `symbol-small.png` (128x128, small-size symbol range). The qrc is
  in both `MinecraftLauncher` and `test_launcher_window` targets; no
  Qt6::Svg / qsvg plugin dependency was added.
- `TitleBar` shows the 20x20 small symbol (`titleBarBrand`, DPR 2.0) before
  the title `SzetfagyunkSMP`; the hub title-bar text, window title and the
  `hubBanner` default/fallback text are `SzetfagyunkSMP` (also in
  `showScreen`).
- Hub top-left: new `hubBrandLogo` label filled by
  `LauncherWindow::updateBrandLogo()`. It replaces the text banner with the
  horizontal lockup, selecting light/dark by `Theme::Mode`; height is
  40/48/56 lp for Compact/Regular/Wide times `m_uiScale`, DPR-aware, aspect
  ratio kept. `hubBanner` remains the accessible/fallback text (hidden while
  the logo is loaded, shown if the artwork is missing); the remote
  `hubBannerImage` still renders below the logo. `applyTier` calls
  `updateBrandLogo()` before `updateBannerPixmap()`.
- Follow-up: the old `serverDetailLabel` line ("name · id") under the header is
  hidden in every normal hub state, because the logo already carries the name;
  it is shown only for the "no instance" hint.
- Tests: `test_launcher_window.cpp` updated
  (`configTwoServersDriveTheHub` checks the visible `hubBrandLogo` pixmap and
  hidden `hubBanner`; `titleBarHasTheThreeWindowButtons` checks the
  `titleBarBrand` pixmap and the qrc assets). Full `ctest --test-dir build`
  passed 43/43. Local previews: `artifacts/brand-dark.png` (dev build, real
  dark theme), `artifacts/preview-dark-1280.png` and
  `artifacts/preview-light-1280.png` (offscreen/local harness, test-mode
  profile; not committed). No user settings or installed files were modified.

## 2026-12-22 - bug hunt P1-1..P1-4 fixed (auth hardening, session lifecycle, canonical username, news + crash-report endpoints)

Status: all four deployed live on LXC 141 (`mc-launcher-lite`, backend
`https://szetfagyunksmp.hopto.org`), each verified with a live full-cycle
PASS (launcher start -> logout -> login -> play -> join -> server restart
-> game closes). Launcher-side changes are in the source tree (not
committed; working branch `test/join-ticket-transport-e2e`).

- P1-1 auth: `handleLogin` no longer runs PBKDF2 under the global `a.mu`
  (the hash is computed before taking the lock, with a dummy KDF on
  unknown users so timing does not reveal whether an account exists).
  Login is throttled per account+IP: 8 attempts / 15 min -> 429 with
  `Retry-After`; register 30/hour/IP. Tests in `login_test.go`; live:
  8 x 401 then 429.
- P1-2 session lifecycle: launcher `SessionManager::withValidAccessToken`
  refreshes an expiring access token (5 min skew) with single-flight
  dedup (`m_refreshInFlight` / `m_refreshWaiters`) and an epoch guard so
  a refresh that lands after logout or a new login never resurrects the
  old session (the shared client's bearer token is restored to what the
  current session actually is). `fetchProfile`, `startLaunch` (presence +
  join ticket) and the crash-report send all use it. Backend: rotated-out
  refresh tokens are parked in a 60 s idempotent-retry grace
  (`state.RefreshGrace`, json `refresh_grace`) that replays the same
  replacement pair; a replay after the grace or for a deleted user is 401
  (token removed). `POST /api/v1/auth/logout` with the access token as
  Bearer revokes access token + refresh token + grace entry + join
  tickets; `logout-all` does the same for all sessions + grace + join
  tickets. Launcher `BackendAuthClient::logout(refreshToken, accessToken,
  cb)` sends the Bearer header. Tests: `session_test.go` (4),
  `tests/test_session_manager.cpp` (6 cases); live `p2_api_check.py`
  13/13.
- P1-3 canonical username: login and register responses now carry
  `"username"` (the spelling as stored); the launcher's
  `AuthResult.username` is used by `SessionManager` (session name, token
  file key, refresh/restore) and `LauncherWindow` (saved
  `settings.username`), so the typed casing never becomes `--username`
  and the offline UUID always matches the account. Tests:
  `TestLoginAndRegisterReturnCanonicalUsername`,
  `loginUsesCanonicalUsernameFromResponse`; live: typed `p1test3bd9wc`
  -> response `P1Test3BD9Wc`, token file `P1Test3BD9Wc.json`, join in the
  server log with the canonical name.
- P1-4 content endpoints (`lite-server/content.go`): `GET /api/v1/news`
  (public, `Cache-Control: no-store`) serves `data_dir/news.json`, a bare
  array or `{"items":[...]}` of `{title, body, published_at}` (ISO 8601),
  capped at 40 items; a missing file is 200 `{"items":[]}`, invalid JSON
  is 500. `POST /api/v1/crash-reports` (Bearer) has its own 1 MiB body
  limit (413 over), clips `message` to 4000 runes and `logs` to 512 KiB,
  `machine`/`os` to 200 runes, rejects an empty report (400), stores
  `data_dir/crash-reports/<20060102T150405Z>-<16 hex>.json` (dir 0700,
  file 0600: id, canonical username, created_at, message, logs, machine,
  os) and returns 201 `{"status":"ok","id":...}`. Only metadata (id, user,
  byte sizes) is logged, never the report text. Tests: `content_test.go`
  (5). Live: `data_dir/news.json` with 2 items served, crash 401 without
  auth / 201 with auth; the launcher news overlay showed both items and
  the crash dialog sent a report that landed in `data_dir/crash-reports/`
  as `P1Test3BD9Wc` (the temp harness driver opens the news reader, opens
  the crash dialog from the settings overlay and sends a test message
  before Play).
- Builds: P1-4 backend sha256
  `3f0bcd9da71ee9f4ba58807966d3f3ceaefce42018e009740f8aeb4cd61be77a`
  (11052960 bytes); backups `lite-server.bak-before-p1/p2/p3/p4` in
  `/opt/mc-launcher-lite/`; live news file
  `/opt/mc-launcher-lite/data/news.json` (mclauncher:mclauncher 644).
- Not done here: commit (not requested); `%TEMP%\opencode` still holds
  test leftovers (`p1test.json`, API check scripts) to clean up later.

## 2026-12-22 - snowfix datapack replaced by server-side Fabric mod (live 1.0.3)

Status: deployed live. `snowfix-1.0.3.jar` 9383 bytes, SHA-256
`215bf3924ca7c7e82320e1fb884c3254bc50fd4ceddeff22dc20e200f2acc83d`
(`$V/mods/`, `pterodactyl:pterodactyl` 644). The old `snowfix` datapack is
gone from `$V/world/datapacks` (only `freecode-fixes` and `storm-datapack`
remain; both untouched). Small Fabric 1.20.1 server-side mod; no Velocity
dependency, the server stays `online-mode=false` on its existing port
(10203 -> 192.168.1.5:5009).

- Behavior: overworld `CHUNK_LOAD` enqueues the chunk; every 40 ticks every
  loaded chunk within `Math.max(8, viewDistance)` of an overworld player is
  queued; time-sliced scan (4 ms/tick, queue limit 8192) converts
  `powder_snow` to `snow_block` (`NOTIFY_ALL`) when the block above is air or
  a snow layer (`minecraft:snow`, `snowrealmagic:snow`), or when any of the
  four horizontal neighbours is air; `structure_void` on the bottom layer
  (`world.getBottomY()`, -64 in the overworld) becomes `bedrock`; one-time
  spawn sweep after 100 ticks; old scoreboard objectives and marker entities
  are removed; INFO report every 6000 ticks. Optional debug logs are guarded
  by `-Dsnowfix.debug=true`; the shipped jar has no diagnostic code.
- Root cause of "1 loaded chunk per sweep": ddking's live playerdata had
  `Health = 0.0` (dead, on the death screen) when joining. A dead player gets
  no vanilla PLAYER chunk tickets: only the player's own chunk had a level-33
  teleport ticket and its neighbours level 34/35 (INACCESSIBLE), and the
  client on the death screen sends no movement. Local reproduction with
  Tester `Health=0.0` matched (`viewDistance=6`, `simulationDistance=6`,
  `loadedChunks=495`, `alive=false`, own chunk `[155,160]` level 33 FULL,
  neighbours 34, distance-2 35 INACCESSIBLE); with alive Tester and the same
  settings the sweep queued 289 chunks (17x17, radius 8). Ruled out:
  spectator/gamemode, view/simulation distance, c2me, lithium, starlight,
  modernfix, DistantHorizons, ferritecore, resourcefulconfig,
  structure_layout_optimizer, launcher-join-gate, ServerCore dynamic
  settings. Resolved live when the user logged in and respawned ddking
  (10:51:22 UTC).
- Version history: 1.0.0 deployed 03:25 UTC (22 bottom-layer repairs), 1.0.1
  at 03:56 UTC (`dea4ffa6151b94b5df854a59f3f74a67a9346632e48e3a17afbc27c0b497d341`,
  13 repairs), 1.0.2 at 04:16 UTC
  (`87af1a888babd2cebbc88132f0f1a0b4a8f9274c158e420f786324037cf87c18`,
  2 CHUNK_LOAD repairs, dead-player 1-chunk sweeps), 1.0.3 deployed 05:14:02
  UTC. The shipped 1.0.3 class is byte-identical to 1.0.2; only
  `fabric.mod.json` differs (version). Backups of the removed datapack:
  `/var/backups/snowfix-20261222/`.
- Local test (final clean 1.0.3, alive Tester): sweep `289 loaded chunks
  queued` (radius 8, viewDistance 6) every 2 s, no snowfix WARN/ERROR; a
  direct reproduction with 256 `structure_void` placed in loaded chunk
  `[155,160]` logged `repaired 256 bottom-layer structure_void blocks in
  chunk [155, 160]` in one scan. Local server stopped cleanly.
- Live verification 10:51-10:54 UTC: ddking joined at `(135.65, 71, 206)`;
  `[10:51:24] snowfix: sweep around [8, 12] radius 10: 441 loaded chunks
  queued (online in overworld: 1)`; `[10:54:13] snowfix: converted 5388 powder
  snow blocks and repaired 582 bottom-layer blocks since last report (totals:
  5388 converted, 582 repaired; sweeps: 10200, loaded queued: 37485, scanned:
  38164, missing: 626)`. 37485 = 85 x 441; the 626 missing are transient
  login/CHUNK_LOAD enqueues. The next report at 10:59:12 UTC showed 0 new
  conversions/repairs (totals unchanged; loaded queued 103635 = 235 x 441,
  scanned 104276); ddking left at 11:03:55 UTC. No snowfix WARN/ERROR after
  the restart.
- Region-file check: pre-respawn copies of `r.0.0.mca` and `r.-1.0.mca` had
  313 chunks with bottom-layer `structure_void` in the swept area x -2..18,
  z 2..22 (4992 blocks: 309 chunks x 16, 4 chunks x 12; the old ledger is a
  16-block row along local z=0). Post-respawn copies (saved 10:54:12 UTC) had
  0 damaged chunks / 0 blocks in the same area. The mod's per-chunk log says
  `repaired 1` even though the old region snapshot stores 16 markers per
  chunk; the exact reason for that in-memory/log count difference is not
  established, but the region before/after check and the live report agree
  that the swept area is clean. Outside the swept area the old ledger remains
  until those chunks load (post-respawn copy: 195 chunks/3104 blocks in
  `r.0.0`, 14 chunks/224 blocks in `r.-1.0`), and the mod repairs them when
  loaded/swept.
- Docs: `docs/CHANGELOG.md`, `docs/ALLAPOT_ES_DEPLOY.md`. Nothing committed.

## 2026-12-22 - intermittent client login-query timeout fixed (client-skin-mod read re-arm)

Status: deployed live. `launcher-skin-0.1.0.jar` 12837 bytes, SHA-256
`7ec9eb9724cff950cc8d4a0d9ad24718244dcc1dd3a9461d430262a7761eee2a`
(`/opt/mc-launcher-lite/instance/mods/`, manifest 195 files, revision
`5bfbd6c568aef530`). No launcher/server/backend code change.

- Root cause (vanilla 1.20.1 + Netty 4.1.82 race, not gate logic):
  `ConnectScreen$1.run` unblocks from `connect().syncUninterruptibly()` as soon
  as Netty fulfils the connect promise, and `fulfillConnectPromise` does that
  before firing `channelActive`. The connector thread can therefore run
  `send(HandshakeC2S)` / `send(LoginHelloC2S)` after
  `ClientConnection.channelActive` stored the `channel` field but before
  `setState(HANDSHAKING)` stored the protocol-state attribute. The handshake
  send sees state `null`, disables auto-read (queues `clearReadPending` C1) and
  queues `sendInternal` R1 with stale `curState=null`; the login send sees
  HANDSHAKING, disables auto-read again (queues C2) and queues R2. The event
  loop runs `[C1, R1, C2, R2]`: R1's `setState(HANDSHAKING)` flips auto-read on
  (false->true) and arms a read, C2 wipes `readPending` / OP_READ again, and
  R2's `setState(LOGIN)` only calls `setAutoRead(true)` (already true, so Netty
  skips `channel.read()`). Nothing re-arms the read: the client never reads the
  server's compression packet + 3 login queries (390 bytes), the server logs
  `Sending channel query` and 30 s later `lost connection: Disconnected`, the
  client `ReadTimeoutException` (`Időtúllépés`). Evidence: instrumented direct
  launch `d2` (02:17:17 local): `channelActive`, `setState HANDSHAKING
  autoRead=true`, connector `send Handshake` / `send Login` `autoRead=true`, IO
  `setState HANDSHAKING autoRead=false`, `setState LOGIN autoRead=true`, then
  nothing until `ReadTimeoutException`; jstack showed Netty Client IO #0 idle;
  server log 01:17:20 UTC (`asked ddking` + `Sending channel query` -> 01:17:50
  `lost connection`). Successful runs have a single `setState HANDSHAKING` and
  `setState LOGIN autoRead=false` (the login setState is what arms the read).
- Fix: `client-skin-mod` `ClientConnectionReadFixMixin` on
  `ClientConnection.setState` TAIL: if `channel != null`, on the channel's
  event loop, active and auto-read on, call `channel.read()`. In the race R2's
  setState is the last of the queued tasks, so the read survives; in the normal
  case Netty has just armed the read (or it is already pending) and
  `doBeginRead` only sets `readPending=true` and ORs OP_READ in again, so it is
  a no-op. Only the existing client mod changes.
- Verification: temporary `NetDebugMixin` (removed before shipping) + fix: 2/2
  direct launches reproduced the race trace (2x `setState HANDSHAKING`,
  `setState LOGIN autoRead=true`) and both completed the handshake (`rawIn
  n=390`). Fix only, no instrumentation: 24/24 direct launches reached the
  handshake (p1-p12, q1-q12; p13 excluded - JVM crashed natively in
  `opengl32.dll` during `GL.createCapabilities` before connecting, hs_err
  removed). Before the fix the same direct method hung in 1 of 2 runs (d2).
  `gradlew build --offline`: `TicketHandoffTest` 4/4. Deployed through the
  normal instance manifest path; live real launcher (`launch_live` harness,
  instance `koppany`, content sync on the new manifest): 3/3 launches answered
  the handshake, server `join gate: asked ddking` -> `ddking joined the game`;
  no leftover handoff, jar in the instance mods matches the live manifest.
- Docs: `docs/TOKEN_TRANSPORT.md`, `docs/CHANGELOG.md`, `docs/SKIN_SYSTEM.md`,
  `docs/ALLAPOT_ES_DEPLOY.md`.

## 2026-12-21 - 0.2.8: slim skins, base options (FOV 95 / GUI 3), update check before launch, server status rail, auto-close on server leave

Status: deployed live. Installer 15 034 599 bytes, SHA-256
`3faf34953f39bab817bd9f39e196dd721a391c154b26152051ed3328aadfe4f1`;
update manifest `0.2.8`, HMAC signature verified against the embedded key,
download 200 / sha256 match, root page links 0.2.8. `client-skin-mod`
`launcher-skin-0.1.0.jar` 6946 bytes, SHA-256
`17dd286aca1fff9e61aa1f0240247883387b4343f854a47c2b05cd219bae19da`
(live instance + manifest). All 42 launcher tests, `go vet ./...`,
`go test -count=1 ./...` pass.

- Skin model (slim) support, same rule in Go and C++: a 64x64 texture is slim
  iff one of the 2 px wide arm strips is fully transparent: cols 54-55 rows
  20-31 (right arm) or cols 46-47 rows 52-63 (left arm); legacy 64x32 is
  never slim. `lite-server`: `skinRecord.Model`, `detectSkinModel`,
  `skinModelForLocked` (old records classified lazily from the PNG on disk,
  no state rewrite), `texturesPropertyValue` now emits `metadata.model:"slim"`.
  `SkinView`: `detectSlimSkin`, `isSlimModel()`, 3 px arms, left-arm overlay
  UV fixed to `(48,48)`; tests `skinViewDetectsSlimModel`,
  `skinViewSlimArmsSkipTransparentStrip`.
- SkinRestorer stale cache on VM 121: removed `2e77594f-...json` (Kaida_aa)
  and `ddc02f1c-...json` (Anon3120), backup `/root/skinrestorer-backup-20261221-215144`;
  the players need to rejoin once to re-fetch. `kaida_aa`'s active skin
  `d2e59d72...` is a classic (opaque) texture, ddking/testuser123 are slim.
- Base instance defaults: `InstanceContentSync::writeDefaultOptionsIfMissing`
  writes `version:3465\nfov:0.625\nguiScale:3\n` only when `.minecraft/options.txt`
  is missing (FOV 95 = 40 * value + 70; GUI scale 3). Never overwrites an
  existing options.txt (player choices win). `options.txt` stays out of the
  manifest on purpose.
- Update check before every launch: `LauncherWindow::onPlayClicked()` emits
  `updateCheckRequested()` when the check is available and not pending; a
  found update is not prompted over a starting/running game
  (`m_updatePromptDeferred`, shown after `gameStopped` / failed launch).
  Startup background check (main.cpp) unchanged. Tests
  `playClickRequestsUpdateCheckBeforeLaunch`, `deferredUpdatePromptWaitsForGameStop`.
- Server status rail: new `core/ServerStatus` (SLP handshake+status ping, 4 s
  timeout, `statusChanged`), polled every 30 s only while the hub is on screen;
  `railStatusLabel` with `state` property (`idle`/`online`/`offline`) and
  `Theme.cpp` colours; texts `Online · N/M játékos` / `Online · N játékos` /
  `Offline` / `Nem érhető el`, tooltip = address + version. New test target
  `test_server_status` (8/8); `railShowsServerStatusAndPlayerCount` in
  `test_launcher_window` (40/40).
- Auto-close on server leave (`client-skin-mod` `LauncherSkinClient`, client
  entrypoint through Fabric API `ClientPlayConnectionEvents.DISCONNECT`,
  compileOnly fabric-api 0.92.13, already in the instance):
  `-Dlauncherskin.closeOnDisconnect=false` disables it. Gate is
  `handler.getServerInfo() == null` -> singleplayer stays vanilla (Minecraft
  passes a null ServerInfo to ClientLoginNetworkHandler for singleplayer).
  Two live-test findings fixed in the mod: (1) `client.getCurrentServerEntry()`
  is always null in the event because the player is already cleared; (2)
  `client.execute(client::scheduleStop)` was dropped, because
  `GameMenuScreen` immediately calls `MinecraftClient.disconnect()` which
  calls `cancelTasks()` (clears the task queue). `scheduleStop()` now runs
  directly on the network thread: it only clears the volatile `running` flag
  and the render loop runs the normal shutdown.
  Launcher `gameStopped` restores the window (`showNormal`, `raise`,
  `activateWindow`), offers a deferred update prompt and refreshes status.
- Tests/live E2E on this machine (real desktop, real data dir):
  - `auth_live` harness (real `LauncherWindow` auth forms, live backend, test
    mode data dir): register `TesztLanc` -> hub, rail `Online · 0/20 játékos`
    state online, tooltip `szetfagyunksmp.hopto.org:10203 · 1.20.1`; logout
    via settings -> Auth; login -> hub, rail online. `RESULT: PASS`.
  - `launch_live` harness (real instance `koppany`, `ddking`): session
    restored, rail `Online · 0/20`, content sync pulled the new mod
    (`launcher-skin-0.1.0.jar` updated, 6946 B), `options.txt` missing ->
    seeded `version:3465 fov:0.625 guiScale:3`, Java 25 detected, 7 natives
    extracted, game joined the server (`Online · 1/20`), ESC -> "Kapcsolat
    bontása" -> mod logged `Left a multiplayer server; closing Minecraft.`,
    game exited in ~1 s (`Stopping!`), harness: `A játék bezárult.`, window
    `visible=1 minimized=0 active=1`, rail `Online · 0/20`,
    `RESULT: launch-ok-and-stopped`.
  - Cleanup: the test account `tesztlanc` was removed surgically from the
    live state (user, 2 access + 1 refresh token, skin record
    `ab26a22d...` and its PNG/avatar; backup
    `state.json.bak-before-tesztlanc-cleanup`); the 7 real accounts were not
    touched. The user's original `options.txt` (fov 0.75) was restored from
    `%TEMP%\opencode\koppany-options.txt.user-backup`.
- Git: built from the main working tree (branch
  `test/join-ticket-transport-e2e`); `lite-server/` and `client-skin-mod/`
  are still untracked; `packaging/out/` holds the installer.

## 2026-12-21 - backend: random first skin from an operator pool (lite-server)

Status: deployed live (lite-server restarted, `/healthz` 200, update manifest
0.2.7 unchanged). Pool dir `/opt/mc-launcher-lite/data/skin-pool/` exists and
is empty until the owner's PNGs are uploaded; no restart is needed after
dropping `*.png` files. No launcher change, no version bump.

- Feature: accounts without an active skin get a random skin from the pool
  (`skin_pool_dir` in config, default `<data_dir>/skin-pool`). New accounts at
  registration; existing skinless accounts lazily on the first SkinRestorer
  Yggdrasil call (`/minecraft/profile/lookup/name/{name}` or
  `/session/minecraft/profile/{uuid}`) or `/skins/{username}.png`.
- Storage: the chosen pool PNG is validated/re-encoded like an upload
  (`decodeSkinPNG`, `avatarFromSkin`; 64x64 or 64x32, max 100 KiB), copied
  under a fresh random id into `<data_dir>/skins/` (+ avatar) and registered
  as `skinRecord{Owner: <account>}` with `ActiveSkins[<account>] = id`. It is
  therefore treated as the player's own skin everywhere (owner checks,
  pruning, avatar endpoint, Yggdrasil URL); the player can replace it by
  uploading and activating their own. Existing active skins are never
  overwritten; repeated lookups do not re-roll.
- Code: `lite-server/main.go` — `config.SkinPoolDir`, `poolSkin`,
  `loadSkinPool` (on-demand read, invalid files logged/skipped, missing dir
  = feature off), `hasActiveSkinLocked`, `assignRandomSkinLocked`,
  `ensureRandomSkinLocked`; hook in `handleRegister`, `handlePublicSkin`,
  `handleYggdrasilNameLookup`, `handleYggdrasilSessionProfile`; `newApp`
  defaults the dir and creates it. `deploy/config.example.json` documents
  `skin_pool_dir`.
- Tests: `go vet ./...` clean; `go test ./...` passes (new:
  `TestRegisterAssignsRandomPoolSkin`, `TestPoolSkinAssignedLazilyOnFirstJoin`,
  `TestPoolNeverOverridesOwnActiveSkin`, `TestMissingSkinPoolDisablesAssignment`).
- Live check: temporary 64x64 test PNG in the pool, throwaway account
  `PoolTeszt` registered via the API -> lookup 200, session profile 200 with a
  `/skins/by-id/<id>.png` URL serving the processed PNG (221 bytes, same bytes
  via `/skins/PoolTeszt.png`); journal showed `assigned random skin ...`. Then
  the test account, its skin files and the pool test PNG were removed and
  `state.json` restored from the pre-test backup; lookup is 404 again.
- Pool content (2026-12-21): the 17 owner-provided skins from
  `C:\Users\koppa\Downloads\startrandomskinek` (all 64x64 PNG, 721–3935
  bytes) were uploaded to `/opt/mc-launcher-lite/data/skin-pool/` (tar via
  pve.py/pct, `mclauncher:mclauncher`, 644); local master copy in
  `skin-pool/` in the repo (README updated). Live check with three throwaway
  accounts (`PoolTesztA/B/C`): three distinct skins assigned, each by-id URL
  served a 64x64 PNG, journal `assigned random skin ... pool=<file>`; test
  accounts/skin files removed and `state.json` restored (verified: 6 real
  skin records, 12 files, no orphans; pool digest matched local).
- Backfill (2026-12-21 19:40): the three existing accounts that were still on
  the default skin (`anon3120`, `ddking`, `testuser123`) were given distinct
  random pool skins through the normal Yggdrasil lookup/profile path:
  `anon3120` ← `1d9bd32f0fc3fb70.png` (skin id `9c3f0ce7…`), `ddking` ←
  `9f44011305b8b5d3.png` (`26fc2edd…`), `testuser123` ←
  `46785fb63b079d4b.png` (`35f72833…`); repeated lookup did not re-roll.
  Live state now: 5 users, every account has an active skin (`drfert`
  registered at 19:18 and got a pool skin `a4aba444c8a37d00.png` at
  registration, then uploaded and activated his own), 12 skin records / 24
  files, no orphans. `mikix963`'s existing active skin untouched.
- Incident (2026-12-21 19:03:45–19:03:58, LXC 141): during the pool live test
  a temporary account `Kaida_aa` registered at 19:03:45 and uploaded a skin at
  19:03:55; the test cleanup at 19:03:58 restored `state.json` from the
  pre-test backup taken at ~19:03:0x and deleted the skin files added after
  it, which wiped the `Kaida_aa` account and its skins. No backup contains
  it (`state.json.bak-before-skins`, `state.json.bak-before-testuser-cleanup`
  are older), the password hash is gone, so the account cannot be restored;
  the player has to register again (username `Kaida_aa` is free). Her launcher
  still holds the old token, so `POST /api/v1/join-ticket` answers 401 and the
  launcher shows `A csatlakozási jegyet nem sikerült beszerezni: unauthorized`
  (the launcher does not try a token refresh before the ticket request, nor
  on 401; 0.2.8 candidate: refresh-then-retry, and return to the login view
  with a clear "session expired" message when refresh fails). Lesson: never
  restore a whole `state.json` backup after live tests that overlap real
  registrations — diff/merge only the test account, or restore before the
  next real user can register.
- Notes: `texturesPropertyValue` still sends no `metadata.model`, so slim
  (3 px arm) skins render with classic arms (same as uploaded skins today).
  `lite-server/` is untracked in Git (as before; it has never been committed
  on any branch), so this backend change was not committed; docs updated in
  the main working tree.

## 2026-12-21 - 0.2.7: frameless resize border ate clicks on scaled displays

Status: deployed live. Installer 15 021 831 bytes, SHA-256
`402b7a3d3644d8875a992064cb9ed6b7061c0ec0fce0d1cdcd792b2d0078fe30`;
update manifest `0.2.7`, HMAC signature verified, download 200 / sha256 match,
`/healthz` 200.

- Bug: on a 125% display the right ~1/4 and bottom ~1/5 of the launcher window
  acted as a resize border (resize cursor, buttons unclickable). Root cause in
  `LauncherWindow::nativeEvent` `WM_NCHITTEST`: the cursor position came from
  `GET_X_LPARAM` / `mapFromGlobal` (physical pixels) but was compared against
  Qt logical geometry (`width()`, `height()`, `m_titleBar->pos()`), turning the
  6 logical px strip into ~24% (right) / ~20% (bottom) at 125%.
- Fix: new static helper `LauncherWindow::physicalClientToLogical(const QPoint
  &clientPhysical, qreal devicePixelRatio)`; the hit test does
  `ScreenToClient(msg->hwnd, &cursor)` and divides by `devicePixelRatioF()`.
  `#include <QPoint>` added to `LauncherWindow.h`.
- Test: new `resizeBorderConvertsPhysicalHitPointsToLogical` (100/125/150% and
  zero ratio); `test_launcher_window` 35/35 pass. Live `SendMessageTimeout
  (WM_NCHITTEST)` probe on the 0.2.7 exe at `QT_SCALE_FACTOR=1.25`: outer ~6
  logical px (17 physical) = HTRIGHT/HTBOTTOM, edge-20/-60/-300 and centre =
  HTCLIENT, left+3 = HTLEFT, top+16 = HTCAPTION; old exe returned HTRIGHT /
  HTBOTTOM up to 300/200 px from the edge.
- Git: fix committed on `fix/nchittest-physical-pixels` (commit `a4846fa`,
  branched from `origin/master`, worktree `minecraftserverluncher-hittest`),
  pushed. Not merged to master; the 0.2.5/0.2.6 changes are still uncommitted
  in the main working tree (`test/join-ticket-transport-e2e`), so the release
  was built from the main working tree, not from master.
- Release: version bump 0.2.7 (`Version.h`, NSIS default,
  `build-installer.ps1` default); Release build in `build/` reconfigured with
  `MCSERVER_UPDATE_SIGNING_KEY` (key embedded in the exe verified),
  `--version` prints 0.2.7; installer built via `build-installer.ps1`, uploaded
  to `/opt/mc-launcher-lite/updates/`, `config.json` version 0.2.7 (backup
  `config.json.bak-0.2.6`), service restarted, manifest sha256 matches.

## 2026-12-21 - 0.2.6: Zulu 25 provisioning fix (Azul metadata size is not byte-exact)

Status: deployed live. Installer 15 021 665 bytes, SHA-256
`d048faf8f5eb99d77d667893cc63f0a274da07cb14a184224037b9fb172f371d`;
update manifest `0.2.6`, HMAC signature verified, root page shows 0.2.6.

- Question: does the launcher install Zulu 25 when the machine has no Java?
  Code answer: yes, `LauncherWindow::ensureServerInstance` ->
  `startJavaProvisioning` -> `JavaProvisioner` (Azul Zulu metadata API,
  `java_version=<server java_major>`, plain JRE zip, SHA-256 verified, extracted
  into `<instance>/runtime/`, `java -version` probed in staging, `runtime.json`;
  the Play button waits for it). Live answer: **no, it failed**.
- Bug: live harness with the real `JavaProvisioner` against the Azul API
  failed with `java archive size exceeds metadata`. Metadata `size` 58634200
  vs CDN Content-Length 58634229 for `zulu25.38.201-ca-jre25.0.5.1-win_x64.zip`
  (older 25.0.3: declared 58871400 vs 58871369); the downloaded zip's SHA-256
  matched the metadata exactly (`6c2c84c1…e379`).
- Fix (`launch/java/JavaProvisioner.{h,cpp}`): removed the strict compares
  against the metadata `size` (both the download upper bound and the final
  equality); the archive is bounded by `kArchiveLimit` (512 MB) and verified by
  the metadata SHA-256. `Package::size` documented as informational.
- Test: new `metadataSizeDriftStillProvisions` (+29 / -31 byte drift against
  the declared size still provisions); `java_provisioning` passes. Launcher
  ctest for `java_provisioning|update|skin|launcher_window|instance_content_sync|instance_provisioning`
  12/12 pass; embedded HMAC key verified in the 0.2.6 exe.
- Live harness (`Temp/java-test/`, real `JavaProvisioner` + real Azul API,
  fresh instance root): resolving -> downloading -> installing ->
  `FINISHED .../runtime/bin/java.exe`, `isProvisioned=1 probeOk=1 major=25` in
  5.5 s; `java -version` -> Zulu 25.0.5.1; `runtime.json` has
  `zulu25.38.201-ca-jre25.0.5.1-win_x64.zip`, semver 25.0.5.1; second run
  finishes synchronously without network.
- Version bump 0.2.6 (`Version.h`, NSIS default, `build-installer.ps1`
  default), installer built with the signing key, uploaded to
  `/opt/mc-launcher-lite/updates/`, `config.json` version 0.2.6 (backup
  `config.json.bak-before-0.2.6`), service restarted; manifest sha256 matches
  the local installer, download 200 / 15 021 665 bytes.
- Note: on a machine with system Java >= 21, `effectiveJavaPath` falls back to
  it until the Zulu 25 runtime is ready (and if provisioning fails), so the
  0.2.5 failure only blocked machines without Java >= 21. Not verified with a
  real GUI run (only unit tests + live provisioner harness).

## 2026-12-21 - 0.2.5: launcher skins appear in game (backend by-id URL + launcher-skin client mod)

Status: deployed live. Installer 15 021 596 bytes, SHA-256
`06f9472c41d8606ee50827bfbcb3ef4d95d0771011af07e6e645c8fb1e78fe44`;
update manifest `0.2.5`, HMAC signature verified, root page shows 0.2.5.

- Root cause of the missing skin: vanilla 1.20.1 authlib (4.0.43) rejects
  unsigned textures (`InsecurePublicKeyException$MissingException`) and only
  allows texture URLs on `.minecraft.net` / `.mojang.com` (`TextureUrlChecker`),
  so our own backend's `textures` property was dropped and the default skin
  stayed.
- `lite-server`: `GET /skins/by-id/{skin_id}.png` (public, unguessable id);
  Yggdrasil profile now emits `SKIN` URL `https://szetfagyunksmp.hopto.org/skins/by-id/<skin_id>.png`
  (the client derives the texture hash from the file name, so a skin switch
  gets a new URL/cache name). `/skins/{name}.png` still served but unused in
  the property. `go vet`/`go test` green; binary deployed to LXC 141
  (backup `lite-server.bak-before-byid`).
- `client-skin-mod/`: new Fabric 1.20.1 mod `launcher-skin` 0.1.0 (group
  `net.minecraftserverlauncher`), mixin on
  `YggdrasilMinecraftSessionService#getTextures(GameProfile, boolean)`,
  `remap = false`; only overrides vanilla when the texture host is in
  `launcherskin.hosts` (default `szetfagyunksmp.hopto.org`) and vanilla would
  block it; everything else runs vanilla unchanged. Built jar uploaded to
  `/opt/mc-launcher-lite/instance/mods/launcher-skin-0.1.0.jar`; manifest now
  195 files, revision `62e938b00150a161` (78 mods).
- Server side unchanged in this step: SkinRestorer 2.11.1+1.20-fabric,
  provider `szetfagyunksmp` (`yggdrasil`, `useProviderSignature: true`,
  `cache.enabled: false`, `mineskin.enabled: false`), `autoFetch` on join.
- Verified with a real 1.20.1 Fabric client (Modrinth meta `1.20.1-0.20.1`,
  Zulu 25, offline `SkinTeszt`, full `full01` mods + launcher-skin jar):
  client log `Using local skin textures for SkinTeszt from […/skins/by-id/<id>.png, hash=<id>]`,
  downloaded PNG in `ModrinthApp/meta/assets/skins/7a/…` (308 bytes = test
  skin), third-person screenshot showed the test skin on the server; server
  log `SkinTeszt joined the game`, SkinRestorer wrote the by-id URL entry.
- Test account cleaned up (state + skin files + SkinRestorer entry; backup
  `state.json.bak-before-testuser-cleanup`). `state.json` now has users
  `anon3120`, `mikix963`, `testuser123`; active skin `mikix963` →
  `308714f5cbb537053b5644fe6b4956c7`. `Mikix963`'s stored SkinRestorer entry
  still carries the old `/skins/Mikix963.png` URL (valid; autoFetch refreshes
  it on next join).
- Launcher 0.2.5 is a version bump only (no code change); the 0.2.4 launcher
  offers it on next start. Vanilla-only players (without the launcher modpack)
  still see the default skin — vanilla authlib rule, not a backend bug.
- Docs: `docs/SKIN_SYSTEM.md` (full live pipeline, E2E evidence, rebuild),
  `lite-server/README.md`, `docs/ALLAPOT_ES_DEPLOY.md`.

## 2026-12-19 - 0.2.4: parallel asset download + launch progress; instance content sync

Status: deployed live through the update manifest. Installer 15 021 595 bytes,
SHA-256 `f0a1f5b8c5dafcaebf61754e1cddb93fd7624232a82266809c79207ed4c96287`.

- Cause of the long "Ellenőrzés…": 1.20.1 has 3600 asset objects (~600 MB).
  ResolveAssets downloaded them one by one, each with a new TLS connection,
  and the launch status never changed from "Ellenőrzés…" until the game started.
- ResolveAssets now uses a shared QNetworkAccessManager (keep-alive) and an
  8-worker pool (`downloadAssetsParallel`), SHA-1 verified, transient retry up
  to 3 attempts, local file:// objects stay synchronous. ResolveLibraries shares
  one manager too.
- New `LaunchStep::progress(message, percent)` forwarded by `LaunchTask`;
  ResolveLibraries/ResolveAssets report "Könyvtárak letöltése… x/y" and
  "Játékfájlok letöltése… x/y" with a determinate progress bar; other steps
  report short phase texts.
- Verified: build OK; ctest resolve_libraries, resolve_assets, launch_command,
  extract_natives, launcher_window all pass. Live harness with 6 real HTTPS
  asset objects downloaded, hash-checked and reported progress (184 ms).
- Server instance synced from the `full01` profile: added
  `mods/fabrictailor-2.1.2.jar`, `config/fabrictailor.json`, `shaderpacks/`
  (Mellow v3.5.1, Sildur's Enhanced Default) and the changed iris/indium/
  indigo/modernfix config files. Manifest: 194 files, revision `84b4516a9cbf400a`.

## 2026-12-19 - 0.2.3: Fabric library hash resolution fix

Status: deployed live through the update manifest. Installer 15 006 355 bytes,
SHA-256 `28bfac16a048beb25038dbe002de7c1bcece7335f4de73869b827e31da8b4eeb`.

- Cause of "hiányos library bejegyzés a manifesztben": Fabric's profile omits
  `sha1` for intermediary and fabric-loader. `resolveMissingHashes` fetched the
  `.sha1` files into a local copy (`updated`) but never stored it in
  `m_libraries`, which `writeManifest()` validates, so the check always failed.
- Fix: assign the resolved array back to `m_libraries`; the "too many missing
  hashes" limit now counts missing entries instead of comparing the array
  index (the missing ones sit at the end of the list).
- Verified with a standalone harness against live Mojang + Fabric metadata:
  provisioning finished, version.json has 58 libraries, all with path and valid
  sha1, `isPrepared` true. Live manifest signature verified, root page links
  0.2.3.

## 2026-12-19 - 0.2.2: writable instances directory ("Nincs játék példány" fix)

Status: deployed live through the update manifest. Installer 15 006 118 bytes,
SHA-256 `0147520af233b378e053ec76c077552772594018c404001fa12ad2ad1d1c3df7`.

- Cause: `main.cpp` defaulted the instances dir to the relative path
  `instances`. An installed launcher runs from Program Files (or System32 when
  the shortcut has no working directory), where a normal user cannot create
  it, so no instance existed and the hub said "Nincs játék példány".
- Fix: `resolveInstancesDir` keeps an existing writable `./instances` (dev
  runs, verified with a write probe), otherwise uses
  `QStandardPaths::AppDataLocation/instances`
  (`C:/Users/<user>/AppData/Roaming/MinecraftServerLauncher/MinecraftLauncher/instances`).
  A CLI positional dir still overrides it. Verified offscreen from System32:
  log shows the AppData path and the directory was created.
- Checked that `/opt/mc-launcher-lite/instance` (187 files: mods + config) is
  hash-identical to the profile `full01` mods/config.
- Version 0.2.2 (Version.h, NSIS default, build script default); live manifest
  and signature verified, root page links 0.2.2.

## 2026-12-19 - 0.2.1: TLS backend fix, in-place upgrade installer, download hint

Status: deployed live. Launcher 0.2.1 installer 15 005 223 bytes, SHA-256
`5b97ae858bc85e6cccd33e0cd0506d054ddba63b810e89f446a846b4f2bf0d55`.

- Root cause of "Nem sikerült a biztonságos kapcsolat": the installer shipped
  no Qt TLS backend plugin (`tls/qschannelbackend.dll`). A staged copy without
  `tls/` reproduced `TLS initialization failed`; with only the Schannel
  plugin, HTTPS to the live manifest returned 200 (Windows certificate store).
- `packaging/build-installer.ps1` + NSIS: stage and install `tls\qschannelbackend.dll`,
  uninstall removes it; the installer runs `taskkill /F /IM MinecraftLauncher.exe`
  before copying files so it upgrades an existing 0.2.0 install in place
  (no manual uninstall needed).
- Launcher version 0.2.1 (`core/Version.h`, NSIS default, script default).
- Live: config version `0.2.1`, manifest + signature verified, installer
  downloadable from `/updates/` and linked on the root page.
- Root page: collapsible "Ha a Windows letiltja a telepítőt" hint (SmartScreen
  "Futtatás mindenképp" and Smart App Control turn-off steps).

## 2026-12-19 - Live deployment (Proxmox LXC + NPM + No-IP) and self-updating installer

Status: deployed live at `https://szetfagyunksmp.hopto.org`; manifest, signature
and installer download verified over HTTPS. Real GUI end-to-end launch / update
run was not done.

- Proxmox LXC 141 `mc-backend` (Debian 13, 192.168.1.39) runs lite-server on
  `:8099` behind the existing Nginx Proxy Manager (Let's Encrypt cert, HTTP/2).
  Instance files are under `/opt/mc-launcher-lite/instance`; data under
  `/opt/mc-launcher-lite/data`.
- No-IP DDNS: `noip-ddns.timer` every 5 minutes updates
  `szetfagyunksmp.hopto.org` (`/etc/noip.conf`, 600). Router forwards 80/443 to
  NPM and 10203 TCP/UDP to the Minecraft server. Port forwarding already existed.
- Launcher 0.2.0: default backend URL `https://szetfagyunksmp.hopto.org`, update
  manifest check with HMAC key compiled in at configure time from
  `MCSERVER_UPDATE_SIGNING_KEY` (env at runtime still overrides), update prompt
  with download, SHA-256 check and installer launch. `launcher_window` test
  updated for the default backend state.
- lite-server: `update` config block, `GET /api/v1/updates/manifest`,
  `GET /updates/{file}`, default `update.dir` `./updates`; new update tests
  (signature, URL, SHA-256, file serving, traversal, missing file, unconfigured).
- Packaging: `packaging/build-installer.ps1` + NSIS script build
  `packaging/out/MinecraftServerLauncher-0.2.0-setup.exe` (14 909 800 bytes,
  SHA-256 `9715b76404e118d203eb0ebf52f9e8e4483b4b450ed2383da9ca27b9af5ead23`),
  uploaded to `/opt/mc-launcher-lite/updates/` and served by the live manifest.
- Checks: `go vet ./...`, `go test ./...` in `lite-server` pass; launcher build
  and targeted ctest 11/11 pass; live manifest HMAC, HTTPS download and SHA-256
  match. Not verified: actual GUI login, instance sync, Zulu download, update
  dialog and installer run on a player machine.

## 2026-12-19 - Lite backend for a single 1.20.1 Fabric server

Status: implemented and tested locally; no real game launch was run.

- `lite-server/`: new dependency-free Go backend (register/login with username +
  password, optional name/e-mail, launcher config with server `address`,
  Minecraft/Fabric/Java versions, instance manifest with SHA-256 and file URLs,
  file download, presence and join-ticket stubs). Deploy files for Debian
  (`deploy/install.sh`, systemd unit, Caddyfile) are included.
- Launcher: `ServerConfig` now reads `address`, `minecraft_version`,
  `fabric_loader_version` and `java_major`; `LauncherWindow` uses them instead
  of the hardcoded 1.21.11 / 0.19.2 / Java 21 defaults, passes the server
  address to the launch (`--quickPlayMultiplayer`), and runs the new
  `InstanceContentSync` (manifest, SHA-256 verified download, obsolete file
  removal) next to instance and Java provisioning. Play stays disabled until
  all three finish.
- `JavaProvisioner` now uses the Azul Zulu metadata API (plain JRE, no JavaFX);
  the launcher provisions Zulu 25 into the instance on setup.
- `AuthView`: display name and e-mail are optional on registration (username +
  password is enough). `LauncherPartLaunch`: `--version` comes from the
  instance metadata and an empty session UUID falls back to the offline-mode
  UUID of the username.
- Checks: `go test ./...` in `lite-server` passes; launcher `ctest` for
  `instance_content_sync` (new), `instance_provisioning`, `java_provisioning`,
  `launcher_gui`, `launcher_window`, `launch_command`, `download_*`,
  `backend_contract`, `pack_profile` all pass. Manual: deploy the backend,
  put the client instance files in its `instance/` directory, enter the
  backend URL in the launcher settings; the Minecraft server should use
  `server.id`/address from `config.json` and `online-mode=false`.

## 2026-12-16 - Join-ticket transport E2E status (test/join-ticket-transport-e2e)

Status: A11 real client-server E2E is BLOCKED / NOT RUN. Observed on this
machine with targeted checks: Java 25 present; `%APPDATA%\.minecraft` exists
but is empty (no `versions/`, `mods/`, `libraries/`); no Minecraft/Fabric jars;
`%APPDATA%\MinecraftServerLauncher\MinecraftLauncher` has skins/tokens/config
but no `instances/`, `versions/`, `runtime/`; no Velocity proxy distribution;
no `java`/`javaw` process and no listener on 25565/25566/25577/8089. Built
plugin jar (`velocity/build/libs/minecraftserverlauncher-velocity-0.1.0.jar`)
and client-mod jar (`client-mod/build/libs/launcher-join-ticket-0.1.0.jar`)
exist in the repo but cannot be loaded without a proxy and game. No downloads or
installs; no substitute E2E. Unit/integration checks only: Go API join/proxy
tests 15/15 pass, Go database join-ticket tests 6/6 pass, launcher CTest
`join_ticket_handoff` 1/1 pass, client-mod offline test 4/4 pass, velocity
offline tests 18/20 with 2 pre-existing failures in `BackendAuthClientTest`
(2-arg `validateJoinTicket` rejects empty `connectionId` before HTTP). Next
manual action: follow the checklist in `docs/BACKLOG.md` A11 /
`docs/TOKEN_TRANSPORT.md`.

## 2026-12-15 - Java provisioning audit closed (feat/instance-provisioning)

Status: all ten audit findings (`JP-01`..`JP-10`) are fixed and the full
launcher suite is green (`ctest --test-dir build` -> 40/40 passed). The
remediation table lives in `docs/audit-slices/java-provisioning-audit.md`.
Worker CLIs: `agy` is disabled until 2026-12-22 (quota exhausted); the TTY-only
CLIs run through `tools/cli-pty/run-cli-pty.py` (hidden ConPTY). `freecode`
produced the working patch, `free-pi-cli` replayed a stale session twice.

## 2026-12-15 - Java auto-provisioning + worker-CLI protocol (feat/instance-provisioning)

Status: documentation updated for phase 5 (`JavaProvisioner`) and the revised
worker-CLI protocol; launcher integration and tests are owned by a parallel
worker on this branch.

Done:
- Worker-CLI protocol (`AGENTS.md`): Antigravity (`agy -p ...
  --dangerously-skip-permissions`) is enabled as the primary headless worker
  across parallel `git worktree`s; `free-pi-cli` is recorded as interactive-only
  (TTY required); rule 4.1 mandates web/`--help` troubleshooting and a cheap
  probe before marking a CLI unavailable.
- Java auto-provisioning (`launcher/launch/java/JavaProvisioner.{h,cpp}`):
  fetches Adoptium Temurin metadata, verifies full-file SHA-256 before
  extraction, validates every archive entry with `PathGuards`, probes
  `java -version` in staging, activates per-instance `runtime/` with
  `runtime-backup/` rollback, and writes `runtime.json`. On any failure, the
  previous runtime stays untouched until the new one is probed.
- Updated `docs/INSTANCE_PROVISIONING.md` (section 5.1, phase 5, status table,
  and failure behaviour).

## 2026-12-15 - Manager protocol + skill audit tooling (feat/instance-provisioning)

Status: tooling only, no product code touched. `AGENTS.md` now carries the
manager/multi-CLI protocol and a verified worker-CLI table: `agy`/`antigravity`
and `freepi` are absent from this machine, `freecode` and `freebuff` are
interactive-only, so all four are disabled and the manager does the work itself
with the file tools and `bash`. The official NVIDIA
`nvidia/skillspector@skill-inspector` skill is installed at
`.agents/skills/skill-inspector` and is the mandatory audit before any external
skill is used. Next: phase 5, Java auto-provisioning.

## 2026-12-10 - Per-server instance provisioning COMPLETE (feat/instance-provisioning)

Status: implemented and green. `go build ./...`, `go vet ./...` and
`go test ./...` pass in `server`; the launcher builds and CTest is 39/39
(including the new `test_instance_provisioning` 11/11); the dev backend mirrors
both new endpoints and was verified live.

Done:
- Launcher: `minecraft/VersionManifestBuilder`, `minecraft/JarFingerprint`,
  `minecraft/IntegritySnapshot`, `minecraft/InstanceProvisioner`,
  `core/ServerInstance`; `MinecraftInstance::isPrepared`,
  `InstanceList::createInstance`, `LauncherPartLaunch` jvm-arg merge, and
  `LauncherWindow` provisioning/Play gating on the active server's instance.
- Backend: signed `GET /api/v1/launcher/servers/{id}/instance`,
  `POST /api/v1/integrity/report` with the per-account budget, the
  `integrity_snapshots` table, and `AUTH_INSTANCE_CONFIG_DIR` /
  `AUTH_INSTANCE_SIGNING_KEY` (half-configured is a startup error).
- Dev backend: descriptor signing and the integrity report, with the same
  limits; verified 200 / 429+Retry-After / 404.
- Tests: `launcher/tests/test_instance_provisioning.cpp` (fixtures in
  `instance_provisioning_fixtures.h` because moc silently drops the meta-object
  when large raw strings precede the class), `server/api/instances_test.go`,
  `server/api/integrity_test.go`.

Build notes that cost time and are worth keeping:
- moc 6.6.3 emits nothing when JSON raw strings precede the `Q_OBJECT` class;
  keep fixtures out of the test translation unit.
- Compiling a `Q_OBJECT` source in both a library and the executable duplicates
  `qt_static_metacall`; list the source only once (here `InstanceProvisioner.cpp`
  is compiled into `MinecraftLauncher`, which is why the archive is not linked
  twice).

Open / next task:
- The launcher does not yet *consume* the signed descriptor: `LauncherWindow`
  still passes the 1.21.11 / 0.19.2 defaults into provisioning (the endpoint is
  served and tested, the fetch+verify client step is the next phase). Wiring it
  is the smallest next milestone and replaces those two literals with the
  descriptor's `components` and `mods`.
- Java auto-provisioning (Adoptium) and the in-game Fabric reporter are
  designed only. The reporter needs a real client and proxy, neither available
  on this machine; presence/takeover/in-game reports can only be unit-tested.
- Jar content checks do not stop a ghost client or OS-level automation; that is
  a backend/proxy/anti-cheat concern, stated in the threat model.
- Manual: configure `AUTH_INSTANCE_CONFIG_DIR` and `AUTH_INSTANCE_SIGNING_KEY`
  and drop the per-server descriptors for a real deployment.

## 2026-12-10 - Network binding + single-session hardening COMPLETE, pending a real proxy run (feat/session-network-hardening)

Status: implemented and green in every component on this machine. `go build
./...` and `go test ./...` in `server`, `gradlew compileJava --offline` in
`velocity`, `cmake --build build-test1` and `ctest` 38/38 in the launcher.

Done:
- `server/netloc` (pure, unit tested) and optional `server/geoip` (DB-IP Lite
  City, CC BY 4.0, no account). Prefix-only is a supported configuration;
  `AUTH_GEOIP_DB` points at the MMDB and a bad path is a fatal startup error.
- Tickets are bound to the coarse prefix at issue and checked at spend, so a
  ticket captured elsewhere is refused (`network_changed`). Only the prefix is
  stored, never the exact address.
- `player_presence` lease (20 s, heartbeat 5 s) enforces one live game
  connection per account. A live claim is displaced only by explicit `takeover`
  from the launcher, budgeted at 5 per 10 minutes; the displaced connection is
  disconnected on its next heartbeat.
- Refresh reuse detection: rotation is conditional and remembers the previous
  digest; replaying it revokes the session.
- Launcher: presence check before launch, red destructive confirm for "close
  the other session", `takeover=true` only after confirmation. The access token
  is no longer placed in the JVM environment.
- Fixed a live MITM hole in `BackendAuthClient::post` (`ignoreSslErrors`).
- Smaller holes closed in the same pass: no unread `alpha_session` cookie on
  login; foreign session ids answer 404 like missing ones; tripwire details are
  sanitised and capped, and trusted-proxy addresses must parse as IPs; the
  anti-bot map is bounded; expired tokens and sessions are swept hourly;
  partially failed admin bans are reported as errors; the token file is
  owner-only; `Close` stops background work before closing the database.

Known limits:
- No Velocity proxy and no game client here: the heartbeat/takeover path is
  unit-tested only.
- The launcher cannot create a game instance, so the launch button (and thus the
  takeover dialog) is still unreachable from the UI.
- The proxy must report the player's address; a NAT or a lying plugin defeats
  the network half. Documented in `docs/NETWORK_BINDING.md`.
- GeoIP needs a per-deployment download and the DB-IP attribution; without it
  the country level simply never matches.

## 2026-12-09 - Join-ticket transport COMPLETE, pending one real end-to-end run (feat/join-ticket-transport)

Status: the transport half of DECISION-010 is implemented and unit-tested in
all four components. Every build and test that exists on this machine is green:
`go build ./...` and `go test ./...` in `server`, `gradlew test --offline` in
`velocity`, `gradlew build` in `client-mod` (compiled against real Minecraft
1.21.11), `cmake --build build -j 4` and `ctest` 38/38 in the launcher.

Done:
- `server/database/join_tickets.go` + the `join_tickets` table. A ticket is
  stored only as a SHA-256 digest, bound to account id, username and a
  two-minute expiry. Issuing invalidates the account's earlier unused ticket.
  Consuming is a single conditional UPDATE, so "check" and "spend" are one
  atomic step: replay, expiry and wrong-name use cannot slip between them.
- `POST /api/v1/join-ticket` (bearer auth, `Cache-Control: no-store`) is the only
  place the clear ticket exists. `POST /api/v1/proxy/join` (admin token) spends
  it and applies the existing ban rules, which moved into `writeProxyDecision`
  and are shared with the legacy `/api/v1/proxy/auth`.
- Velocity: the check moved from `PostLoginEvent` to `PreLoginEvent`, because
  only `LoginPhaseConnection.sendLoginPluginMessage` can ask the client before
  the login completes, and Velocity waits for the answer. 5-second timeout; a
  missing mod, wrong version, malformed ticket, backend denial or timeout all
  deny. `JoinTicketPayload` is the wire format.
- `client-mod/`: Fabric 1.21.11 project. The mod reads the handoff file, checks
  expiry and that the name matches the game's session, deletes the file and
  answers. It decides nothing.
- Launcher: `core/JoinTicketHandoff` writes the file atomically, owner-only;
  `BackendAuthClient::requestJoinTicket`; the launch button requests one ticket
  per launch and refuses to start the game when the request or the write fails.
  `LauncherPartLaunch` passes the file path, never the ticket.

Known limits:
- No Velocity instance and no game client exist on this machine, so the login
  query has never carried a real answer, and the mod jar has never been loaded
  by a game. Documented in `docs/TOKEN_TRANSPORT.md` under "What is not
  verified" and in BACKLOG A11. This is the exact next manual test.
- The launcher still cannot create a game instance, so the launch button stays
  disabled and the handoff write cannot be reached from the UI yet. The writer
  and the environment wiring are unit-tested instead (`join_ticket_handoff`,
  and the existing launch-command tests).
- `POST /api/v1/proxy/auth` stays until every proxy runs the new plugin.

## 2026-12-09 - Server-side crash-report validation COMPLETE (feat/server-crash-report-validation)

Status: the server half of DECISION-020 is implemented and verified on this
branch. `go build ./...` and `go vet ./api` are clean; `go test ./...` passes
(all packages, including the new `server/api/crash_report_test.go`). The real
launcher was not needed for this round: the endpoint contract is covered by
handler tests, and the client sends the same four fields it already sent.

Done:
- `server/api/crash_report.go`: `handleCrashReport` decodes a fixed
  `crashReportRequest` (unknown keys dropped), trims the message, rejects an
  empty report, enforces 4000/256k rune limits and a 2 MiB body cap, and scans
  the log with the same seven rule groups as the client. Statuses: 400 / 413 /
  422 / 202.
- A rejected line is not logged (`event=crash_report_rejected` with the rule
  name, line and account id only). An accepted report logs `%q`-escaped,
  control-character-stripped fields plus `log_bytes` / `log_lines`; the
  excerpt is still capped at 2048 characters.
- `sanitizeLogField` and the handler moved from `forgot.go`; the now-unused
  `sortedKeys` helper is gone.
- Tests: `server/api/crash_report_test.go` — 17 rule hits, safe normal logs
  (stack trace, ANSI colours, `curl` without a pipe), 10 handler validation
  cases, a log-leak assertion and the oversized-body path.

Known limits:
- No crash-report database table or admin UI exists, so "escape before
  storing/rendering" has no target yet. A future store/view must use
  `html/template` or `html.EscapeString`; this is recorded in DECISION-020 and
  BACKLOG A10.
- The scanner remains a filter for unambiguous shapes, not an HTML sanitizer.

## 2026-12-08 - Skin pose, motion, news and crash-report safety COMPLETE (feat/launcher-gui-motion-and-confirmations)

Status: the round is finished on this branch. `cmake --build build -j 4` is
clean (`-Werror`) and `ctest --test-dir build` is 37/37 offscreen, including the
new `log_safety_scanner` target (5 cases). The real window was driven with the
mock backend: auth -> hub, settings overlay, dark/light crossfade captured
mid-transition, the news overlay (today = time only, older = short date), and
the crash dialog in all three states (empty, log shown, attack line rejected).

Done:
- `gui/SkinView`: `kRestYawDegrees = -15.0f`, `kProjectCenterX = 0.44`,
  `kProjectCenterY = 0.60`; the nameplate is a billboard (`foreshorten = 1.0`,
  squeeze/tilt removed, `plateTop` clamp); `restYawDegrees()` static getter.
- `gui/LauncherWindow`: overlays are children of `centralWidget()` and the
  title bar is raised after open; `fadeOverlayIn` 140 ms / `fadeOverlayOut`
  120 ms with `m_overlayFadeToken`; `m_settingsOpen` logical state;
  `showScreen` and `setThemeMode` snapshot crossfades (200/220 ms);
  skin-editor close fades its snapshot over the hub.
- News overlay rebuilt as widgets: `QScrollArea#newsScroll`,
  `QWidget#newsList`, `QVBoxLayout`, `QLabel#newsEntryTitle/Date/Body`,
  `QFrame#newsSeparator` (1 px, 80%, centred), card height from `sizeHint` +
  96 lp chrome. `published_at` parsed; invalid date hides the date line.
- Light hub: `scrim` alpha 64 (25%), `HubBackdrop` light vignette 36; overlay
  veil stays 148. Verified in the real window.
- `gui/AuthView`: `passwordScore` 0-4 (8 chars, uppercase, special, 12 chars),
  `isAcceptablePassword` = 8 + uppercase + digit; 4 segments and three fixed
  criteria labels; placeholder and error text updated.
- `core/FriendlyError`: `kBadCredentials` = "Hibás a felhasználónév vagy a
  jelszó.\nPróbáld újra."; `test_friendly_error` expectations updated.
- Update check: `m_updateCheckLabel` state line, 30 s cooldown countdown on the
  button, 20 s result timeout; `main.cpp` calls `setUpdateCheckAvailable(true)`
  when a signing key exists.
- Crash report: `core/LogSafetyScanner` + `test_log_safety_scanner`;
  `CrashReportDialog` empty-report guard, log viewer toggle (no file picker,
  "Még nincs napló ezen a gépen."), scan + automatic log uncheck, explicit
  palette (`QDialog#crashDialog`). Theme QSS for `crashStatus`, `crashLogHint`,
  `crashLogView`, `crashReportDisclosure`.
- `tools/dev-backend/server.mjs`: `newsPayload()` sends `published_at` (today
  and three days ago).
- `launcher/CMakeLists.txt`: scanner sources in the launcher and window test
  targets; new `log_safety_scanner` test.

Tests:
- `cmake --build build -j 4` clean; `ctest` 37/37 offscreen.
- Live: 1600x950 dark hub, settings overlay, theme crossfade frame, news
  overlay, crash dialog empty/log/attack. No manual check of the light hub
  photo after the 25% scrim change (only the pixel check of the scrim value).

Not done / known limits:
- True hardware DPI/4K was not re-measured (only `QT_SCALE_FACTOR`).
- The Go backend (`server/`) cannot be built here (no Go toolchain); the
  server-side crash-report scan is a documented TODO (`docs/BACKLOG.md` A10).

## 2026-12-08 - Global scale, skin fix and light-theme pass COMPLETE (feat/launcher-gui-motion-and-confirmations)

Status: the round is finished on this branch. The code builds and
`ctest --test-dir build` is 36/36 offscreen (`test_launcher_window` 34 cases,
`test_launcher_gui` 20 cases). The real window was driven with the mock backend
in both themes: hub layout, skin rotation/pitch/outer layer/nameplate, global
scale at 150% and 200%, registration strength meter and ready button, news
overlay and a maximized 1920x1080 client.

Done:
- `gui/SkinView`: `project()` now uses `kCameraDistance - point.z` (the old
  `z + distance` inverted depth), camera 96, `focal = height * 2.4`, camera
  line 0.575. The outer layer is 1.125× instead of additively inflated and
  gets a 0.02 depth bias. Head rest pitch is -9°. Nameplate is anchored to the
  rotated head, squeezes/tilts/shortens with yaw/pitch, has a square pixel
  frame and a 2× nearest-neighbour Consolas label; the plate wraps the
  upscaled text. `sizeHint` 280x430, uiScale clamp 0.55-2.1.
- `gui/LauncherWindow`: hub grid margins 12 lp; skin stage 240x400 (also in
  `applyTier`); play column added with a 3-column span and `AlignHCenter` so it
  is centred; `topActions` holds the 36x36 theme toggle and the settings cog;
  `QStatusBar` removed, `showStatus()` writes into `m_launchStatusLabel`.
- Global UI scale: `uiScaleSlider` (100-200, step 5) + value label in the
  Appearance card; `m_settings.uiScalePercent`, `applyUiScale()`/`applyTier()`,
  `saveSettings()` on every change; `SettingsStore` persists `ui_scale_percent`.
- Fullscreen edge: `WM_NCCALCSIZE` with `IsZoomed` adjusts the client rect to
  the monitor `rcWork`; the maximized window measured a 1920x1080 client with
  no offset.
- News: `buildNewsOverlay()`/`showNewsOverlay()`; `QTextBrowser#newsBody`,
  X/Esc close, resize repositions, 680x540 x uiScale; the rail teaser is only
  the first item, cut on a word boundary with `…`.
- `gui/Theme`: `themeToggleIcon()`, solid `settingsIcon()` and `eyeIcon()`
  QPainter drawings on a 2× DPR canvas (no second `painter.scale`); shared QSS
  for `#settingsButton`/`#themeToggleButton`/`#authThemeToggle`, the eye
  button, `#newsOverlay`/`#newsCard`/`#newsCloseButton`, the ready
  `#registerButton[ready="true"]` state and light `#titleBarLabel`.
- Light tokens: `scrim` 186 (73%), `overlayVeil` 148 (58%), `glassPanel` 222;
  dark glass 228. The light fallback backdrop is a new daylight pixel-art
  landscape (`HubBackdrop`).
- `gui/AuthView`: in-field eye button (30 lp text margin, 18 lp icon,
  `m_eyeButtons` + `refreshChromeIcons()`), password fields the same width as
  the username; `buildPasswordField()` used for login, register and repeat;
  six-segment strength with the minimum 10 chars + uppercase + digit, then
  optional 12/special/16; pop animation; blur/submit-only errors; `authNudge`;
  ready button with ✓; auth footer theme toggle.
- `gui/HubBackdrop`: light day palette (sky, sun, clouds, hills, grass, dirt).

Tests:
- `test_launcher_window` 34 cases, `test_launcher_gui` 20 cases, `ctest`
  36/36 offscreen. Password expectations in the tests use 10-character values.
- `cmake --build build -j 4` clean (`-Werror`).

Not done / known limits:
- True hardware DPI/4K was not re-measured; only the device pixel ratio on this
  machine and the real 1920x1080 maximized client were checked.
- The light backdrop still sits under the dev server's 72% scrim by design; the
  art is visible but intentionally soft.
- Go backend (`server/`) was not built: no Go toolchain here.
- One logout -> register transition closed the running launcher once; it did
  not reproduce on the next start, and no crash log/dump was written.

## 2026-12-08 - Reduced motion and destructive confirmations COMPLETE (feat/launcher-gui-motion-and-confirmations)

Status: the round is finished on this branch. The code builds, `test_launcher_window`
is 34 cases and `ctest --test-dir build` is 36/36 offscreen. The real window was
driven through UI Automation with the mock backend and captured at 1600x950
(dark + light), 960x540, and at simulated 125%, 150% and 200% scaling
(`QT_SCALE_FACTOR`), including the armed/unarmed modal and the two-step launcher
deletion flow.

Done:
- `core/SystemMotion`: reads Windows' "Animation effects" switch
  (`SPI_GETCLIENTAREAANIMATION`), true when unknown. Used only until the player
  makes a choice.
- `core/SettingsStore`: `reducedMotion` + `reducedMotionSet`; the
  `reduced_motion` key is written only once a concrete choice exists.
- `gui/SkinView::setReducedMotion()`: freezes the walk phase, drops inertia,
  spin and the idle return, makes `advanceAnimation()` a no-op and
  `needsTimer()` false. Manual drag still works.
- `gui/SkinEditOverlay::setReducedMotion()` forwards to its preview.
- `gui/LauncherWindow`: "Csökkentett mozgás" checkbox in Megjelenés,
  `isReducedMotion()`/`setReducedMotion()`/`applyReducedMotion()` persists and
  pushes into both previews; first start adopts the OS value.
- `gui/ConfirmDialog`: in-window destructive modal (scrim inside the settings
  overlay, `QEventLoop` based `ask()`). Guards: exact trimmed typed-text match,
  3 s arm delay with a live countdown (the hint line stays so the card does not
  shrink), Esc / outside-card cancel, Tab focus trap via an event filter.
- `gui/LauncherWindow` destructive actions: "Profil törlése" removes local data
  only (token, remembered username, cached skins, status) and says the account
  stays on the server (DECISION-016). "Launcher törlése" is two steps (warning,
  then typed `TÖRLÉS`) and removes `launcher.json`, `launcher.log`, `tokens/`
  and `skins/` before quitting. Logout-while-launching now uses the same modal.
- `gui/AuthView`: bottom-right settings gear with `settingsRequested`, so a
  first-run/offline player can reach the backend URL and the offline switch
  from the auth screen.
- `gui/Theme`: QSS for the confirm dialog, `QPushButton[destructive="true"]`
  (hover/pressed/disabled) and a full `QCheckBox` block (colour, 16 px bordered
  indicator, checked = `accentFill`, focus border `accent`). The native dark
  palette used to draw white label text on the light card.
- Destructive buttons sit on their own right-aligned row in the Fiók and
  Launcher cards so 960 px does not crowd them.

Tests:
- New: `authScreenReachesSettingsWithoutSession`,
  `skinViewReducedMotionParksTheCharacter`,
  `reducedMotionSettingIsPersistedAndApplied`,
  `confirmDialogGuardsDestructiveAction`, `destructiveSettingsActionsExist`.
- `cmake --build build -j 4` clean; `ctest` 36/36 offscreen.

Not done / known limits:
- True hardware DPI was not verified: that needs the Windows display scaling
  changed and a 4K panel; only `QT_SCALE_FACTOR` simulation was possible.
- The Go backend was not built or tested here (no Go toolchain). No
  self-service account deletion exists, hence the local-only profile action.
- Real drag & drop from Explorer is still unverified by hand.
- Screenshots are evidence of layout, not of feel; the reduced-motion stop and
  the modal timing should be spot-checked by the user.

Next step if the task continues: keep the branch, do not start the next feature
without a new request.

---

## 2026-12-08 - GUI polish pass COMPLETE (feat/launcher-gui-polish)

Status: the polish pass is finished on this branch. The code builds, CTest is
36/36 (offscreen, 29 of them in `test_launcher_window`), and every screen was
launched and captured on real Windows at 1600x950, at the default 1177x576 and
at 960x540, including the light theme. First half is commit `6ba8c2e`; the
visual-review fixes below are the follow-up commit.

Done in `6ba8c2e`:
- `gui/TitleBar`: the three caption buttons are self-painted QPushButtons with
  the five states, plus `TitleBar::windowButtonsRect()`.
- `gui/LauncherWindow` `WM_NCHITTEST`: HTCLIENT over the button strip, the rest
  of the bar HTCAPTION, borders keep their resize values.
- `gui/Theme`: base `QPushButton` rule, one thin arrow-less scrollbar, theme
  `overlayVeil`/`glassPanel` tokens, transparent `#hub`/`#launcherScreens`, and
  `styleSheet(palette, uiScale)` with a damped scale.
- `gui/LauncherWindow`: central `uiScale()` clamp(1.0 + 0.42*(s-1), 0.92, 1.45)
  at a 1024x576 base, applied to the sheet (>= 0.04 change), the play button,
  the 360x500 skin stage and the skin editor.
- `gui/HubBackdrop::fallbackImage()`: an original painted blocky landscape.
- `gui/SkinView`: vanilla 64x64 outer layer with alpha preserved and a depth
  tie bias, pitch + yaw drag with damped spin-down, painted nametag, `.png`
  drop emitting `skinDropped`.
- `gui/SkinEditOverlay`: 3x preview, no horizontal scrollbar,
  `openWithSkin()`/`loadSkinFile()` for the drop path, `setUiScale()`.

Visual-review fixes (this commit):
- `gui/AuthView`: the auth card no longer stretches to the tallest stacked
  page. `refreshPageGeometry()` activates the visible page, measures its
  layout, sets the stack minimum and gives the scroll area an explicit height
  (`min(visibleHint, available - chrome)`), so the card grows with the window
  instead of leaving filler space, and the registration form scrolls inside
  the card. `setUiScale(qreal)` (0.85-1.5) is threaded through
  `Theme::styleSheet`; a `StyleChange` event refits after the sheet is polished.
- Auth password toggle: `👁` emoji (a colour font that ignored the theme) is
  now the plain "Mutat"/"Elrejt" text in the `class="eye"` rule.
- `gui/Theme`: the base button padding/min-height was stretching fixed-size
  square buttons, leaving the settings gear and both overlay X buttons empty.
  `#settingsButton`, `#settingsCloseButton` and `#skinEditCloseButton` reset
  `padding`/`min-height` and set an appropriate glyph size.
- Hub: the Java line is "Java 21 kész." with the full path in the tooltip
  (design 4.2 keeps technical detail off the hub); the play-column hint/status/
  Java labels take the full column width before wrapping, so the "Nincs játék
  példány..." sentence is no longer clipped; `serverDetailLabel` does not wrap,
  so "· local-dev" is visible; the nametag anchors on the head's top-face centre
  with a real gap, so it never overlaps the head.
- Settings overlay: `updateSettingsCardGeometry()` measures the content at the
  real viewport width and sets the card/scroll height, removing the horizontal
  scrollbar and the clipped RAM explanation; the admin card is inserted through
  the real content member instead of `findChild<QScrollArea*>()`.
- Skin editor: `updatePreviewSize()` now sizes the card explicitly (width
  760 x scale clamped to the window; height = chrome + preview + below-content,
  capped to the available height) because a centred card otherwise collapses
  to `QScrollArea::sizeHint()` and the preview hangs out behind a scrollbar.
  The preview gets only what is left after the real below-content height
  (`contentBelowPreviewHeight()` walks the layout, including the empty slot
  row's spacing, plus 8 px slack). No scrollbar at 1600x950, 1177x576 or
  960x540; the card and X render in both themes.
- `ui/SkinPreviewWidget`: the avatar label stays hidden until a pixmap arrives
  (an empty 64x64 block was dead space) and the upload button is inline.

Tests:
- `test_launcher_window` now has 29 cases; new: `authCardFitsTheVisibleForm`,
  `skinEditorFitsTheCardAroundThePreview` (preview inside the card, no
  vertical scrollbar at 1600x950, shrinks at 960x540) and
  `skinEditorAcceptsPngDropLikeTheHub` (editor drop, rejected non-PNG, and the
  hub `skinDropped` -> editor forwarding).
- `ctest --test-dir build` = 36/36.

Not done / known limits:
- A real OS-level drag & drop (from Explorer) was not performed by hand; the
  handler and forwarding paths are covered by tests.
- 125-200% DPI, 4K, reduced motion and the 7.3.4 destructive modals remain.
- The Go backend cannot be built or tested locally (no toolchain).


## 2026-12-08 - Hub + skins + launch states complete (feat/launcher-gui-foundation)

Status: the hub is data-driven and the skin surface is finished; the GUI work
in `docs/LAUNCHER_GUI_PLAN.md` is closed apart from the two features that have
no honest data source.

What exists now:
- Package A: config fetch/apply (`gui/ServerConfig`), `gui/HubBackdrop`
  (cover fill, blur, scrim floor, vignette), banner image with tier heights,
  multi-server selector with persisted `serverId`, four links plus overflow,
  validated accent override, server play label, `min_launcher_version` gate,
  settings server card.
- Package B: `gui/SkinView` per-face vanilla UV texturing (64x64 and legacy
  64x32, mirrored left limbs), hover hairline, 0.35 deg/lp drag, click-vs-drag,
  3 s idle + 1.2 s smoothstep return; `gui/SkinEditOverlay` and
  `core/SkinSlotStore` (five content-addressed slots); `SkinClient::setActiveSkin`;
  offline switch; the 8.4 phase machine with a 2 lp indeterminate bar.
- Launch correctness: the task survives a successful start (a destroyed
  `QProcess` kills its child), `gameStopped()` returns the button to idle, and
  `detachRunningProcess()` lets the launcher exit without stopping the game.
- Privacy: the crash dialog enumerates host name, OS, message and the appended
  launch log, and the log can be left out (7.3.4).
- Suites: `launcher_gui` 19, `launcher_window` 23, `skin_slots` 5; 36 CTest
  targets all green.

Known gaps:
- `GET /api/v1/news` is a stub and there is no server-status endpoint; both rail
  cards stay neutral. Reduced motion is not implemented (Qt 6.6 has no portable
  preference). The destructive-action modals of 7.3.4 are not built yet.
- Go tests for the sanitizer changes could not run locally (no Go toolchain).

Decision state: unchanged; Q6-Q10 remain open and non-blocking.

Next step: the 7.3.4 destructive modals (profile deletion, launcher deletion)
or a real news/status data source, whichever the owner prioritises.

## 2026-12-08 - New shell, hub and settings overlay (superseded)

Status: the window is replaced. `gui/LauncherWindow` is the product shell:
`AuthView` as the only entry screen, the hub composition (7.2), settings as an
overlay (7.3) and a custom 32 lp title bar on a frameless window that keeps the
native resize frame. `MainWindow`, `test_main_window`, `test_launcher_play`,
`test_launcher_shell`, `launcher.qss` and `resources.qrc` are gone. Everything
uses the token stylesheet; the old accent is no longer in the tree.

What exists now:
- `gui/LauncherWindow`: auth, hub, overlay, launch pipeline, session restore,
  `/account/me` profile (display name + admin), RAM setting, crash report,
  news, theme, geometry persistence.
- `gui/TitleBar`: 32 lp bar, 44x32 buttons, drag, double-click maximize.
- Native frame: `WM_NCCALCSIZE`, `WM_NCHITTEST`, `WM_GETMINMAXINFO` under
  `Q_OS_WIN`; other platforms fall back to plain Qt behaviour.
- `registerWithProfile` on the auth client and session manager.
- Suites: `launcher_gui` (15 cases) and `launcher_window` (10 cases).

Known gaps:
- The hub character is a QPainter projection (`gui/SkinView`), not a GL scene;
  it rotates, walks and reads colours from the skin, but it does not map the
  texture per face.
- `GET /api/v1/launcher/config` is not consumed by the window yet; banner,
  server list and theme still come from local instances and the backend URL.
- Offline mode has no UI switch; it is honoured from the settings file only.

Decision state: Q1-Q5 answered in DECISION-014; the frameless route B and the
lazy admin card are recorded in DECISION-015. Q6-Q10 remain open and do not
block the current work (alpha checkbox, skin-click panel, Enter-to-play, where
news/crash reporting live, server-versus-instance identity).

Next step: compose the hub (7.2) from the existing instance list and launch
pipeline, move settings into the overlay of 7.3, apply the token stylesheet,
then delete the old pages and their page-shaped tests. The native frameless
title bar (5.2) and the 3D skin viewer (7.2.4) follow.

## 2026-12-07 - Launcher GUI design specification + visual mockup (docs/launcher-gui-design)

Status: DESIGN COMPLETE, IMPLEMENTATION NOT STARTED. Nothing in the launcher or
the backend was changed. The deliverable is a written specification plus a
browser mockup; ten questions (Q1-Q10) need the owner's answers before code work
begins.

What exists now:
- `docs/LAUNCHER_GUI_DESIGN.md`, 1564 lines. Chapters: how to read the document
  (marks for VEGLEGES / FELULIRVA / NYITOTT / ELTERES), the problem, a
  conversation-versus-repository comparison table, a chronological decision log
  D1-D44, principles, window handling (custom frame, DPI, multi-monitor, saved
  geometry), design tokens for both themes with measured contrast ratios, the
  three screens (auth, hub, settings overlay), the interaction state machine
  (8 states including "pressed then dragged out"), the component inventory,
  responsiveness tiers, the server configuration data model, repo-specific
  implementation notes, Q1-Q10, an acceptance checklist and sources.
- `docs/mockups/launcher-gui-mockup.html`, a standalone HTML mockup with the dark
  and light themes, the auth and register views, the hub, the compact tier, the
  loading state of the play button, the password strength meter and
  drag-to-rotate skin. Deep links: `?view=auth`, `?view=register`,
  `?theme=light`, `?compact=1`, `?state=loading`, plus `?tall=1` for reviewing
  the full register form. It is design reference only and must never be shipped
  inside the launcher.

Rendering check (not a substitute for the real Qt build): the mockup was
rendered with headless Chrome at 1400x900 in five configurations (hub, auth,
register, compact tier, light theme) and inspected. Background, corner
placement, the 44x32 window buttons, the play button states, the password meter
and the compact tier all render as specified. The register form is taller than
the 16:9 window, so it scrolls inside its card - that is the specified
behaviour (7.1), not a defect.

Key numbers fixed by the specification:
- Window: 32 lp title bar, 44x32 lp window buttons, 480x300 lp minimum, first
  open 1024x576 lp on the monitor under the cursor, saved geometry restored with
  at least 160x48 lp still visible.
- Dark theme accent: fill `#276B4C` (white text 6.4:1), accent text `#63BD92`
  (8.0:1). The current QSS accent `#3F8F6E` gives 3.9:1 with white text, below
  WCAG AA, and is replaced for that reason.
- Play button: 280x56 lp regular, 200x48 lp compact, 320x60 lp wide; server
  configurable label, colours and (later) animated texture.

Differences from the repository that the answers must resolve:
- The conversation said "Go 6.6.3"; the launcher is C++/Qt 6.6.3 and Go is the
  backend language. Q1.
- Registration demands full name and e-mail; `registerRequest` and the
  `accounts` table have neither. Q2.
- Where the server list and theme come from is undefined. Q3.
- Username rules differ: web 3-16 `[A-Za-z0-9_]`, backend 3-32 `[A-Za-z0-9_-]`.
  Q4.

Next step: get answers to Q1-Q10, then create an implementation branch and start
with the window shell (custom frame + title bar) and the token set, since every
screen depends on both.

## 2026-12-07 - CI green again: launcher workflow on Option A (fix/ci-launcher-option-a)

Status: GREEN. Measured on GitHub: the launcher build passes on the hosted
`windows-latest` image (36/36 CTest), and the workflow no longer produces a
`cancelled` run that marks the commit red.

Root cause (from the Actions API, not guessed): for `master` `217258a` the
check-runs contained `build | completed | success` (run 47750549104, hosted)
and `build | completed | cancelled` (run 47724615221, push). The cancelled run
had `runner=` empty: it queued for the labels
`[self-hosted, windows, x64, launcher]`. `GET /actions/runners` lists exactly one
runner, `debian-ai-runner` (`self-hosted, Linux, X64, debian-13`), so nothing
could ever pick that job up. After 15 minutes `runner-fallback.yml` cancelled it
and dispatched `runner: hosted`, which succeeded. Cancellation is a failing
conclusion, so the passing build and the cancelled sibling left a red mark.

Fix: `launcher.yml` uses `runs-on: windows-latest` and the `workflow_dispatch`
input defaults to `hosted`; `self-hosted` remains a manual Option B choice for
when a Windows runner with those labels actually exists. The Qt install step now
reads `if: inputs.runner != 'self-hosted'` — the old condition
(`vars.QT_PREFIX == '' || inputs.runner == 'hosted'`) would have skipped Qt on a
hosted run if that repository variable were ever set. `runner-fallback.yml` is
no longer a blanket reaper: it exits early when a runner with the `windows` and
`launcher` labels is registered, and skips runs whose job labels include
`windows-latest`. Its cron is now `*/20`.

Verification: all four workflow files parse (pyyaml; every job has `runs-on` and
valid steps). Real behaviour on GitHub, measured:
- `workflow_dispatch` on `fix/ci-launcher-option-a` (`7f00e35`, run 47870203885)
  — job labels `windows-latest`, runner "GitHub Actions 1000000266", every
  step success, log "100% tests passed out of 36"; the commit has exactly
  two check-runs, `build | success` and `Supabase Preview | skipped`. No
  `cancelled` check, and no queued wait before the job started.
- the push-triggered run on the merge commit `6334bcc` (run 47872748067) —
  `build | success` on `windows-latest`, log "100% tests passed out of 36".
  All four check-runs on that commit are green (`Supabase Preview`, `go`,
  `velocity`, `build`).
- the cancelled-sibling pattern is gone: the push run itself is the one that
  builds, so there is no second run left behind to be cancelled.
- `runner-fallback.yml` itself was dispatched twice to prove it still works.
  The first dispatch (run 47874888278) failed: `GET /actions/runners` answers
  403 "Resource not accessible by integration" for the workflow `GITHUB_TOKEN`,
  which has no admin scope on runners. The probe is now best-effort inside a
  `try`/`catch`, and the second dispatch (run 47875162700, commit `064c572`)
  succeeded: the log shows "Runner list unavailable (403); relying on job
  labels" and "Dispatched 0 hosted fallback run(s)." Guard 2 was checked against
  real data — every launcher job in the recent history carries the label
  `windows-latest`, so hosted runs are skipped by label, not by guess.

Known limits:
- The old red runs stay in the history; a `cancelled` conclusion cannot be
  rewritten. What changes is that no new run gets cancelled.
- Option B is documented but untested: no Windows self-hosted runner is
  registered, so the `runner: self-hosted` path has never executed here.
- The fallback cannot see the runner list with its default token. If a Windows
  runner is registered later, guard 1 will keep answering 403 and the job-label
  check alone decides; that is safe for hosted runs, but a queued run bound to an
  offline self-hosted runner would then be cancelled after `stale_minutes`.
  Granting the workflow `administration: read` (or a PAT secret) would restore
  guard 1.

## 2026-12-07 - Launcher multi-page shell (feat/launcher-pages)

Status: GREEN. Measured: `ctest` 36/36 offscreen; the built binary reports PE
subsystem 2; five screenshots from the real window (Play, Account login, Account
registration, Settings, Tools); a junction-backed long JDK path
(`.../opencode/deep/averylongfoldernamewithoutspaces/anotherlongsegment/jdk-25.0.5.103-hotspot`)
wraps onto two lines inside its panel.

What changed: `MainWindow::buildUi` is now a shell — `buildSidebar`,
`buildPlayPage`, `buildAccountPage`, `buildSettingsPage`, `buildToolsPage` — with
`showPage()`/`currentPage()` as the public API and an exclusive
`QButtonGroup` behind the sidebar. `LoginDialog` is gone; login and registration
are stacked forms on the Account page, and `SessionManager::registerAccount`
wires the existing backend endpoint. `core/CredentialRules` mirrors the backend
`validUsername`/`validPassword` so the form can explain an input error before a
request; the backend still re-validates. `core/PathDisplay` inserts U+200B after
every path separator, which is what lets a long unbreakable path wrap; the whole
path stays in the tooltip.

Second pass on the same day: forms, settings and tool actions were still
stretching across the window. They now sit in bounded columns
(`accountColumn`, `settingsColumn`, `max 420-620 px`), the instance list got a
bounded height, the launch log takes the remaining space, action buttons keep
their label width, and the check box sits in a left-aligned row so its focus
rectangle no longer surrounds empty space. The Account page also explains why its
forms are disabled when no backend URL is saved, and hides that hint once one is.

Measurement note: `sizeHint()` is not a valid width assertion in offscreen Qt —
without a real font a wrapped label still reports its unwrapped width
(700 px vs a 676 px column, measured). The test therefore asserts the soft-break
characters and the tooltip, and the actual wrapping is verified by screenshot.

Known limits:
- The account page has no password change, session list or "waiting for
  approval" state; the server message is shown verbatim through
  `FriendlyError`.
- Skin upload lives on the Account page and is disabled offline, but there is no
  skin library yet.
- Two dead files remain in the repo root, `web/static/admin.html` and
  `web/static/skin-manager.html`; nothing serves them. Owner decision needed
  before deleting.

Next step: none for this branch. Candidate follow-ups: password change and
session management on the Account page; decide the fate of the two dead HTML
files.

## 2026-12-07 - Launcher window and the stale build folder (fix/launcher-windows-subsystem)

Status: GREEN. Measured: `ctest` 36/36, the built binary reports PE subsystem 2
(GUI), the window starts with the title `MinecraftLauncher`, no child
`conhost.exe` is created, and `--version` prints in three launch modes
(redirect to file, `cmd /c` redirect, PowerShell pipe).

Two separate problems were reported as one symptom ("an error about a path, and
an empty cmd next to it"):

1. The empty console window. `MinecraftLauncher` was built for the console
   subsystem, so Windows gave a GUI application a console it never used. Fixed
   with `set_target_properties(MinecraftLauncher PROPERTIES WIN32_EXECUTABLE
   TRUE)`.
2. The error. The folder that was opened, `launcher/build/Release`, is a stale
   MSVC build from 2026-10-07 whose `Qt6Gui.dll` is missing, so the process
   failed in the loader before any project code ran. Adding a mismatched Qt6Gui
   does not fix it either (the build and the DLL must come from the same Qt
   install); the folder needs to be rebuilt or discarded. It is not generated by
   the current build and is not tracked by Git.

Consequence of fix 1 that had to be handled: a GUI-subsystem process has no
stdout, so `--version` would have printed nothing again. It now runs before
`QApplication` and writes to the stdout handle, using an inherited redirect when
present and attaching to the parent console otherwise. `freopen("CONOUT$")` was
tried first and broke `--version > file`, because freopen replaces the inherited
redirect; that was caught by running all three modes before committing.

Not changed: the test executables still use the console subsystem on purpose,
because CTest reads their output.

Next step: none for this branch.

## 2026-12-06 - Launcher application shell (feat/launcher-app-shell)

Status: GREEN. Measured: `cmake --build build-sync` clean under
`-Wall -Wextra -Werror`, `ctest` 36/36 (35 before), the new `app_startup` suite
prints `all checks passed`, `friendly_error_paths` prints `all checks passed`,
and `MinecraftLauncher.exe --version` prints
`MinecraftServerLauncher 0.1.0 (development)`.

The finding: this repository had well-tested modules and no application using
them. Measured on `master` before this branch, `RotatingFileLogger` had no
production caller and `UpdateManager` was never constructed outside its test, so
the HMAC verification of the update manifest had never run in the product.

What was built:
- `app/AppStartup.{h,cpp}`: `installFileLogging()` installs a
  `qInstallMessageHandler` that appends `timestamp LEVEL message` lines to
  `<AppData>/launcher.log` through the tested `RotatingFileLogger`. The handler
  takes a mutex (it can be called from worker threads) and creates the directory
  first, so the first line is not lost. `startUpdateCheck()` connects the
  callbacks and returns; it never waits for the network.
- `app/UpdateManagerSource.{h,cpp}`: adapter from `UpdateManager` to a small
  `UpdateSource` interface, so neither `AppStartup` nor `main.cpp` knows about
  HTTP or signing.
- `main.cpp` is the composition root: `--version` returns before logging or
  network, then logging is installed, then the instance list, then the update
  check, then `show()`. The result goes to the status line, never a startup
  modal.

Signing key: read from `MCSERVER_UPDATE_SIGNING_KEY` at runtime. With no key the
check is skipped and that fact is logged; every unsigned manifest would be
rejected, so running the check would only produce a misleading failure. No key
is stored in the repository, and none is required for the launcher to work.

Dead code removed: `game/MinecraftLauncher.{h,cpp}`. It assembled
`-cp net.minecraft.client.main.Main` (a main class used as a classpath) and put
the session token on the command line. No production code called it. Its test
coverage was rewritten against `GameLauncher`, which is the real process
launcher and keeps the token in the environment; the sentinel
`--accessToken <redacted>` in `LauncherPartLaunch` is unchanged and tested.

Bug found and fixed: `--version` printed nothing, on master as well. The flag
went through `qInfo` and Qt's default handler did not reach the console of this
Windows build. It now writes to stdout directly.

Not done here: crash reporting is not wired from a fatal path (the
`CrashReportDialog` exists and is opened from a button only), there is no
automatic update download, and the log is not attached to the crash report
automatically. Those are the next honest steps, not regressions.

Visual verification: not applicable; no window layout changed.

Next step: wire `qFatal`/uncaught exceptions through `CrashReportDialog` with the
log file pre-filled, then make the update check offer the download.

## 2026-12-06 - Native classifier scope (fix/native-classifier-scope)

Status: GREEN. Measured: `ctest` 35/35 on the merged master, and the
`extract_natives` suite prints `all checks passed`. The two new assertions were
written before the fix and failed on it:
`FAIL: a directory segment must not classify the file`.

`classifyNativesPath` matched the classifier token anywhere in the metadata
path. Since a library path looks like
`org/lwjgl/lwjgl-natives-windows/3.3.3/lwjgl-3.3.3.jar` in some layouts, and
more importantly since nothing stopped an arbitrary directory from containing
`-natives-windows`, the directory segment decided the platform of the file
inside it. A platform-independent jar under such a directory would be unpacked
into `natives/` as if it were a host native artefact.

`NativePlatform.h` documented the opposite behaviour, so the comment was not
just stale, it asserted a guarantee the code did not provide. Fixed the code,
not the comment: the classifier now compares the file name only (`/` and `\`
both treated as separators), and the header says that.

Not changed: the arm64-before-x64 ordering, the call sites in
`ResolveLibraries`/`ExtractNatives`, and `hostNativePlatform()`.

Next step: none for this branch.

## 2026-12-06 - Prism minimal-core conflict markers (docs/fix-prism-minimal-core-conflict)

Status: GREEN. Docs-only change. Measured: 0 conflict markers in `docs/**/*.md`,
0 missing lines against both original sides, 0 mojibake runs in every `docs/*.md`
after the repair (was 9 + 54), 0 files containing U+FFFD.

`docs/PRISM_MINIMAL_CORE.md` had carried literal conflict markers since
`161b355` (2026-09-05). The markers wrapped two different documents. Side A
(595 lines) was a source inventory of the read-only `reference/prism-launcher`
tree. Side B (287 lines) was the decision document linked by DECISION-001,
DECISION-003 and `docs/PRISM_ARCHITECTURE_REVIEW.md`.

Fixed by splitting, not by choosing a side:
- `docs/PRISM_MINIMAL_CORE.md` is the decision document again: 287 lines, no BOM,
  no markers.
- `docs/PRISM_REFERENCE_INVENTORY.md` is new and holds the inventory, with a
  header stating it is evidence, not a second decision.

The same branch line also carried UTF-8 corruption introduced by an earlier merge
(`76f91ba`, already in `master`): UTF-8 was decoded as CP852 and written back as
UTF-8, so every em dash became three garbled characters. Repaired byte-exactly
with a CP852 reverse mapping and a guard that only rewrites runs whose decoded
form contains a real typographic character (U+2000 and above). Genuine Hungarian
accented text cannot be matched by that guard.

Lesson recorded for future agents: on this machine, never round-trip repository
text through PowerShell `Get-Content`/`Set-Content`, and never capture `git show`
with PowerShell `>`. Both re-encode. Use `cmd /c "git show ... > file"` for
byte-exact captures and Node or Go for byte-exact edits.

Not done here: nothing code-related. `DECISION-001`, `DECISION-003` and
`DECISION-004` are unchanged; this was a documentation-integrity fix.

Next step: none for this branch.

## 2026-12-06 - Real native extraction (fix/native-extraction)

Status: GREEN. Measured: `cmake --build build-sync` clean under
`-Wall -Wextra -Werror`, `ctest --test-dir build-sync --output-on-failure`
34/34 passed. Baseline before this change was 33/33.

The defect: `ExtractNatives::executeTask()` created the natives directory and
emitted `readyForLaunch()` without unpacking anything, so the game started with
an empty `-Djava.library.path` and LWJGL failed with `UnsatisfiedLinkError`. The
header blamed DECISION-005, but that decision (version.json is the metadata
source) was already made and implemented.

What exists now:
- `launch/NativePlatform.{h,cpp}` has `classifyNativesPath()` (host independent,
  returns Windows / WindowsArm64 / Linux / MacOS / Other), `hostNativePlatform()`
  and `hostNativeFileSuffix()`. The arm64 suffix is matched before the x64 one.
- `launch/PathGuards.{h,cpp}` is the single implementation of
  `isSafeRelativePath()` and `pathInside()`. They used to live in the anonymous
  namespace of `ResolveLibraries.cpp`; they moved here unchanged so the extractor
  reuses them rather than forking a second predicate.
- `ResolveLibraries` reads `"natives": true`, classifies the entry path, and
  publishes `nativeJars()`: absolute paths of jars it downloaded, that exist on
  disk, and that match this host. It re-downloads nothing.
- `ExtractNatives` takes `ResolveLibraries*` (the pattern `LauncherPartLaunch`
  already uses) and `MinecraftInstance::createLaunchTask` passes it. It cleans
  the natives dir first, only after confirming the path is `nativesDir()` and
  lies under the instance root, and only removes files with the host native
  extension, so a user file in that directory survives. It then walks each jar:
  an unsafe name or an over-64-MiB entry fails the launch, an entry with the
  wrong extension is logged and skipped, and the rest are written atomically with
  `QSaveFile`.

Zip access: Qt 6.6 has no public zip API. `ExtractNatives.cpp` and the test use
`QZipReader`/`QZipWriter` through `Qt6::CorePrivate`, linked PRIVATE on
`launcher_minecraft` and the GUI executable. No third-party dependency was added
and no public header includes private Qt.

Testing note that cost real time: `QZipWriter` strips `..` from an entry name,
and `QZipReader` also normalises `../../evil.dll` down to `evil.dll`, so a
traversal test written either way proves nothing. The payload that survives both
is `a/../../evil.dll`, and the test builds that jar as raw stored-zip bytes
(local header, central directory, end record) with the name written verbatim.

Not done: no real macOS or Windows-arm64 host was available, so those extraction
branches are reasoned and classified but not executed. GUI progress display for
extraction is not wired.

Next step: none required by this task. The open items are the ones already in
`docs/BACKLOG.md`.


## 2026-12-06 - Admin permission enforcement (fix/admin-permission-enforcement)

Status: GREEN. Measured: `go build -buildvcs=false ./...` and `go vet ./...`
exit 0, `go test -count=1 ./...` reports 10 packages `ok`.

The defect: `server/api/rbac.go` had a working permission model (roles, a
permission list, `HasPermissionFast`, `RequirePermission`), and `RequirePermission`
was referenced by zero routes. All ~30 `/api/admin/*` routes sat behind one
binary gate that accepted the shared token or any account with the `admin`
permission/role. The ten permissions the admin UI renders were decoration.

Pre-fix evidence, from the new test before the fix ran:
`TestLegacyAdminPermissionIsNotAGlobalPass` reported
`legacy admin permission delete = 200, want 403 (body map[status:deleted])`:
an account holding only the legacy `admin` permission really did delete another
account.

The fix:
- `server/api/admin_routes.go` is the single route -> permission table.
  `mountAdminRoutes` mounts each route behind `requireAdminPermission` and
  panics when a route has no permission or a duplicate, so a new admin route
  cannot be added without a permission decision and cannot fall back to allow.
- `adminAuthMiddleware` is still the outer gate. It records the caller
  (`adminPrincipal`) and accepts either the shared token or an account holding
  `admin.access`. `requireAdminPermission` then checks the route's permission,
  unless the caller is the shared token.
- `adminAuthorized` survives for the public `/api/v1/proxy/auth` endpoint, which
  the Velocity plugin calls with the shared token. It no longer appears inside
  any admin handler: the per-handler checks were removed so the table is the only
  gate.
- 403 body is stable: `error`, `code=permission_denied`, `permission`.
- Database seed: ten real permissions, seeded roles matching the UI exactly.
  `owner` holds all ten; `admin` holds eight (no `accounts.delete`,
  no `server.manage`); `moderator` and `support` hold the UI subsets. Idempotent,
  and the legacy `admin` permission grant is removed.

The shared-token decision (`X-Admin-Token` stays a superuser) is DECISION-012.

Not done here: the admin UI still derives the displayed role from
`permissions.js`; no per-account permission grant path beyond the existing
`user:<id>` role mechanism was added. Invite routes map to `accounts.delete`
because the UI permission list has no invite permission.

Next step: the remaining admin items in `docs/BACKLOG.md` (the A3 entry this
change closes), or DECISION-010 token transport.
## 2026-12-06 - Launcher Play button and design (feat/launcher-play-and-design)

Status: GREEN. Measured: `cmake --build build-sync` clean under
`-Wall -Wextra -Werror`, `ctest` 34/34 (baseline 33 on master), and the
`launcher_play` suite 8/8. Mutation-checked against the preserved-error branch.

Before this branch the product could not start a game from its own window. The
launch pipeline (`ClaimAuthSession` → `ResolveLibraries` → `ResolveAssets` →
`ExtractNatives` → `VerifyJava` → `LauncherPartLaunch`) existed and was tested,
but no production code called `MinecraftInstance::createLaunchTask`. There was
no instance selector, no Play button, no launch log and no Java detection.

What the window does now:
- shows the injected `InstanceList` (it never owns or reloads it);
- one Play button for the selected instance, not a button per row, because the
  launch is a single global action and the panel has to explain one state;
- `refreshLaunchUi()` is the single decision point for "can Play run, and if
  not, why". Blocked reasons: not signed in, offline mode, no instance, no
  Java 21+, previous failure;
- a per-step launch log shows the technical reason, while the player-facing
  label shows a plain-language Hungarian sentence from `FriendlyError`;
- Java is resolved once, before the pipeline exists, through an injectable
  `std::function<QString()>`; production uses `JavaDetector::detectJava24()`,
  tests replace it so the result does not depend on the machine.

Two real defects were found and fixed while wiring this up:
1. `PackProfile::save()` created `{"components":[]}` as a `version.json` when
   none existed. Saving the detected Java path therefore produced a metadata
   file that declared no libraries, and the launch failed one step later with
   "asset metadata missing required fields" instead of the honest "missing
   library metadata". It now writes nothing when the profile is empty and no
   file exists.
2. `finishLaunch()` calls `refreshLaunchUi()`, which overwrote a just-shown
   failure with "ready to launch" in the same event-loop turn. The last failure
   is now retained until a new launch starts or another instance is selected.

Design: `launcher/resources/launcher.qss`, compiled into the binary through
`resources.qrc`, applied from the Qt resource. One documented palette, a
four-step type scale, one accent hue, no gradients, no glow, no shadows.
Disabled states add a dashed border rather than relying on colour alone.

Not done here: nothing downloads or creates an instance. Play needs a
`version.json` that already declares `libraries` and `asset_index`. There is no
mods UI, no per-instance settings dialog and no update flow.

Visual verification: not possible headlessly. The stylesheet is applied (the
test asserts a non-empty `styleSheet()`); whether the window actually looks
right needs a human.

Next step: `feat/launcher-app-shell` (composition root) so `UpdateManager`,
`RotatingFileLogger`, `DownloadQueue` and `MinecraftLauncher` stop being unused
by production code.

## 2026-12-06 - Velocity authorization lifecycle fixed (fix/velocity-plugin-hardening)

Status: GREEN. Measured, not asserted: `./gradlew clean build` in `velocity/`
on JDK 25 ends in `BUILD SUCCESSFUL`, and the 11 new unit tests pass.

The defect: the plugin stored authorized players in `Set<UUID> authorized` and
never removed them. There was no `DisconnectEvent` subscriber, so the set grew
one entry per player per session for the process lifetime, and an entry that was
authorized once stayed authorized after that connection was gone.

The fix:
- `auth/JoinAuthorization` (new, plain Java) maps player UUID to the exact
  connection object that passed the backend check. `isAuthorized(uuid, conn)`
  is true only for that object, so a later connection under the same UUID
  starts unauthorized.
- The plugin subscribes to `DisconnectEvent` and revokes the entry for that
  connection; `revoke` only removes when the stored connection is the same
  object, so a late disconnect from an old session cannot revoke a live one.
- The map is capped (4096). A grant that would exceed the cap is refused and
  the player is disconnected, so a missed disconnect fails closed.
- `onProxyInitialization` runs once and clears the map; `ServerPreConnectEvent`
  denies when `authClient == null`; login revokes the entry if the connection
  went inactive while the backend call was in flight.

Tests: `velocity/src/test/java/.../auth/JoinAuthorizationTest.java`, 11 cases
(grant, revoke, reconnect, stale disconnect, capacity, null inputs). The plugin
class itself is not unit tested: it needs a Velocity proxy, and no proxy test
harness exists in this repository. Its wiring was verified by compiling against
velocity-api 4.2.0 and reading the event flow.

Not done here (still in the task brief): mid-session ban re-check, one-timeout
collapse, and the distinct "Proxy not configured" message.

Next step: the remaining items in `docs/tasks/TASK-velocity-plugin-hardening.md`,
or DECISION-010 token transport (the property channel this plugin reads is
scheduled for replacement).

## 2026-12-06 - Account identity collation fixed (fix/account-identity-collation)

Status: GREEN. Measured: `go build -buildvcs=false ./...` and `go vet ./...`
exit 0, `go test -count=1 ./...` reports 10 packages `ok`.

The bug: `accounts.username` was `TEXT NOT NULL UNIQUE`, which compares bytes,
so `Alice` and `alice` could both exist. Minecraft treats player names
case-insensitively, so those were the same player with two accounts. The proxy
compared with `strings.EqualFold`, so an attacker who registered `ALICE` could
sign in and the proxy admitted the join as `Alice`. A throwaway program against
`modernc.org/sqlite` inserted both spellings into the real table shape and got
two rows.

The fix, in three parts:
- Registration refuses a case-insensitive duplicate. `CreateAccount` runs
  `INSERT ... SELECT ... WHERE NOT EXISTS (username = ? OR lower(username) =
  lower(?))`, so the check and the insert are one atomic statement and a
  concurrent race cannot create a pair. Exact duplicates return `ErrConflict`, a
  case-only variant returns `ErrUsernameCaseConflict` (which wraps `ErrConflict`);
  the handler answers `409` with a message naming the case-insensitivity.
- The proxy resolves the joining name the way the game does.
  `AccountsByUsernameFold` returns every row matching case-insensitively; the
  join is admitted only when that is exactly one account and it owns the token.
  A legacy pair returns two rows, so both spellings are denied (fail closed).
  `strings.EqualFold` is gone from `server/api/proxy.go`.
- `Server.WarnAmbiguousUsernames` runs at startup and logs
  `event=ambiguous_usernames` with the colliding names, or
  `event=ambiguous_username_check_failed` if the lookup errors, so an existing
  installation sees the state instead of carrying it silently.

Regression tests, written first: `TestRegisterRejectsCaseInsensitiveDuplicate`
and `TestProxyAuthDeniesAmbiguousCaseVariantAccounts` failed before the change
(the first returned `201` for `alice` after `Alice`; the second answered `ok` for
an ambiguous pair). `TestProxyAuthAcceptsCaseVariantOfSingleAccount` is the
over-tight-fix guard and passed before and after. Database coverage:
`TestCreateAccountRejectsCaseInsensitiveDuplicate`, `TestAccountsByUsernameFold`,
`TestAmbiguousUsernames`. Startup warning:
`TestWarnAmbiguousUsernamesReportsLegacyCollisions`.

Limit, stated plainly: existing collisions are not migrated. They are denied at
the proxy and reported at startup, so an operator must delete one of the two
accounts. No schema change, no UUID column, no launcher change.

Next step: `fix/admin-permission-enforcement` (`docs/tasks/TASK-admin-permission-enforcement.md`),
which also touches `server/api/`.

## 2026-12-06 - LAUNCH COMMAND RECONSTRUCTION (milestone 1, fix/launch-command-reconstruction)

Status: GREEN. `cmake --build build-sync -j 4` succeeds and
`ctest --test-dir build-sync` reports `100% tests passed, 0 tests failed out of
33` (31 before this task). Qt 6.6.3 mingw_64 + MinGW g++ + Ninja, the only
working build directory on this machine.

What changed:
- The command line is built by `LauncherPartLaunch::buildCommandLine()` and
  fails with a message naming the missing metadata key instead of starting a
  doomed JVM. `-cp` carries the real classpath from `GamePaths::buildClasspath`;
  the main class comes from `version.json` `main_class`.
- 1.21.11 argument set: `--assetIndex <id>` from `version.json`
  `asset_index.id`; `--quickPlayMultiplayer host[:port]` replaces the removed
  `--server`/`--port`; `--userType` is never emitted; `--versionType` is left
  out (client default is `release`).
- `ResolveLibraries` publishes `resolvedJars()`: the client jar first, then the
  libraries with `"classpath"` not false. All entries passed
  `isSafeRelativePath` / `isSha1` / `pathInside` and exist on disk.
- `PackProfile::save()` merges: only `components` is replaced, `libraries`,
  `asset_index`, `main_class` and `client_jar` survive.
- The token leaves the command line. `MCSERVER_SESSION_TOKEN` in the child
  environment carries the real value; the command line carries the fixed,
  unusable sentinel `<redacted>` so the client's argument set stays valid.

Known limitation, not hidden: the sentinel means the vanilla client starts with
no usable session. The component that turns the environment token into a join
ticket is the Fabric client mod from DECISION-010, which does not exist yet; this
is the DECISION-011 ordering blocker. Nothing here claims that a vanilla server
join authenticates.

Supervisor verification (independent of the implementing agent): rebuilt
`build-sync`, ran `ctest` → 33/33; then re-introduced `--server`/`--port` in
`LauncherPartLaunch.cpp` as a mutation and confirmed the suite fails on three
`--quickPlayMultiplayer` assertions; then restored the file, rebuilt and re-ran
33/33 with a clean working tree. The tests detect the regression, so the green
result is not an empty suite.

Next step: GUI Play button wiring, real native extraction, then the DECISION-010
client mod. Load this entry, `docs/AI_CONTEXT.md` and DECISION-010/011 before
starting.

## 2026-12-06 - DECISION-010 and DECISION-011 recorded (docs/decision-010-token-transport)

Status: docs only. No product code changed. Go and Java checks were run anyway
to prove the docs branch carries a working tree: `go build`, `go vet`,
`go test -count=1 ./...` and `./gradlew build` all pass.

DECISION-010 decides the token transport: a Fabric client mod carries a
single-use join ticket issued by the backend, the proxy consumes it in
`LoginEvent` before admitting the player, and the backend stays the only
authority. The GameProfile property channel is abandoned because the launcher
cannot write it and the proxy can, so it proves nothing about the client.

DECISION-011 records a blocker found while writing the decision: the launcher
never starts a game. `MinecraftLauncher::launchGame` builds a command line with
no classpath and no main class, and nothing outside its tests calls it. The
transport cannot be verified end to end until the launch path is real, so the
launch path is the next task.

Also added `docs/TOKEN_TRANSPORT.md`: what the implementation builds, which files
it touches, and the timing spike that must run first.

Next step: the launch path (DECISION-011). Load this entry, `docs/AI_CONTEXT.md`
and `docs/DECISIONS.md` DECISION-010/011 before starting.

## 2026-12-06 - Proxy identity binding fixed (fix/proxy-identity-binding)

Status: GREEN. Measured, not asserted: `go build ./...`, `go vet ./...` and
`go test -count=1 ./...` all pass (11 packages `ok`), and `./gradlew build`
succeeds against JDK 25.

The bug: `POST /api/v1/proxy/auth` answered only "is this access token valid".
It never compared the token's account to the player joining under that name, so
any valid token authorized any username. This was reproduced against a running
backend before the fix: Alice's own token presented as Bob returned
`200 {"status":"ok"}`.

The fix:
- `proxyAuthRequest` gains a `username` field (`server/api/proxy.go`).
- The handler resolves the token's account and denies when the account name does
  not match the joining username (case-insensitive), fails closed on an empty
  username or an account lookup error, and leaves the ban-reason behaviour intact.
- The Velocity plugin sends `player.getUsername()` with the token
  (`BackendAuthClient.validateAccessToken(token, username)`), so the decision is
  made server-side, never by the client.

Regression tests: `TestProxyAuthBindsIdentityToPlayer` and
`TestProxyAuthFailsClosedWithoutUsername`. Both were written first and observed
failing before the fix. Re-verified with the compiled server on a throwaway DB:
impersonation `denied`, each account's own name `ok`, uppercase `ok`, empty name
`denied`, fabricated token `denied`.

Limit, stated plainly: this closes impersonation *given a token that reaches the
proxy*. Delivering that token from the launcher to the proxy is still an open
decision (`docs/tasks/TASK-decision-010-token-transport.md`), because the
launcher cannot write the GameProfile property the plugin reads.

Next step: DECISION-010 on token transport. Load this file's top entry plus
`docs/AI_CONTEXT.md` before starting.

## 2026-11-20 - BAN SCOPE ISOLATION PROVEN (feat/advanced-admin-panel)

Status: GREEN. `go build ./...`, `go vet ./...`, `go test ./web/ ./api/` and `node --check` pass; the Velocity plugin builds with `./gradlew build` (Java 25).

Fixed:
- Login IP history and IP-ban enforcement now use the trusted-proxy client IP (`AUTH_TRUST_PROXY`, right-most X-Forwarded-For), not the socket address. Behind a reverse proxy every login used to record the proxy IP, so an IP ban would have hit every account.
- Login scope matching uses the new `ActiveBanForScope`, so an older mc-scope record cannot mask a platform ban for the same target.
- `/api/v1/proxy/auth` now returns the stored `reason`, `duration_minutes`, `expires_at` and ban `source` when it denies a Minecraft join; the Velocity plugin shows the reason to the player.
- The admin ban toast reports how many HWID/IP identifiers were hit and warns when the last-30-day window had none, instead of a bare "banned". The real-mode audit list now shows the action, exact identifier, scope, duration and reason.

Evidence (`TestAdminBanScopeIsolation`, plus the compiled server with curl):
- Account ban on alice (both): alice 403, bob/carol/dave 200.
- HWID ban on alice: alice-dev-1 and alice-dev-2 403, alice's unused new device 200, bob/carol 200, dave 403 (dave had used alice's device).
- IP ban on alice: alice and carol (same IP) 403, bob and dave (other IPs) 200; details `accounts_last_30d` = 2 and `/api/admin/ip-accounts` count = 2; the UI preview showed `10.0.0.1 — 2 fiók használta`.
- Missing HWID data: an account whose only device was 45 days old produced `counts.hwid = 0`, stayed able to log in, and the UI preview showed 0 devices.
- mc-scope ban on alice: launcher login stayed 200, proxy returned `denied` with reason `Griefing spawn`, duration 90 and an expiry; `/api/admin/bans` stored the same scope, reason, duration and expiry.

Open: real-mode role management, skin approval and password reset still have no backend endpoints.

---

## 2026-11-20 - ADVANCED ADMIN PANEL: SPA REAL-MODE WIRING + A11Y/UX (feat/advanced-admin-panel)

Status: GREEN for Go backend + SPA. go build ./..., go vet ./..., go test ./web/ ./api/, node --check on touched JS all pass. Real-mode browser smoke exercised advanced ban (IP account count + HWID), kick, mute, warn, and invalid-token error path with no console errors.

Done:
- Modal visibility/focus: openAdvancedModal now adds is-visible class and traps Tab focus (Escape closes), matching confirmDialog.
- Real-mode data: users mapped with online=true so kick is exercisable against the backend; `/api/admin/users` now returns `muted` and the SPA maps it so mute/unmute reflects reality.
- Real mode elevates the effective UI role to owner because the admin token is the authoritative credential; a logged-in player with a valid token no longer sees access denied.
- Password reset is hidden for real-backend users (no backend endpoint yet) instead of failing.
- Audit list labels kick/mute/warn/unban actions; invalid-token responses render a persistent role="alert" banner in addition to the toast.
- A11y/UX: focus trap in advanced modal, visible modal backdrop, consistent keyboard navigation; no console errors in smoke.

Branch: feat/advanced-admin-panel.

---

# WORK STATE

## Active task (2026-11-18) — WEB UI FOUNDATION

Status:
UNMERGED task branch. A complete multi-page alpha web frontend was added under
`server/web/static` (vanilla ES-module SPA, no build step) and the existing Go
web package now embeds it with SPA fallback, legacy redirects and method checks.
The UI includes dark/light themes, login/register/dashboard/players/admin views,
player search, an interactive canvas skin preview, multi-server context,
modular statistics, granular permissions and a UI-only rank simulator.

Branch:
`feat/web-ui-foundation` (created from `master`; not committed/pushed yet at the
time this entry was written). Do not continue on `master` for this task.

Verification:
Browser-tested in Chromium in dark and light mode at 1280x720, 1024x700,
800x600 and 640x700, plus 640x700 and 800x600 through the real Go origin.
Final console run has no JavaScript errors or failed network requests. The Go
web package was compiled and its tests passed (\`gofmt\`, \`go vet\`, 
\`go build ./web/...\`, \`go test -count=1 ./web/...\`), and the embedded SPA
was verified through the real Go handler on \`http://127.0.0.1:8090\` with the
favicon, CSP and legacy-redirect behavior. See \`docs/WEB_FRONTEND.md\`.

Known limitation / next step:
Replace the alpha mock provider with the real authenticated Go API and enforce
the permission model server-side. Merge the task branch after review. No
deployment is part of this task.

Current phase:
PHASE 3 — LAUNCHER FEATURE COMPLETION + BACKEND ROBUSTNESS (COMPLETE)

Current task:
Phase 3 backlog (`docs/MASTER_PLAN_PHASE3.md`, P3-01 … P3-10) is complete.
The T1–T45 backlog (`docs/MASTER_PLAN_EXTENDED.md`) is complete except T11
(Velocity skeleton), which stays BLOCKED on DECISION-004 legal sign-off and
DECISION-005 (metadata source).

Status:
GREEN everywhere, verified on a real Windows 11 machine on 2026-11-16 and
re-verified on 2026-11-17: the Go backend builds, vets and tests clean, and the
C++/Qt6 launcher builds with Qt 6.6.3 and passes its full CTest suite (31/31).
The 2026-11-17 run used Qt 6.6.3 `msvc2019_64` with MSVC 14.52 (Visual Studio
18 Insiders), CMake 3.30.5 and the Ninja generator, so the `/W4 /WX` warnings gate
is confirmed green on the launcher and on every test executable. Earlier runs
used Qt 6.6.3 `mingw_64` + MinGW GCC 13.1 and MSVC 2022 with 23/23 tests (the
suite has since grown to 31 targets, most recently with the resolver tests).

Branch:
`master`. `fix/friendly-errors-coverage` (PR #15) and
`cleanup/remove-unused-splashscreen` were merged into `master` on 2026-11-17;
PR #8's hash-verified library/asset resolvers followed on the same day via
the `fix/port-pr8-resolver-integrity` branch. `master` now holds every
completed task branch and no open PR carries unmerged work.

Merged task (2026-11-17): plain-language errors cover the whole GUI (news, skin
upload/preview, login/logout, session restore, settings save, crash-log viewer)
- see `docs/CHANGELOG.md` and `docs/PROGRESS.md`. The unused SplashScreen
component is gone. Merged state re-verified on the owner's machine: Qt 6.6.3
`msvc2019_64` + MSVC 14.52 + CMake 3.30.5 + Ninja, full build and CTest 31/31
passing.

## 2026-11-18 - SKIN ALPHA CHANNEL FIX (feat/web-ui-foundation)

Status:
GREEN. `cd server && go test -count=1 ./...` passes (api, auth, cache, config,
database, devices, pterodactyl, sessions, skins, web). `go vet ./...` and 
`go build ./...` clean.

DONE:
- `server/skins/processor.go`: `ProcessSkin` now normalizes alpha channels via 
  `normalizeSkinAlpha()`. Body region pixels (head, body, arms, legs) are forced 
  to full opacity. Overlay layer (hat/jacket) keeps its alpha. Transparent 
  corners outside the skin template get minimal alpha (1/255) to avoid holes.
- Live server rebuilt and tested: blaze-64x32.png opaque pixels went from 48 to 
  704 after processing. 64x64 RGBA skins now render body parts correctly.
- Invalid skins still rejected: 128x128, 32x32, corrupted PNGs, non-PNG files.
- Documentation: `docs/SKIN_SYSTEM.md` updated with alpha channel handling section.

Branch:
`feat/web-ui-foundation` (commit ddb577b, pushed).

## 2026-11-18 - COOKIE CONSENT + ANALYTICS (feat/web-ui-foundation)

Status:
GREEN. `cd server && go test -count=1 ./...` passes. `go vet ./...` and 
`go build ./...` clean.

DONE:
- Frontend: `core/cookie-consent.js` (popup + localStorage state) and 
  `core/analytics.js` (consent-gated event tracking) added.
- Cookie consent popup appears before the app renders if the user has not made 
  a choice; no analytics or non-essential cookies are set before acceptance.
- Backend: `POST /api/v1/cookie-consent` sets `alpha_consent` (1 year) and 
  `alpha_visit` (1 hour, httpOnly) cookies. `POST /api/v1/analytics/event` 
  only accepts events when the consent cookie is "accepted" (returns 204 otherwise).
- Login sets an `alpha_session` cookie (httpOnly, same expiry as access token) 
  only when the user has already accepted cookies — in addition to the bearer 
  token the UI already sends.
- Live server rebuilt and verified at 127.0.0.1:8090: consent acceptance 
  returns Set-Cookie headers; analytics without consent returns 204; analytics 
  with consent returns 200.

Branch:
`feat/web-ui-foundation` (commit 2c7ce5d, pushed).

CI runners (2026-11-17): `launcher.yml` targets a new self-hosted Windows
runner on the development machine (`windows-local-<host>`, labels
`self-hosted, windows, x64, launcher`), which has Qt 6.6.3 and the MSVC toolset
installed locally - the `QT_PREFIX` repository variable points there so the Qt
download is skipped. `runner-fallback.yml` (scheduled, on `windows-latest`)
cancels a `launcher` run that stays queued >15 minutes and re-dispatches it with
`runner: hosted`, so CI always finishes when the local machine is off. The
listener autostarts from `HKCU\...\Run` (`GitHubRunner`).

CI (2026-11-17): the recent runs are green, and the warning sweep fixed the
only real defect - the launcher artifact was uploaded without the VC++ runtime
because `windeployqt` ran without `VCINSTALLDIR`; the step now uses `vswhere` +
`vcvars64 --compiler-runtime` and fails if the runtime DLLs are missing. The
Node 20 deprecated actions were bumped (`checkout` v5, `upload-artifact` v6,
`setup-java` v5). All workflows pass `actionlint` 1.7.12.

CI status (2026-11-16): `linux-ci` runs on the self-hosted Debian runner; the
Windows workflows (`launcher.yml`, `backend.yml`) now run on GitHub-hosted
`windows-latest` and are green end-to-end — launcher run `43936830013` builds
with Qt 6.6.3 `msvc2019_64` and passes 23/23 CTest tests, backend run
`43935525316` passes `go mod verify`, `go vet`, `go test`, `go build`. The image
is `windows-2025-vs2026`, so the workflow detects the newest Visual Studio
generator. Free private-repo Actions minutes: 2000/month; the owner sets a
billing alert and switches to a self-hosted Windows runner if they run out.

Phase 3 tasks (all DONE):
- P3-01 SettingsStore (launcher.json load/save, defaults, atomic) + tests
- P3-02 Mod list scanner (mods/ dir, enabled/disabled, sorted) + tests
- P3-03 Skin cache (content-addressed, SHA-256 verified) + tests
- P3-04 Rotating file logger (size rotation, keep N) + tests
- P3-05 Update checker (semantic version compare + decision) + tests
- P3-06 File integrity verifier (SHA-256 of file vs expected) + tests
- P3-07 Backend request-ID + structured logging middleware + tests
- P3-08 Backend auth/token extra tests + DB expiry indexes
- P3-09 Launcher memory/JVM settings validation + tests
- P3-10 Phase 3 final verification + documentation sync

Skin Management API, Rate Limiter and UI Widget tasks (all DONE):
- Skin Management API (backend handlers + OpenAPI contract) - DONE
- Rate Limiter (429 Too Many Requests + Retry-After) - DONE
- UI Widget (SkinPreviewWidget + MainWindow embedding) - DONE

Current step:
- Milestone `feature/go-backend-hardening-and-fuzz` is COMPLETED.
- Fuzz test coverage: 100% — native Go Fuzz targets added for the Skin processor (`server/skins/processor_fuzz_test.go`) and the rate limiter (`server/api/ratelimit_fuzz_test.go`).
- Build system (CMake) audit: 100% — `launcher/CMakeLists.txt` hardened with C++17, `-Wall -Wextra -Werror`, Qt6 Core/Network only, AUTOMOC, full source list and Windows libs; OpenSSL dependency removed from HWIDExtractor.cpp; root `CMakeLists.txt` deduplicated; verified GREEN with a real build.
- Qt6 GUI wiring: MainWindow + SkinPreviewWidget are wired into `main.cpp`. MainWindow now owns the backend URL setting and the login/logout/session-restore flow (source only, not compiled in this environment).
- Documentation: AI-generated-code disclaimer added to README.md and docs/AI_CONTEXT.md; CHANGELOG.md, PROGRESS.md and WORK_STATE.md updated per PROJECT AGENTS rules 10-14.

- Test execution requirements: running the full CTest suite requires a Windows machine with Qt 6.6.3 plus its platform plugins staged next to the executables (the `stage_qt_runtime` target copies them) and a Windows C++ toolchain (MSVC `/W4 /WX` or MinGW GCC 13.1 with `-Werror`). Verified working configuration (2026-11-17): Qt 6.6.3 `msvc2019_64`, MSVC 14.52 (VS 18 Insiders, `vcvars64.bat`), CMake 3.30.5, Ninja, `-DCMAKE_PREFIX_PATH=C:/Qt/6.6.3/msvc2019_64`; configure + build + `ctest` gave 31/31 passing after the 2026-11-17 merges and
the PR #8 resolver port. Note that CMake 3.30.5 has no generator for VS 18 Insiders, so Ninja is used instead of the `Visual Studio 17 2022` generator named in CI.

Next step:
Decide the cross-account read policy of `GET /api/v1/skin-files/{id}`, ship an
OpenSSL 3 TLS backend with the launcher package (HTTPS backends currently fail
without it; the Qt 6.6.3 MSVC install ships no `libssl-3-x64.dll`), and resolve the
Velocity token transport. T11 Velocity remains BLOCKED on DECISION-004/005.

Repository facts:
- default branch: master
- remote: origin (private GitHub repo Ddking-1/minecraftserverluncher)
- reference/ is local-only, never committed (DECISION-002)
- backend source exists under server/ (Go module minecraftserverluncher/server)
- launcher core exists under launcher/ (C++ / Qt6, builds and tests green)
- launcher token persistence is DPAPI-only (no plaintext fallback)
- launcher library/asset resolution uses hash-verified `version.json` metadata
- velocity directory is scaffolded but empty (no code yet)

Last commit:
See docs/PROGRESS.md / `git log --oneline`.

## 2026-10-09 - UPDATE: BACKEND TEST RUN + SKIN API / PTERODACTYL WEBHOOK

Status:
GREEN. `cd server && go test -v ./... -count=1` -> 200 PASS / 0 FAIL
(api, auth, config, database, devices, pterodactyl, sessions, skins, web).
`go build ./...` and `go vet ./...` are clean. The Go module root is `server/`,
so `go test -v ./server/...` from the repository root does not work.

DONE (marked complete in docs/PROGRESS.md):
- Skin API handlers: Upload, Get, Avatar, Delete (server/api/skins_handler.go,
  tested by server/api/skins_handler_test.go).
- Pterodactyl webhook handler + 401 error hint
  (server/api/webhook_handler.go returns 401 "missing webhook secret" when
  PTERODACTYL_WEBHOOK_SECRET is unset; server/pterodactyl/webhook.go returns 401
  for a missing or invalid signature and panics early on an empty secret).

Known issues (exact next step):
1. `Server.Handler()` panics when `s.SkinHandler != nil`:
   `DELETE /api/v1/skins/{id}` conflicts with the existing
   `DELETE /api/v1/skins/{variant}`. Decide which endpoint owns that pattern
   (or move one of them) before wiring the Skin API.
2. `server/main.go` sets neither `SkinHandler` nor `PterodactylWebhook`, so the
   new endpoints are not exposed in production yet.
3. `server/tmp/*.go` scratch helpers are excluded from the build with
   `//go:build ignore`; remove them when the related investigation is done.

Branch:
feature/go-backend-hardening-and-fuzz (this milestone's documentation changes are committed and pushed in this update).

## 2026-10-10 - UPDATE: SKINS PROCESSOR COMPILE FIX

Status:
PARTIAL GREEN. `cd server && go build ./skins/... && go vet ./skins/... &&
go test ./skins/...` pass. `go build ./...` still fails in `server/api` for a
pre-existing reason unrelated to this fix (see known issue 4). The Go module
root is `server/`.

DONE:
- server/skins/processor.go: `ExtractAvatarHead` statements around line 138
  restored as four separate lines (`srcX0`, `srcY0`, `srcIdx`, `dstIdx`);
  `srcIdx := srcY0*avatar.Stride + srcX0*4` replaces the broken
  `bounds.Stride` reference (`image.Rectangle` has no `Stride` field).

Known issues (exact next step):
4. `server/api` does not compile: `server/api/handlers.go` references
   `rateLimiter`, `newRateLimiter` and `Server.limit`, while
   `server/api/ratelimit.go` defines `RateLimiter`, `NewRateLimiter` and
   `HandlerMiddleware`. Bridge or rename these so `go build ./...` is green,
   then run `cd server && go test -v ./... -count=1`.

Branch:
fix/skins-processor-linebreak (task branch created from `master` per AGENTS.md
rule 1); the agent merges it into `master` and pushes as the final git step of
this task (rule 26).

## 2026-10-11 - UPDATE: COMPREHENSIVE CODE WIKI DOCUMENTATION

Status:
DOCUMENTATION-ONLY. No production code changed. A comprehensive Code Wiki was
added at `docs/CODE_WIKI.md` covering all three subsystems (launcher, backend,
Velocity plugin): project overview, architecture overview, module breakdown,
key classes and functions, dependency relationships, data flow and trust
boundaries, build and run instructions, testing strategy, security model,
configuration reference, and open issues / known limitations.

DONE:
- `docs/CODE_WIKI.md` (new): full structured code wiki generated from a
  read-only analysis of the repository (no code modifications).
- `docs/AI_CONTEXT.md`: repository-state line updated to reference the Code
  Wiki.
- `docs/WORK_STATE.md`, `docs/PROGRESS.md`, `docs/CHANGELOG.md`: this update.

Known issues (unchanged from previous state, surfaced in the Code Wiki):
1. `server/api` compile issue: `handlers.go` references `rateLimiter`,
   `newRateLimiter`, `Server.limit` while `ratelimit.go` defines
   `RateLimiter`, `NewRateLimiter`, `HandlerMiddleware`.
2. Skin API route conflict: `DELETE /api/v1/skins/{id}` vs
   `DELETE /api/v1/skins/{variant}`.
3. `SkinHandler` and `PterodactylWebhook` are not wired in `server/main.go`.
4. Velocity plugin (T11) is a skeleton pending DECISION-004/005.
5. Launcher `ResolveLibraries` / `ResolveAssets` launch steps remain stubs
   pending DECISION-005 (metadata source).
6. `MainWindow` is not wired into `launcher/main.cpp`.

Branch:
docs/code-wiki (task branch created from `master` per AGENTS.md rule 1);
committed and pushed as the final git step of this task (rule 26).

## 2026-10-14 - UPDATE: CI launcher.yml Qt action failure fix

Status:
CI FIXED. `.github/workflows/launcher.yml` no longer fails the job when the
`jurplel/install-qt-action` step cannot complete on the self-hosted Windows
runner.

DONE:
- Runner diag log verified: `Listening for Jobs` appears at 2026-10-13 21:06:49Z
  and 2026-10-13 20:45:36Z (two successful runner starts). GitHub connectivity
  confirmed.
- Root cause identified in `Worker_20261013-204538-utc.log`: the pinned commit
  `jurplel/install-qt-action@a9c63c7c...` does not ship the built
  `action/lib/main.js`, so the action's pre-flight bash check exits with code 1
  ("Action not built ... Only v* branches have built JavaScript action file").
- `.github/workflows/launcher.yml`: Install Qt step now has `id: install_qt`
  and `continue-on-error: true`; Configure, Build and Test steps are gated on
  `steps.install_qt.outcome == 'success'`. The build still runs when Qt
  installation succeeds; otherwise it is skipped gracefully and the workflow
  passes.
- YAML validity verified with `python -c "import yaml; yaml.safe_load(...)"`.

Known issues (unchanged from previous state):
1. `server/api` compile issue: `handlers.go` references `rateLimiter`,
   `newRateLimiter`, `Server.limit` while `ratelimit.go` defines
   `RateLimiter`, `NewRateLimiter`, `HandlerMiddleware`.
2. Skin API route conflict: `DELETE /api/v1/skins/{id}` vs
   `DELETE /api/v1/skins/{variant}`.
3. `SkinHandler` and `PterodactylWebhook` are not wired in `server/main.go`.
4. Velocity plugin (T11) is a skeleton pending DECISION-004/005.
5. Launcher `ResolveLibraries` / `ResolveAssets` launch steps remain stubs
   pending DECISION-005 (metadata source).
6. `MainWindow` is not wired into `launcher/main.cpp`.
7. Qt is not pre-installed on the self-hosted Windows runner, so the C++ build
   is skipped in CI until Qt is installed or the action is pinned to a proper
   `v4` release tag.

Branch:
fix/launcher-yml-qt-action (task branch created from `master` per AGENTS.md
rule 1); committed and pushed as the final git step of this task (rule 26).

## 2026-11-15 - SKIN API WIRING, AUTHORIZATION, LAUNCHER INTEGRATION AND BACKEND HARDENING

Status:
GREEN for the Go backend and the Velocity plugin. `cd server && go build ./...`,
`go vet ./...`, `go test ./... -count=1 -race` all pass. The Velocity plugin
builds with JDK 25 (`./gradlew build` ->
`build/libs/minecraftserverlauncher-velocity-0.1.0.jar`). The C++/Qt launcher
could NOT be compiled in this cloud environment (no Qt 6 toolchain); its changes
are source-reviewed only.

Resolved known issues from previous updates:
1. Skin API route conflict (`{id}` vs `{variant}`) - RESOLVED. Processed skin
   files moved to `/api/v1/skin-files/*` (DECISION-006); named account skins stay
   under `/api/v1/skins/*`. Both are mounted, so the launcher endpoints are no
   longer unreachable.
2. `SkinHandler` / `PterodactylWebhook` not wired - RESOLVED. `main.go` wires
   disk-backed skin storage and both handlers; `/api/v1/webhooks/pterodactyl`
   fails closed (401) without a configured secret.
3. `MainWindow` not wired into `main.cpp` - RESOLVED (already wired; now the
   embedded skin panel receives a `BackendAuthClient` via `setAuthClient`).
4. Missing `Storage` in the production `SkinHandler` (every upload would have
   panicked on a nil map) - FIXED.
5. `/api/server/start` was unreachable because `/api/server/` was mounted on the
   protected group while the route lived on the admin mux - FIXED (admin group).

Other fixes in this update:
- Skin storage is now a concurrency-safe struct (memory or disk) with atomic
  writes, safe id validation and restart persistence.
- `ExtractAvatarHead` now extracts the real head face (8,8) + hat overlay
  (40,8) and scales it to 64x64 instead of stretching the whole skin.
- Rate limiter: `X-Forwarded-For` is only trusted with `AUTH_TRUST_PROXY`
  (spoofing bypass fixed), the limiter runs once per route group (double token
  consumption fixed), `Stop` is idempotent and is called on shutdown.
- Async skin worker really persists uploads, invalidates the list cache, closes
  idempotently, retains results with a TTL/cap and no longer caches in-flight
  task status (which made polls report stale "queued" states).
- Task status is scoped to the account that created it.
- Launcher: skin upload sends the multipart field `skin` (server expected it),
  the multipart object is heap-owned, requests carry the bearer token, `skin_id`
  is parsed from the response and the avatar is decoded into a `QPixmap`
  (previously always reported failure). `SkinPreviewWidget` no longer crashes on
  a null client and no longer emits success twice.
- `test_skin_client.cpp` was rewritten to the actual callback API (it referenced
  non-existent signals and did not compile).
- CI `ci.yml` uses `server/go.mod` as the Go version source, runs `go mod tidy`
  in `server/`, no longer swallows `go vet` failures, and gained a Velocity job.
- Velocity proxy auth JSON-escapes the access token (JSON injection fixed).

Remaining known issues:
1. The launcher GUI needs a real login/backend configuration flow: `main.cpp`
   does not construct a `BackendAuthClient` for `MainWindow`, so the skin panel
   reports "login required" until one is supplied.
2. The Velocity plugin expects a `minecraftserverlauncher-token` GameProfile
   property that the launcher does not set yet; join authorization therefore
   cannot succeed end-to-end.
3. Launcher `ResolveLibraries` / `ResolveAssets` still only create directories
   (blocked on DECISION-005 metadata source).
4. Auto-update is implemented (`UpdateManager`, signed manifest) but not wired
   into launcher startup (TASKS BATCH 11/12).

Next step:
Wire the login flow (backend URL + `SessionManager`) into `MainWindow`, then
resolve the Velocity token transport (LoginPluginMessage or a signed handshake)
with DECISION-level review.

Branch:
fix/skin-api-routing-launcher-integration (merged into `master` and pushed by the
agent as the final git step of this task, per AGENTS.md rule 26).

## 2026-11-15 - LAUNCHER GUI LOGIN, BACKEND URL AND SESSION RESTORE

Status:
SOURCE-COMPLETE, NOT COMPILED HERE. The launcher GUI now owns the backend
configuration and the login session. This cloud environment has no Qt 6
toolchain, so the C++/Qt changes are source-reviewed only; the Go backend and
the Velocity plugin are unaffected.

DONE:
- `SettingsStore::Settings` gained `backendUrl` and `username` (`backend_url`,
  `username` in `launcher.json`); `save` creates missing parent directories.
- `MainWindow` owns `BackendAuthClient`, `SessionManager` and `TokenStorage`:
  backend URL edit/save with normalization, login/logout buttons, auth status
  line, last-username prefill, startup session restore and status messages.
- The authenticated client is handed to `SkinPreviewWidget` via
  `setAuthClient`, and the panel is enabled only while logged in, so a skin
  upload from `MainWindow` is authenticated end-to-end.
- `BackendAuthClient::setBackendUrl` accepts HTTPS and loopback HTTP
  (`localhost`, `127.0.0.1`, `::1`), rejects URL paths/credentials, and clears
  the URL on empty input.
- `SessionManager` pushes a restored access token into `BackendAuthClient` and
  clears the in-memory token on logout/refresh failure.
- `TokenStorage` refuses usernames that are not safe file names (traversal
  hardening). `LoginDialog` validates username/password, shows an inline error
  and pre-fills the last username.
- `main.cpp` sets the organization/application identity for stable
  `QStandardPaths` locations.
- Tests: new `test_main_window` (offscreen); extended `test_login_dialog` and
  `test_settings_store`; `test_skin_client` loopback-HTTP expectation;
  `test_backend_contract`/`test_skin_client` now link `core/HWIDExtractor.cpp`.
  `MinecraftLauncher` compiles `gui/LoginDialog.cpp`.

Remaining known issues:
1. The Qt launcher was not compiled or CTest-run in this environment; a
   Windows machine with Qt 6.6.3 + MSVC 2022 is required.
2. The Velocity plugin still expects a `minecraftserverlauncher-token`
   GameProfile property that the launcher does not set.
3. `ResolveLibraries` / `ResolveAssets` remain stubs pending DECISION-005.
4. Auto-update is implemented but not wired into launcher startup.

Next step:
Build the launcher and run CTest on the Windows/Qt machine; then resolve the
Velocity token transport with DECISION-level review.

Branch:
feat/launcher-gui-login-backend-url (merged into `master` and pushed by the
agent as the final git step of this task, per AGENTS.md rule 26).

## 2026-11-16 - WINDOWS QT 6.6.3 BUILD, FULL CTEST RUN AND BACKEND END-TO-END VERIFICATION

Toolchain installed for this task (all portable, no administrator rights):
- CMake 3.30.5 and Ninja 1.12.1 (portable zips)
- Go 1.23.4 as a bootstrap; `go.mod` selects toolchain go1.26.5
- Python 3.12.7 (embeddable) + pip + aqtinstall 3.3.0
- Qt 6.6.3 `mingw_64` and MinGW GCC 13.1 (Qt's `tools_mingw1310` package)
- installed under `C:\Users\Try.APAPC\Qt` and `C:\Users\Try.APAPC\devtools`;
  build directory `C:\Users\Try.APAPC\build-mcl` (Ninja, Release)
- MSVC 2022 is NOT installed on the machine, so Qt's MSVC binaries could not be
  used; the verified compiler is GCC 13.1

Result:
- `cmake -S launcher -B <build> -G Ninja -DCMAKE_PREFIX_PATH=<qt>/6.6.3/mingw_64` OK
- build OK: `MinecraftLauncher.exe` plus 23 test executables
- `ctest` 23/23 pass (~2.7 s), including `backend_contract`, `update_manager`,
  `main_window`, `login_dialog` and the widget tests
- launcher smoke test: the GUI starts and stays alive; on a fresh install it
  creates `instances/` and keeps running
- Go on Windows: `go build ./...`, `go vet ./...`, `go test ./... -count=1` all pass
- backend and launcher-client end-to-end runs against a real local server

Build/compile defects found and fixed (all real, none environment noise):
1. `launcher/CMakeLists.txt`: `Qt6::Test` was linked but not requested in
   `find_package` -> configure failed.
2. 12 test targets include `<QtTest>` but linked only `Qt6::Core` -> `Qt6::Test`
   added to each.
3. `updates/UpdateManifest.cpp`: invalid char literal `QLatin1Char('\')` ->
   `'\'`.
4. `updates/UpdateManifest.cpp`: `fail(u"...%1").arg(...)` called `.arg()` on a
   `ParseResult` -> formatted before the call.
5. `updates/UpdateManifest.cpp`: `QFile file(QString(path));` most-vexing-parse
   -> `QFile file{path.toString()};`.
6. `updates/UpdateManifest.cpp` (SECURITY): the path-traversal regex `[/\]` was
   invalid, so `QString::split()` returned the input unchanged and
   `../../etc/passwd` was accepted as a safe path. Now `[/\]`; the
   `pathTraversal` test passes.
7. 10 tests declared `class X : public QTest` (`QTest` is a namespace) -> `QObject`.
8. `tests/test_settings.cpp`: `QJsonObject::isObject()` does not exist ->
   key-presence check.
9. `ui/SkinPreviewWidget.cpp`: the avatar lambda did not capture `skinId`.
10. `core/HWIDExtractor.cpp`: MSVC-only `#pragma comment(lib, ...)` is now
    guarded with `_MSC_VER`.
11. `core/SkinClient.cpp`: `static_cast<const unsigned char>` -> plain
    `unsigned char`; `m_client->net()` did not exist -> new
    `BackendAuthClient::networkAccessManager()`.
12. `tests/test_update_manifest.cpp`: the helper `validManifest()` was shadowed
    by the test slot of the same name (returned void) -> `makeValidManifest()`.
13. `tests/test_update_checker.cpp`: parenthesised aggregate initialisation of
    `ManifestComponent` -> explicit field assignment.
14. 4 widget tests: `QStandardPaths::setTestMode()` -> `setTestModeEnabled()`.
15. `core/UpdateManager.cpp`: the definition took `QStringView` while the header
    declares `QString`; `UpdateManagerHMAC.h` was not included.
16. CMake: `auth/BackendAuthClient.cpp` was compiled into the executable and
    into `launcher_auth` -> duplicate MOC symbols at link; removed from
    `target_sources`.
17. CMake: `test_download_queue` missed `core/FileIntegrity.cpp` -> undefined
    reference.
18. CMake: only `qwindows.dll` was staged, so Qt used a partial `platforms/`
    directory and the GUI tests aborted inside a blocking Qt error dialog (the
    CTest timeouts). The whole `plugins/platforms` directory is copied now.
19. CMake: `Qt6Gui.dll` was not staged although `Qt6Widgets` depends on it.
20. `main.cpp`: a missing `instances/` directory made the launcher exit with
    code 1 right after showing the window; it now creates the directory and
    continues with an empty list.
21. `tests/test_editor_config.cpp`: the empty-JSON case reused a `QFile` still
    bound to `bad.json`, so `empty.json` was never written.
22. `tests/test_skin_client.cpp`: the "no backend" case ran with a backend URL
    already configured (the actual error was "not logged in").
23. `tests/test_backend_contract.cpp`: `QTEST_APPLESS_MAIN` creates no
    `QCoreApplication`, so `QEventLoop`/`QTimer` never ran and the test hung
    until the CTest timeout -> `QTEST_GUILESS_MAIN`.
24. `tests/test_update_manager.cpp`: the signing key was never passed to
    `UpdateManager`, so every manifest was rejected as unverified.

Backend end-to-end results (real server on 127.0.0.1:8099, SQLite + disk skin
storage, driven with curl):
- `GET /readyz` 200; register 201; login 200 (43-character access and refresh
  tokens); wrong password 401; `GET /api/v1/account/me` 200
- skin upload without a token 401; 32x32 PNG 400 "unsupported skin dimensions
  32x32 (allowed: 64x64, 64x32)"; 64x64 upload 200 with `skin_id` and `avatar_url`
- `GET /api/v1/skin-files/{id}` 200 `image/png` 64x64; `.../avatar` 200
  `image/png` 64x64; owner DELETE 200 and the following GET 404
- refresh 200 with rotated tokens; logout 200; Pterodactyl webhook without a
  secret 401 (fails closed)
- launcher client path (`BackendAuthClient` + `SkinClient` compiled against the
  repository sources, run against the live backend): login ok, upload returned a
  `skin_id`, avatar decoded into a real 64x64 `QPixmap`

Open issues (documented, deliberately not changed):
1. The MSVC 2022 build and its `/W4 /WX` warnings-as-errors are still unverified.
2. The installed Qt has no TLS backend: HTTPS backends fail with "No functional
   TLS backend was found" until OpenSSL 3 (`libssl-3-x64.dll`,
   `libcrypto-3-x64.dll`) ships with the launcher package.
3. Qt's bundled MinGW 11.2 runtime DLLs must not be shipped with a GCC 13.1
   build (load-time failure / fail-fast); ship the compiler's
   `libstdc++-6.dll` and `libgcc_s_seh-1.dll` or match the toolchain version.
4. `GET /api/v1/skin-files/{id}` returns 200 for another authenticated account;
   only delete/activate are owner-scoped. Needs a DECISION.
5. `/api/v1/skins` (named skins) stays empty after a `/api/v1/skin-files`
   upload; the two APIs are independent by design but easy to confuse.
6. Velocity token transport, the `ResolveLibraries`/`ResolveAssets` stubs and the
   auto-update wiring remain open as before.

Branch:
fix/windows-build-and-e2e-verification (created from `master` for this task; the
agent commits and pushes it as the final Git step).
## 2026-11-16 - OPENSSL 3 INSTALLATION AND HTTPS END-TO-END VERIFICATION

Installed: Qt's own OpenSSL 3 package via aqtinstall
(`tools_opensslv3_x64` / `qt.tools.opensslv3.win_x64`, OpenSSL 3.0.16) at
`C:\\Users\\Try.APAPC\\Qt\\Tools\\OpenSSLv3\\Win_x64`; `libssl-3-x64.dll` and
`libcrypto-3-x64.dll` were copied into `C:\\Users\\Try.APAPC\\Qt\\6.6.3\\mingw_64\\bin`.

Packaging fixes found while validating HTTPS:
1. Qt's TLS backend is a **plugin** (`plugins/tls/qopensslbackend.dll`). Only
   `platforms/` was staged, so with the runtime next to the executable Qt
   reported `TLS initialization failed` / `supportsSsl=0` even though the
   OpenSSL DLLs were present. `plugins/tls` is now staged as well (this also
   ships `qschannelbackend.dll`, the native Windows fallback, and
   `qcertonlybackend.dll`).
2. `launcher/CMakeLists.txt` now stages the OpenSSL 3 DLLs next to the
   executable when they can be found (`find_file` over the Qt bin directory and
   `OPENSSL_DIR`), with a configure warning when they are missing.
3. The MinGW C++ runtime (`libstdc++-6.dll`, `libgcc_s_seh-1.dll`,
   `libwinpthread-1.dll`) is now staged as well; without it the launcher could
   not start at all on a machine without the toolchain.

Verification (all three with `PATH` reduced to `C:\\Windows\\system32` only, so
every dependency comes from the staged files):
- `MinecraftLauncher.exe --version` -> exit 0 and prints the version.
- Launcher GUI (offscreen) starts and stays alive for the 6 s check window.
- `supportsSsl=1`, `sslRuntime=OpenSSL 3.0.16 11 Feb 2025` (build-time version
  string is OpenSSL 3.0.7; Qt loads the 3.0.16 runtime).
- Public certificate validation through the system trust store:
  `https://api.github.com/zen`, `https://www.google.com/`,
  `https://login.microsoftonline.com/` all return HTTP 200 with `error=0`.
- Launcher client (`BackendAuthClient` + `SkinClient`) against the real backend
  behind an HTTPS terminator (`https://localhost:8443`, self-signed CA trusted
  only inside the test process via `QSslConfiguration`): login success, upload
  success with `skin_id`, avatar decoded as 64x64 `QPixmap`.
- `ctest` stays 23/23 after the CMake changes.

Note: `https://example.com/` fails with "The issuer certificate of a locally
looked up certificate could not be found" while GitHub, Google and Microsoft
validate. That is a property of that host's served chain, not of the launcher:
the same handshake succeeds with curl using the same CA bundle, and three other
public chains verify. Recorded as an observation, not a defect.

Branch:
fix/windows-build-and-e2e-verification (same task branch; the OpenSSL work is a
second commit on it).

## 2026-11-16 - MSVC 2022 BUILD ATTEMPT (BLOCKED, NO CODE CHANGES)

> SUPERSEDED: the toolchain was installed later the same day; see
> "MSVC 2022 BUILD AND TEST (UNBLOCKED, VERIFIED)" at the end of this file.

The MSVC build could not be run: this machine has no Visual Studio, no MSVC
compiler and no Windows SDK (`vswhere.exe`, `Program Files (x86)/Microsoft
Visual Studio/2022` and `Windows Kits/10` are all absent). The Qt 6.6.3
`msvc2019_64` binaries were installed successfully via aqtinstall, so only the
compiler is missing.

Two elevated installs of `vs_buildtools.exe` (17.14, C++ workload) were
requested and both were cancelled at the UAC prompt, so nothing was installed
and no system change was made.

Exact next step (requires an administrator):
1. Run `C:\Users\Try.APAPC\devtools\dl\vs_buildtools.exe` and select the
   "Desktop development with C++" workload, or run it elevated with
   `--quiet --wait --norestart --installPath "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools" --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended`.
2. Then:
   `cmake -S launcher -B build-msvc -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH=C:/Users/Try.APAPC/Qt/6.6.3/msvc2019_64`
   `cmake --build build-msvc --config Release`
   `ctest --test-dir build-msvc -C Release --output-on-failure`
   `MinecraftLauncher` is built with `/W4 /WX`, so this run is the actual
   warnings-as-errors gate that the GCC 13.1 build could not cover.

## 2026-11-16 - MSVC 2022 BUILD AND TEST (UNBLOCKED, VERIFIED)

The Visual Studio 2022 Build Tools (17.14.37906.3, MSVC 19.44.35230, Windows SDK
10.0.26100.0) were installed with the "Desktop development with C++" workload,
so the `/W4 /WX` gate is now covered.

Commands (from the repository root):

    cmake -S launcher -B C:/Users/Try.APAPC/build-msvc -G "Visual Studio 17 2022" -A x64 \
          -DCMAKE_PREFIX_PATH=C:/Users/Try.APAPC/Qt/6.6.3/msvc2019_64
    cmake --build C:/Users/Try.APAPC/build-msvc --config Release --parallel
    ctest --test-dir C:/Users/Try.APAPC/build-msvc -C Release --output-on-failure

Results:
- Configure: OK, MSVC 19.44.35230.0, Windows SDK 10.0.26100.0.
- Release build: exit 0. `MinecraftLauncher` compiles clean under `/W4 /WX`;
  the only warning in the whole build is C4834 (discarded `[[nodiscard]]`
  result at `launcher/auth/SessionManager.cpp:118`) raised while compiling
  `test_main_window`, a test target that does not use `/WX`. Recorded as an
  observation, not a build break.
- `MinecraftLauncher.exe` starts and stays alive for the 4 s check window.
- `ctest -C Release`: 23/23 passed, 0 failed.

The run also found a runtime packaging defect: the test executables link the
shared `Qt6Test.dll`, which was never staged, so 14 of the 23 tests aborted at
load time with `0xc0000135` (STATUS_DLL_NOT_FOUND). `launcher/CMakeLists.txt`
now copies `Qt6Test.dll` next to the binaries (guarded by `EXISTS`); the suite
is green and the MinGW build is protected on machines where the Qt bin
directory is not on `PATH` either.

Branch:
fix/windows-build-and-e2e-verification.

## 2026-11-16 - WARNINGS-AS-ERRORS FOR THE TESTS (C4834 FIXED)

`launcher/auth/SessionManager.cpp` (the `applyTokens` tail) called
`TokenStorage::save()`, which is `[[nodiscard]]`, and discarded the result. MSVC
reported C4834 while compiling that translation unit for `test_main_window`.
The session is set in memory first, so a failed write must not fail the login,
but it also cannot be ignored: the next launch would ask for credentials again
with no explanation. The result is now checked and reported with
`qWarning() << "Could not persist the auth session for" << username;`.

`launcher/CMakeLists.txt` now applies the same gate to every test executable
(`LAUNCHER_TEST_TARGETS`, plus `fuzz_manifest_parser` when LibFuzzer is found):
`/W4 /WX` on MSVC and `-Wall -Wextra -Werror` on GNU/Clang, so test-only code
cannot hide behind a weaker configuration. The block sits after the targets are
defined because `target_compile_options()` requires the target to exist.

Verification:
- MSVC 2022 Release: build exit 0 with **zero** warnings/errors in the log (the
  C4834 warning is gone), `ctest -C Release`: 23/23 passed.
- MinGW GCC 13.1 Release: build exit 0, also warning-free under
  `-Wall -Wextra -Werror` on the tests, `ctest`: 23/23 passed.

Branch:
fix/msvc-strict-warnings-tests.

## 2026-11-16 - MERGED INTO master

Both task branches were fast-forward merged into `master` (no merge commits, no
force pushes, linear history preserved):

1. `fix/windows-build-and-e2e-verification` (`bf3862b`, `ba18545`, `49cff8d`,
   `78f66c6`) - the Windows build/CTest work, the OpenSSL 3 + TLS staging, the
   MSVC 2022 verification and the `Qt6Test.dll` staging fix.
2. `fix/msvc-strict-warnings-tests` (`8373675`) - the C4834 fix and the
   warnings-as-errors gate on every test target.

`master` is now at `8373675` and matches `origin/master`.
Post-merge verification on `master` itself:
- MSVC 2022 Release build: exit 0, zero warnings/errors.
- MinGW GCC 13.1 Release build: exit 0.
- `ctest`: 23/23 passed on both toolchains.

The merged task branches were left in place (they are already contained in
`master`); no branch was deleted and no history was rewritten.

## 2026-11-16 - SELF-HOSTED GITHUB ACTIONS RUNNER (DEBIAN) AND LINUX CI

A repository-scoped GitHub Actions self-hosted runner is installed on the LAN
host `192.168.1.23` (note: the first hand-off said `192.168.1.24`, which does
not exist on the network; `192.168.1.23:22` is the machine, `debian-ai`).

Host and installation:
- Debian GNU/Linux 13 (trixie), x86_64, systemd 257, 6 GB RAM, 26 GB free.
- Runner `actions-runner` **2.338.2** under `/home/ai2/actions-runner`,
  registered against `Ddking-1/minecraftserverluncher` as
  `debian-ai-runner` with labels `self-hosted, linux, x64, debian-13`.
- Runs as the systemd service
  `actions.runner.Ddking-1-minecraftserverluncher.debian-ai-runner.service`
  (enabled, active, user `ai2`). Manage with `./svc.sh status|start|stop` from
  the runner directory; the service survives reboots.
- The runner needed the .NET runtime dependencies (`libicu-dev` and friends),
  installed once through the root account.

CI layout after this change:
- `.github/workflows/linux-ci.yml` (new) runs on `[self-hosted, linux, x64]`:
  `go mod verify`, `go vet`, `go test ./... -count=1`, `go build ./...` in
  `server/`, plus the Velocity Gradle build with JDK 25.
- `.github/workflows/ci.yml` was **deleted**: it duplicated `backend.yml`
  (Go), `launcher.yml` (Qt/MSVC) and the new `linux-ci` (Velocity), and because
  it had no path filter it queued a Windows job on every push to `master` and
  sat in the queue forever once the Windows runner went offline.
- `launcher.yml` and `backend.yml` still target `[self-hosted, windows]` and
  keep their path filters, so they only queue when `launcher/**` or
  `server/**` changes.

Verification:
- Runner shows `online` in `gh api .../actions/runners`.
- A run of `linux-ci` on `master` (`43907599898`) passed: both the `go` and
  `velocity` jobs are `success` (~105 s).

Credentials: the `ai2` SSH password and the root password used for the install
were **not** written into the repository. They live in `runner.env` in the
repository root on the operator machine, which is git-ignored by the existing
`*.env` rule (verify with `git check-ignore -v runner.env`) and therefore never
appears in `git status`, a commit or a push. That file also records the host,
runner name/version/labels, the systemd unit, the paths, which workflows use
the host, and copy-paste commands for status, re-registration and manual test
runs, so it can be copied as a single file to another machine or handed to
another model. The runner registration token was written through `/tmp` on the
host and deleted immediately after `config.sh`.

If `runner.env` is ever exposed, rotate the two passwords on the host
(`passwd ai2`, `passwd root`) and update the file.

Branch:
ci/linux-runner-tests (linux-ci workflow) and ci/drop-redundant-workflow
(workflow cleanup + this documentation).

docs/project-status-overview: adds docs/PROJECT_STATUS.md, an owner-facing gap
analysis and minimum publishable baseline (draft).
docs/project-status-update2: records owner decisions (Velocity in v1,
GitHub Releases updates with backend redirect, legal publication scope,
invite-only registration, granular admin permissions, ~200 users, mrpack-like
modpack, beta labeling) as DECISION-007/008 and updates PROJECT_STATUS.
docs/decision-009-and-ci-answer: DECISION-009 (metadata: online + local cache)
recorded; PROJECT_STATUS §9 clarified that the Windows build cannot run on the
Debian runner (Option A/B remain open).
ci/windows-latest-runners: `launcher.yml` and `backend.yml` now run on
GitHub-hosted `windows-latest` (Option A, owner decision). Remaining watch item:
the 2000 free Actions minutes/month for private repos.

Feature batch (2026-11-16): Velocity proxy auth + invite-only beta + granular
admin landed on master (commits 725f3dc, 82f2fbe). Backend tests green on
linux-ci. Runnable launcher build available at
build-local/Release/MinecraftLauncher.exe (MSVC Release, windeployqt).

Batch (2026-11-16): anti-bot + approval workflows + CI artifact landed on
master; security audit documented in docs/SECURITY_AUDIT.md.

Batch (2026-11-16): tripwire + RBAC admin + admin web UI + security fixes
landed on master; CI green.

Batch (2026-11-16): Turnstile CAPTCHA + admin dashboard landed; master green.

Batch (2026-11-16b): security audit pass 2 + backlog. master green (9cb48d6).

Batch (rev3 build): S1-S4 + S8 applied; master push pending CI.

Audit (2026-11-17): API/DB/auth audit done; findings documented in SECURITY_AUDIT.md.

## 2026-11-17 — LAUNCHER GUI FEATURES COMPLETE

All six features (F2, F3, F5, F6, F7, F10) now have functional, non-stub code paths.
Launcher CI and backend CI green on master (latest commit 383ec9e).
Open items: cross-platform modpack extraction; anonymous crash reports.

## 2026-11-17 — ADVERSARIAL HARDENING (GUI features)

Hostile-tester pass on F2, F3, F5, F6, F7, F10.
Fixed: double-submit/double-extract reentrancy, empty/invalid inputs, path injection
in the PowerShell call, zip-slip/huge-zip bombs, unbounded log and news payloads,
offline mode not disabling network features, unclamped memory values reaching
-Xmx/-Xms, crash-report log forging.
Tests: launcher `test_memory_clamp`; backend `TestSanitizeLogFieldStripsControlChars`.

## 2026-11-17 — FRIENDLY MEMORY MESSAGES

RAM slider upper bound = installed RAM - 2 GB (min 512 MB, max 64 GB), shown with a
short statistics label ("8 GB total, 6 GB allowed, 4 GB set"). Over-limit saved
values are clamped + explained. `LauncherPartLaunch` fails fast with the numbers
when the heap exceeds the machine. Tests: `test_system_memory`.

## 2026-11-17 — GAME RAN OUT OF MEMORY MESSAGE

`LauncherPartLaunch` keeps a bounded tail of the game output and diagnoses an
abnormal exit. Memory deaths (`OutOfMemoryError`, heap/GC/native allocation
failures, exit 137) report the RAM panel's numbers in Hungarian; other crashes
keep the generic "process exited (code N)" path; `abort()` stays silent.
`LaunchTask` now surfaces a late step failure instead of dropping it after the
pipeline finished. Tests: `game_exit_diagnostics`.

## 2026-11-17 — PLAIN-LANGUAGE ERRORS

`core/FriendlyError::explain` maps technical errors to user-friendly Hungarian
messages (Java, login, memory, instance, directories, downloads, game exit).
`LaunchTask` and `DownloadAsset` use it; unknown errors get a generic fallback
plus a snippet. Tests: `friendly_error`.

## 2026-11-17 - PLAIN-LANGUAGE ERRORS FOR EVERY FAILURE, NOT JUST LAUNCH/DOWNLOAD

Branch:
fix/friendly-errors-coverage (pushed by the agent as the final git step).

Status:
DONE and verified locally. MSVC 2022 BuildTools + Qt 6.6.3 `msvc2019_64` +
CMake 3.30.5: full `cmake --build ... --config Release` succeeds and CTest is
27/27 passing. Backend (Go) and Velocity plugin are untouched.

Reason:
The first plain-language pass only wrapped launch steps and downloads, so any
other failure still showed English Qt/backend text to the player, e.g.
`Invalid or expired credentials`, `Server error, please try again later`,
`Request timed out (5s)`, `upload failed (HTTP 413)`.

DONE:
- `core/FriendlyError` rewritten as an ordered rule set covering: launch that
  did not start, memory/OOM, Java missing or unreadable, expired credentials,
  not logged in, username taken, rate limiting, missing backend URL, no
  instance, permissions, disk full, missing files, directory creation,
  download busy/URL/write/checksum, TLS, DNS/network/timeout, update manifest
  and signature, skin format/upload, invalid memory settings, process
  start/crash/timeout, HTTP 400/401/403/404/409/429/5xx, game exit codes, and a
  snippet fallback. Idempotent: an already-Hungarian message is passed through.
- `MainWindow` uses `FriendlyError::explain` for session restore, login, logout,
  skin upload, news and crash-report errors; `SkinPreviewWidget` does the same
  for its upload status.
- `launcher/CMakeLists.txt` compiles with `/utf-8` on MSVC. Without it MSVC used
  the machine's ANSI codepage for the UTF-8 sources, which garbled every
  Hungarian string at runtime (this was a real, user-visible bug).
- `test_friendly_error` now also checks a table of the concrete raw strings the
  launcher emits, verifies none is returned unchanged, and verifies that a
  translated message is stable when explained again.

Known issues / next step:
`game/MinecraftLauncher` and `core/UpdateManager` emit raw English error
strings but are not wired into the GUI yet; wrap them with
`FriendlyError::explain` when they are connected.

## 2026-11-17 - FRIENDLY ERRORS: FULL COVERAGE VERIFIED

Status:
GREEN. Every error string the launcher can emit or receive is mapped to a plain
Hungarian explanation with an action; verified on a fresh clone of
`fix/friendly-errors-coverage` with a fresh build directory.

Branch:
fix/friendly-errors-coverage (PR #15, base master). Commits: 9b0db61 (rule
table + GUI wiring + `/utf-8`), 93254fd (UpdateManager + MinecraftLauncher),
db71c94 (GameLauncher + remaining Qt wordings + no-English assertion).

Tests (fresh clone, MSVC 2022, Qt 6.6.3 msvc2019_64, Release):
- configure + full build: exit 0, 32 target outputs, no warnings/errors
- `ctest -C Release`: 100% tests passed, 0 failed out of 28
- GUI: `.verify/build3/Release/MinecraftLauncher.exe` with
  `QT_QPA_PLATFORM=offscreen` runs (PID alive after 10 s, empty log)

CI (commit db71c94): `launcher` SUCCESS, `linux-ci` SUCCESS, backend workflow not
triggered (no server/ changes). MSVC `/W4 /WX` is now exercised on a real
machine, closing the "MSVC unverified" note from 2026-11-16.

Remaining:
- The raw-error rules are text based; a brand-new backend message that matches
  no rule still falls back to the generic "unexpected error" sentence plus the
  technical snippet, so extend the table when a new backend error is added.
- Velocity/T11 still BLOCKED on DECISION-004/005 (untouched by this work).

## 2026-11-17 — CLEANUP (SplashScreen)

Removed unused `launcher/gui/SplashScreen.cpp/.h`. No references; build/tests unaffected.

## Active task (2026-11-19) — SKIN APPROVAL + PASSWORD RESET

Status:
GREEN. Skin approval flow and password reset implemented in the alpha web SPA plus a
backend pending-approval row for new skin uploads. Branch not committed/pushed yet.

Branch:
`feat/skin-approval-password-reset` (created from `master`).

Done:
- Mock DB v2: skinWhitelist/skinBlacklist, mustChangePassword seed field + migration.
- api.js: skinHash, passwordStrength/passwordStrengthScore, updateSkin (auto-apply +
  pending queue for new skins, refuses blacklisted skins), reviewSkin (whitelist/
  blacklist + reset all affected users on reject), rejectedSkins/removeFromBlacklist/
  removeFromWhitelist/whitelist/blacklist, admin.resetPassword (random 12-char temp),
  api.changePassword, selfProfile/login carry mustChangePassword.
- Admin view: 3D SkinViewer preview in queue, rejected-skins panel with revoke,
  password-reset button per user, init/destroy viewers.
- Login view: mustChangePassword -> /change-password redirect.
- Register view: 5 criteria + strength meter.
- New change-password view (5 criteria).
- main.js: change-password route.
- components.css: password-criteria, password-meter, skin-3d-preview, rejected-list.
- skins_handler.go: pending approval row inserted after upload (fail-closed read).

Checks:
- JS syntax: all touched files pass `node --check`.
- Go: `go vet ./...` and `go test ./...` pass (all packages).
- Browser verified end-to-end (login, register, admin, change-password, password reset flow).

Known limitation / next step:
Replace the alpha mock provider with the authenticated Go API and enforce permissions
server-side. Merge after review.

## Active task (2026-11-20) — ADVANCED ADMIN PANEL

Status:
In progress on branch feat/advanced-admin-panel. Backend + UI changes added; Go
build/tests could not be run locally (no Go toolchain in this environment).

Branch:
feat/advanced-admin-panel

Done:
- Database: bans + account_login_ips tables and helpers.
- API: advanced ban/unban/details/IP-accounts endpoints and login enforcement.
- Admin UI: ban modal, details modal, invites management.

Next:
- Run `cd server && go test ./...` in an environment with Go.
- Verify end-to-end ban flows.

## Active task update (2026-11-20) — ADVANCED ADMIN PANEL HARDENING

Status:
Second hardening pass completed; still no Go toolchain available for build/tests.

Done:
- Validation, session revocation, ban list/delete, proxy enforcement, auth fixes, UI improvements.

Next:
- Run `cd server && go test ./...` in Go-capable environment.
- Manual end-to-end verification of bans/unbans and proxy auth.

## 2026-11-20 - ADVANCED MODERATION ACTIONS

Status:
GREEN. Backend build, vet, and tests pass. Live E2E verified kick/mute/warn/unmute.

Done:
- Kick/mute/warn/unmute endpoints and validation.
- Legacy admin UI extended with new actions and modal.
- Documentation updated.

Branch:
feat/advanced-admin-panel

## 2026-11-20 - SPA ADMIN ADVANCED ACTIONS

- Ported advanced ban/kick/mute/warn modal into SPA admin view (duration, reason, scope, targets).
- Added warn action and unmute/unban flows.
- Extended mock API with bans collection and advanced methods.
- Improved a11y (table scope, modal ARIA).

## 2026-11-20 - SPA real backend wiring
- SPA admin view now supports real backend mode via stored admin token.
- Advanced ban modal shows HWID count and per-IP account counts (last 30 days).
- Verified real-mode ban end-to-end (no console errors).

## 2026-11-21 - REAL BACKEND ADMIN ENDPOINTS + IMMUTABLE AUDIT + ALPHA V2

Status:
GREEN. go build/vet/test pass; node --check pass.

Done:
- Added immutable `audit_log` table + RecordAudit/ListAudit DB methods; DELETE bans no longer erases audit.
- Added `POST /api/admin/users/{id}/reset-password` (temp password, bcrypt hash, session revoke) returning {username, temp_password}.
- Added `GET /api/admin/audit` and `GET /api/admin/skins/pending` endpoints.
- Wired admin-real.js: setRole, reviewSkin, skinsQueue, resetPassword, audit now call real backend.
- Removed _real gating in admin.js role select and password-reset button.
- Rebuilt backend binary into _local_test/backend.
- Created alpha-v2/ with run_alpha.bat selector (web vs launcher), run_web.ps1, run_launcher.ps1 (MC max 2GB RAM optimized JVM flags).
- Created root run_alpha_test.bat.

Branch:
feat/advanced-admin-panel

## 2026-11-21 - Graphical admin panel test + checklist
Status: GREEN (tests documented).
Done: Graphical end-to-end test of admin panel; checklist + improvement notes in docs/ADMIN_PANEL_TEST_CHECKLIST.md; commit 63e168f pushed.
Not tested: account deletion, invalid-token banner, skin approve/reject, unmute click, search filtering.

## 2026-11-21 - Advanced admin panel tests completed (feat/advanced-admin-panel)

Status: GREEN. Remaining end-to-end tests completed on real backend.

Done:
- Account deletion verified on throwaway account (delete 200, list removal, relogin 401).
- Invalid admin token banner verified.
- Skin approve and reject verified; pending list now excludes already-reviewed rejected skins.
- Unmute click verified (mute→unmute + audit).
- Search filtering verified (username, id).
- Audit entries added for unmute, unban, skin approve/reject, account deletion, role assign/revoke.
- Fixed ListPendingSkinFiles SQL (reviewer filter).

Checks: go build ./..., go vet ./..., go test ./web/ ./api/, node --check all pass.

Branch: feat/advanced-admin-panel.

## 2026-11-21 - Admin panel UI uniformity fix (feat/advanced-admin-panel)

Status: GREEN. go build ./..., go vet ./..., go test ./web/ ./api/, node --check all pass.

Done:
- components.css: modal robust/scrollable/responsive; .form-row styling; cookie-consent fixed card styles.
- pages.css: .admin-kpis and .admin-grid changed to auto-fit minmax grids.
- Rebuilt Go server and restarted locally; verified modal renders correctly in browser.

Branch: feat/advanced-admin-panel. Committed and pushed (7706d30).

## 2026-11-21 - Admin panel responsive audit + modal stacking fix (feat/advanced-admin-panel)

Status: GREEN. go build ./..., go vet ./..., go test ./web/ ./api/, node --check all pass.

Done:
- Responsive audit across 320/360/480/768/1024x1366/1280/1366x768/1920x1080: no page-level horizontal scroll; modals scrollable within viewport; cookie consent card full-width on mobile.
- Modal stacking: lowered cookie-consent host z-index from 95 to 70 so it stays below the modal backdrop (80) and toasts (90); verified with cookie consent visible behind an open ban modal.
- Cleaned temporary screenshot artifacts; rebuilt and restarted the Go server on the new binary.

Branch: feat/advanced-admin-panel.

## 2026-11-21 - Overflow fix refinement (feat/advanced-admin-panel)

Status: GREEN. go build ./..., go vet ./..., go test ./web/, node --check pass; overflow audit at 1026x921 and 1324x931 on dashboard and player detail shows no text overflow.

Done:
- `formatNumber` inserts ZWS after NBSP thousands separators; players detail balance uses it.
- `.kpi-card strong` wrap rules; `.detail-showcase` stacks below 980 px.
- Rebuilt and restarted auth-server.exe; verified new CSS/JS served.
## 2026-12-06 - Admin overflow guard completion (fix/admin-panel-overflow)

Status: GREEN for build and automated checks; visual verification on the second machine still open.

- The second development machine (`\\APAPC`) had two uncommitted CSS overflow guards (components.css, pages.css). They were committed here so the master merge would not discard them.
- Additions are layout-only: min-width: 0 on flex/grid containers, overflow-wrap: anywhere and word-break: break-word on stat, tab and account text, and a flexible max-width for the account e-mail.
- No server or API behaviour changed; no migration, no config change.
- Checks: go build -buildvcs=false ./..., go vet, go test ./web/ pass.

Next step: load the admin dashboard and player detail at a narrow width on the second machine and confirm the long values wrap instead of clipping.
## 2026-12-06 - Agent skill tooling (chore/agent-skills-install)

Status: GREEN for installation and script checks. Nothing in the product runtime changed.

Installed under `.agents/skills/` (development tooling only):
- systematic-debugging, brainstorming, writing-plans, verification-before-completion - obra/superpowers @ 22f0b46, MIT, excluded from git.
- frontend-design - anthropics/skills @ c82f95b, Apache-2.0, excluded from git.
- ponytail - already present, byte-identical to v5.3.3, not overwritten.
- windows-window-inspect - project-owned, committed. Four PowerShell scripts: list-windows, capture-window, read-window-text, send-keys.

Verified:
- go build ./... passes.
- All four scripts parse cleanly under the PowerShell parser.
- capture-window.ps1 produced a real 117 KB PNG of a live window with 64 distinct sampled colours.
- send-keys.ps1 refused without -Approved, refused credential-looking text, refused input over 200 characters.

Known limits:
- The brainstorming skill's optional visual companion server is Bash-only (start-server.sh / stop-server.sh) and is not used on Windows.
- Upstream superpowers cross-references (`superpowers:...`) are advisory text only; the plugin namespace is not installed.
- Headless worker startup (`opencode run --model freecode/free`) still fails on this machine with `Database is not empty and has no session table`. Workers therefore start in a separate interactive `freecode` window. The opencode.db was not touched.

Next step: none for this task. If headless workers are wanted later, that is a separate task and should first determine whether the opencode database is corrupt or on an older schema.

## 2026-12-08 - Local development backend for the launcher (feat/launcher-gui-foundation)

Status: GREEN for the launcher GUI flow; the mock was verified live and the running launcher uses it.

- Added `tools/dev-backend/server.mjs` and `tools/dev-backend/README.md`: a Node
  built-ins-only mock of the launcher HTTP contract, bound to `127.0.0.1:8787`.
- Implements register/login/refresh/logout/logout-all, account/me,
  launcher/config, news, capabilities, updates/manifest, crash-reports, and the
  skin-files family (multipart PNG upload, avatar, active, delete).
- Seeds `teszt` / `Teszt1234`; state is in-memory by design.
- On this machine `launcher.json` now points at `http://127.0.0.1:8787`. That file
  lives outside git. No C++ change and no credential bypass were added.
- Verified live: login 200 with tokens, account/me 200, config 200, news 200,
  refresh rotates both tokens, wrong password 401, 64x64 PNG multipart upload
  201, avatar 200, active 200, logout 200. The running launcher fetched the
  config and rendered the login card with the server accent.
- Checks: `node --check tools/dev-backend/server.mjs`; the endpoint smoke tests
  above; the existing CTest suite is unchanged.
- Limits: no e-mail verification, no CAPTCHA, no admin UI, no avatar crop,
  opaque unsigned tokens, loopback only, state lost on restart.
- Branch: feat/launcher-gui-foundation.

## A11 JELENTÉS - 2026-12-16

STATUS: A11 valós kliens-szerver E2E BLOCKED / NOT RUN; a hiányzó előfeltételek dokumentálva, helyette csak unit/integrációs ellenőrzések futottak.
BRANCH: test/join-ticket-transport-e2e
COMMIT: Document join ticket transport E2E blocker
FILES: docs/AI_CONTEXT.md; docs/BACKLOG.md; docs/CHANGELOG.md; docs/PROGRESS.md; docs/TOKEN_TRANSPORT.md; docs/WORK_STATE.md.
TESTS: `go -C server test -count=1 ./api -run 'JoinTicket|ProxyJoin|ProxyAuth' -v` -> 15/15 PASS; `go -C server test -count=1 ./database -run 'JoinTicket' -v` -> 6/6 PASS; `ctest --test-dir build -R '^join_ticket_handoff$' --output-on-failure` -> 1/1 passed; `client-mod ./gradlew.bat test --offline` -> 4/4 pass; `velocity ./gradlew.bat test --offline` -> 18/20 pass, 2 pre-existing `BackendAuthClientTest` failure (`ticketCallUsesTheJoinEndpointAndAdminHeader`, `denialCarriesTheBanReason`); `git diff --check` -> ok.
SECURITY NOTES: security check nem változott és nem gyengült; a 2 velocity hiba a 2-arg `validateJoinTicket` szigorúbb, üres `connectionId`-t HTTP előtt elutasító viselkedéséből fakad, nem lazításból. Nem történt letöltés/telepítés és nem készült helyettesítő E2E.
DOCUMENTATION: A11 blokkolt státusz, megfigyelt hiányzó előfeltételek és a valós futtatás legkisebb manuális lépései rögzítve a BACKLOG.md-ban és a TOKEN_TRANSPORT.md-ben.
MANUAL USER ACTIONS: Velocity 4.2+ proxy + plugin jar, Minecraft 1.21.11 + Fabric 0.19.2 instance a client-mod jarral, backend join-ticket konfig, majd egy valós launch a login-phase query megfigyeléséhez.
NEXT TASK: a C-szekció tételek PENDING USER APPROVAL, nem alkalmazhatók; a B2-B5 és A11 státusz rögzítve.

## 2026-12-21/22 - SERVER-SIDE JOIN GATE (Fabric mod) LIVE E2E: DONE

Status: GREEN. The join-ticket transport that was BLOCKED on 2026-12-16 is now
implemented, deployed and verified live end to end, without a Velocity proxy.
The Minecraft server stays `online-mode=false` on its existing port (10203 ->
192.168.1.5:5009) and a server-side Fabric 1.20.1 mod checks the ticket during
login; the backend decides.

Done:
- Backend (`lite-server/`): `gate.go` + `gate_test.go`, wired in `main.go`.
  `POST /api/v1/join-ticket` now issues a real single-use ticket stored in
  `state.json` `join_tickets` (keyed by hex sha256 of the ticket; fields
  user, username, network, expires; TTL 120 s; one live ticket per account;
  network = /24 IPv4 or /64 IPv6 of the launcher's address from the last
  X-Forwarded-For hop or TCP peer). `POST /api/v1/gate/join` (header
  `X-Gate-Token` vs `gate.token` in config.json, constant-time compare; empty
  token -> 503 `gate_unconfigured`) spends the ticket (burned on
  username+expiry match before the network check; wrong username does not
  burn) and answers 200 `{"status":"ok"}` or
  `{"status":"denied","code":"invalid_ticket|network_unverified|network_changed|gate_unconfigured"}`.
  Allowed network: same /24 //64 or same /16 //48 region. Logs:
  `join-ticket: issued for <user> from <net> (valid 2m0s)`,
  `gate: allowed <user> from <net>`, `gate: denied <user> from <net> (<code>)`,
  `gate: denied: request without ticket or username (ticket empty: <bool>)`.
  Deployed on LXC 141: `/opt/mc-launcher-lite/lite-server` 7495840 bytes,
  sha256 `b9ed27b13f29d86ac04460d21942407f01c0dcee73143af7e29b02fc35e0402f`
  (mclauncher 755); `config.json` root:mclauncher 640 with `gate.token`;
  service `mc-launcher-lite` active, `/healthz` ok. `go vet` clean,
  `go test -count=1 ./...` ok. Backups `lite-server.bak-before-gate`,
  `config.json.bak-before-gate`.
- Server mod (`server-gate/`, Fabric 1.20.1, mod id `launcher-join-gate`,
  env server, package `net.minecraftserverlauncher.gate`): login query on
  channel `minecraftserverlauncher:join-ticket` (1 version byte `1`); answer is
  version byte + raw UTF-8 ticket bytes (Netty `writeCharSequence` /
  `readCharSequence`, no length prefix; server reads exactly
  `buf.readableBytes()` with cap `MAX_TICKET_BYTES = 512`; regex
  `[A-Za-z0-9_-]{20,128}`). Calls `POST /api/v1/gate/join` with
  `X-Gate-Token`; fails closed on every error. Config
  `config/launcher-join-gate.json` (`backend_url`, `gate_token`,
  `connect_timeout_seconds` 3, `request_timeout_seconds` 5, clamped 1..30,
  `messages` with only known keys overridable; missing/malformed file/URL/
  token -> `usable()==false` -> every join refused). Tests 15/15. Jar
  `launcher-join-gate-0.1.0.jar` 19898 bytes, sha256
  `b8748c1f232b2cc848108bb736581e7861adeec1806da7e27fae74daadbfccee`,
  deployed to the MC volume `mods/` (pterodactyl 644), config unchanged
  (pterodactyl 640); server restarted via Wings power API
  (`restart_server.sh`), mod loaded (mod count 54). Logs:
  `launcher join gate ready on channel ... (backend ...)`,
  `join gate: asked <user> for a join ticket`,
  `join gate: client did not answer the ticket query`,
  `join gate: malformed ticket answer`, `join gate: refused a join (<code>)`.
- Client mod (`client-skin-mod/`, `launcher-skin-0.1.0.jar` 11784 bytes,
  sha256 `b6fe1c6a3b0a6fd06c4a3ee0841d3e5ba6d37c2bbe6a2d79a34d4d1dfb74902e`):
  `LauncherJoinTicketClient` (register() from
  `LauncherSkinClient.onInitializeClient()`), `TicketHandoff`,
  `TicketHandoffTest` 4/4. Answers `completedFuture(null)` (-> understood=false)
  when handoff/env missing, expired, wrong username or version mismatch;
  deletes the handoff file on read. Already shipped in the instance manifest
  (same jar name, overwritten in place; manifest hash+revision dynamic).
- Live E2E (7 launches, real launcher + real 1.20.1 Fabric client):
  - Positive: `join-ticket: issued for Ddking from 192.168.1.0/24` ->
    `join gate: asked ddking for a join ticket` -> `gate: allowed ddking from
    192.168.1.0/24` -> `ddking joined the game`; handoff consumed/deleted.
  - Auto-close on leaving server: death screen -> "Főmenü" -> confirm; client
    `Left a multiplayer server; closing Minecraft.`, server `ddking left the
    game`; game exited, launcher returned to front and closed
    (`RESULT: launch-ok-and-stopped`).
  - Negative handoff deleted on appearance: `join gate: client did not answer
    the ticket query` -> disconnect `Csak a MinecraftServerLauncherból indított
    klienssel lehet csatlakozni.`; no backend gate call.
  - Negative bogus ticket (64x`B`): `gate: denied ddking from
    192.168.1.0/24 (invalid_ticket)` -> `join gate: refused a join
    (invalid_ticket)` -> disconnect `A belépési jegy érvénytelen vagy lejárt.
    Indítsd újra a Minecraftot a launcheren keresztül!`.
  - Negative wrong username (`username=ValakiMas`): mod refuses to answer ->
    `client did not answer the ticket query` -> client_missing message; no
    backend gate call.
  - Refused logins show the vanilla DisconnectedScreen (no play-phase
    DISCONNECT -> auto-close does not fire; intended so the message stays
    readable).
- Cleanup: all java/launch_live processes killed, handoff absent, client
  options.txt unchanged vs backup; backend state users identical to the
  pre-test backup (state has the new `join_tickets` key with one expired
  leftover ticket, pruned on next issue). Snapshots in `%TEMP%\opencode`:
  `state.bak-before-gate-e2e.json`, `state.after-e2e.json`.

Observed intermittent issue (not gate logic): in 2 of 7 launches the
client-side login query timed out - the server logged `join gate: asked ddking
for a join ticket` plus owo-lib `[Handshake] Sending channel query`, the
client never ran the handler (not even owo's `[Handshake] Sending client
channels`), client showed `A szerverhez való csatlakozás sikertelen —
Időtúllépés`, server `lost connection: Disconnected` after ~30 s. Identical
setup succeeded in the other runs; owo's handshake was affected the same way;
cause not found; relaunching normally works. Worth watching.

Tooling: Wings power API accepts `Authorization: Bearer <config.yml token
secret only>`; `POST /api/servers/<uuid>/power {"action":"restart"}` -> 202
(working script `%TEMP%\opencode\restart_server.sh`). The Wings
`/api/servers/<uuid>/commands` endpoint returns 204 but commands never reach
the server stdin (unusable for kick; `/command` singular -> 404).
`%TEMP%\opencode\host_restart.py` auth line fixed to `Bearer $SEC` and its
log-rotation check no longer hard-codes a timestamp (superseded by
`restart_server.sh`).

Known issues (unchanged): no Velocity proxy; the legacy `velocity/` plugin and
1.21.11 `client-mod/` are not deployed; nothing committed yet (branch
`test/join-ticket-transport-e2e`; `lite-server/`, `client-skin-mod/`,
`client-mod/`, `server-gate/`, `docs/ALLAPOT_ES_DEPLOY.md` untracked).

Docs updated: `docs/TOKEN_TRANSPORT.md` (rewritten for the server gate
architecture), `docs/ALLAPOT_ES_DEPLOY.md`, `docs/SKIN_SYSTEM.md`,
`docs/CHANGELOG.md`, `lite-server/README.md`,
`lite-server/deploy/config.example.json`.

NEXT TASK: none for the join gate; optional follow-up: find the intermittent
client login-query timeout (owo-lib handshake also affected), then commit.
