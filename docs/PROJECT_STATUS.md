# PROJECT STATUS — Verified Gap Analysis

> ⚠️ **Disclaimer:** The code in this repository is heavily generated and maintained by AI assistants. As such, there is no guarantee of continuous updates, bug fixes, or long-term maintenance. Use at your own risk.

- **Date:** 2026-12-06 (rewritten; supersedes the 2026-11-16 draft)
- **Branch:** `master`
- **Status:** Verified against the tree and the checks below, not against older docs.
- **Purpose:** One readable picture of what works, what does not, and what a
  minimum publishable baseline needs. Every "works" claim here was executed on
  2026-12-06; anything unverified is marked as such.

**Why this file was rewritten:** the 2026-11-16 version described a repository
that no longer exists. It claimed there was no admin SPA, no forgot-password
flow, no admin user management, no registration page, and that library/asset
resolution were stubs. All of those are false in the current tree. A status
document that understates the product is as harmful as one that overstates it,
because it sends the next person to build what is already there. The concrete
corrections are listed in §9.

---

## 1. What works and was verified (2026-12-06)

### Backend (Go + SQLite, `server/`) — VERIFIED

Measured on `master`: `go build -buildvcs=false ./...` exit 0, `go vet ./...`
exit 0, `go test -count=1 ./...` reports **all 10 test packages `ok`**. 177
`Test*` functions plus fuzz targets.

- Auth: register, login, refresh, logout, logout-all, password change, session
  list/revoke, forgot-password and reset (`POST /api/v1/auth/forgot`,
  `POST /api/v1/auth/reset` in `server/api/router.go`).
- Admin API: 30+ routes under `/api/admin/*` (`server/api/router.go:193-225`) —
  user list/delete, roles, per-user permissions, approvals, password reset,
  HWID and account bans, kick/mute/warn, IP-account lookup, audit log, invites,
  pending/rejected skins, tripwires, `/api/server/start`.
- Skins: multipart upload, fetch, avatar, owner-scoped delete/activate, disk
  persistence, dimension and magic-byte validation.
- Security: bcrypt, opaque hashed tokens, expiry/revocation, device identity,
  HWID bans, per-IP rate limiting with idle-visitor cleanup, security headers
  (CSP, X-Frame-Options, X-Content-Type-Options in `server/api/middleware.go`),
  HMAC-verified Pterodactyl webhook that fails closed, panic recovery.
- Case-insensitive identity: registration refuses a case-variant duplicate and
  the proxy denies ambiguous names (merged 2026-12-06, see §7).
- Config: env-driven, `server/.env.example` documents every variable.

### Web frontend (`server/web/static/`) — VERIFIED present and served

- A vanilla ES-module SPA, 38 files, embedded in the Go binary with
  `//go:embed` (`server/web/web.go`). No build step.
- Routes served as app entry points: `/login`, `/register`, `/dashboard`,
  `/players`, `/admin` (`appRoutes` in `web.go`); legacy `.html` URLs 301 to the
  SPA routes.
- Views: `login.js`, `register.js`, `dashboard.js`, `players.js`, `admin.js`
  (41 KB), `change-password.js`, `not-found.js`; core: router, permissions,
  theme, toast, modal, storage, icons, analytics, cookie consent.
- `server/web` has Go tests and they pass (`web_test.go`).

### Launcher (C++ / Qt6, `launcher/`) — BUILDS GREEN, partially wired

Measured: `ctest --test-dir build-sync -N` lists **31 tests**; the baseline run
on `master` is 31/31. Build: Qt 6.6.3 + MinGW, Ninja, `build-sync`.

- 520 `.cpp`/`.h` files. A real launch pipeline exists:
  `MinecraftInstance::createLaunchTask()` composes `ClaimAuthSession` →
  `ResolveLibraries` → `ResolveAssets` → `ExtractNatives` → `VerifyJava` →
  `LauncherPartLaunch` (`launcher/minecraft/MinecraftInstance.cpp:139`), driven
  by `LaunchTask` (`launcher/launch/LaunchTask.cpp`).
- `ResolveLibraries` and `ResolveAssets` are **not stubs**: both download over
  `QNetworkAccessManager` and verify SHA-1 (`launcher/launch/steps/`).
- Auth: backend client, DPAPI token storage, session manager, HTTPS-only remote
  policy (localhost HTTP allowed).
- GUI: `MainWindow` (789 lines) with backend URL save, login/logout, status line,
  session restore, news, crash report dialog, modpack import; `LoginDialog`,
  `SkinPreviewWidget` (in `launcher/ui/`), `SkinUploadWidget`,
  `EditorSettingsWidget`, `CrashReportDialog`.
- Update system: manifest parser, checker, HMAC-verified `UpdateManager`, all
  unit-tested.

### Velocity plugin (`velocity/`) — BUILDS GREEN, TESTED

Measured on `master`: `./gradlew clean build` (JDK 25) → `BUILD SUCCESSFUL`,
11/11 JUnit 5 cases pass in `JoinAuthorizationTest`.

- Join-time authorization against the backend (`POST /api/v1/proxy/auth`),
  `ServerPreConnectEvent` guard, skin injection, plugin config.
- Authorization state is bound to the live connection, revoked on
  `DisconnectEvent`, capped at 4096 with a fail-closed refusal (merged
  2026-12-06, §7).

### CI — PARTIAL, honestly stated

- `linux-ci.yml`: self-hosted Linux runner, Go suite + Velocity build.
- `backend.yml`: `runs-on: windows-latest` (GitHub-hosted).
- `launcher.yml`: `runs-on: windows-latest` (GitHub-hosted, Option A). Push,
  PR and every default `workflow_dispatch` run go straight to a hosted runner,
  so the launcher build runs on every push.
- `launcher.yml` still accepts `workflow_dispatch` with `runner: self-hosted`
  for Option B. That path only works once a self-hosted runner with the labels
  `self-hosted, windows, x64, launcher` is registered; none is today (the only
  registered self-hosted runner is the Linux `debian-ai-runner`).
- `runner-fallback.yml` is now a narrow safety net for the Option B path only:
  it acts solely when no runner with the `windows` and `launcher` labels is
  registered, and it skips any run already targeting `windows-latest`. Before
  2026-12-07 it cancelled every launcher run queued for 15 minutes, which is
  what left red `cancelled` checks on `master` while the hosted build passed.

---

## 2. What is genuinely missing (verified gaps)

Ordered by what blocks a first real launch, not by effort.

### A. The launcher cannot start Minecraft yet

This is the single blocking defect. The pipeline exists, but the last step
produces a command line the JVM cannot run:

| Defect | Where | Effect |
|---|---|---|
| `-cp "__CLASSPATH__"` placeholder never replaced | `LauncherPartLaunch.cpp:54` | JVM cannot find any class |
| Main class `net.minecraft.launcher.Main` | `LauncherPartLaunch.cpp:55` | Wrong class; real one is `net.minecraft.client.main.Main` |
| Resolved jars never published to the launch step | `ResolveLibraries.cpp` | Nothing to build a classpath from |
| `--assetIndex` missing | `LauncherPartLaunch.cpp:147-159` | 1.21.11 requires it |
| `--server`/`--port` emitted | `LauncherPartLaunch.cpp:156-158` | Removed in 1.20; use `--quickPlayMultiplayer` |
| `--userType` absent but `--version` hardcoded | same | Version must come from metadata, not a literal |
| Access token on the command line | `LauncherPartLaunch.cpp:152` | Visible to any process listing; there is a correct env-var path in `GameLauncher` that is unused |
| `PackProfile::save()` rebuilds `version.json` from components only | `launcher/minecraft/PackProfile.cpp` | Deletes `libraries` and `asset_index` on save |

### B. Nothing in the launcher is composed into a product

- `main.cpp` builds an `InstanceList`, prints it, and drops it. `MainWindow`
  never receives the list, has no instance selector and no Play button.
- `JavaDetector` is implemented and tested but no production code calls it, and
  `setJavaPath` is never called outside tests — so `LauncherPartLaunch` fails
  with "no Java runtime configured" even if the rest were fixed.
- `UpdateManager`, `RotatingFileLogger`, `DownloadQueue`, `GameLauncher` have no
  production call site. They are well-tested modules without a composition root.
- No stylesheet/theme is applied; the window is unstyled Qt defaults.

### C. Backend permissions are declared but not enforced

`server/api/rbac.go` implements roles, 10 granular permissions, `HasPermission`
and a `RequirePermission` middleware. **`RequirePermission` is used by zero
routes.** All admin routes sit behind one blanket admin gate, so any admin
credential can do everything and the granular model only decorates the UI. This
is a security gap, not cosmetics. (Task brief: `TASK-admin-permission-enforcement.md`.)

### D. Rate limiting is per IP only

`RateLimiter` keys on client IP (`server/api/ratelimit.go:146-169`). There is no
per-account limit, so one account can spend the whole shared IP budget and
distributed attempts against one account are not bounded. Idle cleanup exists.

### E. Velocity plugin has open hardening items

The authorization lifecycle leak is fixed. The transport half of DECISION-010 is
implemented (login-phase query + single-use ticket); it is unit-tested but has
never exchanged a real message with a game client, because no Velocity instance
or client is available here. Still open from the task brief: mid-session ban
re-check, collapsing the double timeout, and a distinct "proxy not configured"
message. The plugin class itself has no unit test (needs a live proxy); only the
`JoinAuthorization` state machine, the `JoinTicketPayload` parser and the
backend HTTP client are covered.

### F. Packaging and distribution

`packaging/nsis/MinecraftServerLauncher.nsi` exists (2.1 KB) and release binaries
are staged in that folder. No code signing, no documented release process, no
update channel hosting. DECISION-004 (GPLv3 obligations, public source
repository for the Prism-derived parts) is still unresolved and blocks public
distribution.

### G. Two dead copies of the web UI

`web/static/admin.html` and `web/static/skin-manager.html` (22 KB and 6 KB) are
at the repo root, referenced by nothing. The served UI lives in
`server/web/static/`. They should be deleted to avoid someone editing the wrong
copy. Not done here because deletion of user-visible files is an owner call.

---

## 3. Verified defects already fixed (2026-12-06)

| Defect | Fix | Evidence |
|---|---|---|
| `Alice` / `alice` could both exist; proxy admitted either via `strings.EqualFold` | Registration refuses case-variant duplicates atomically; proxy resolves case-insensitively and denies ambiguity | 7 new tests; `go test` 10 packages ok |
| Velocity `authorized` set never cleaned, no `DisconnectEvent` | Connection-bound `JoinAuthorization`, revoked on disconnect, capped at 4096 | 11 JUnit cases, `BUILD SUCCESSFUL` |

---

## 4. Minimum publishable baseline (v1)

"One Minecraft server, small test team, beta quality."

1. Launcher that logs in, resolves libraries/assets, and actually starts
   1.21.11 with a correct classpath — **needs §2A and §2B**.
2. Backend with auth, sessions, skins, bans, `/readyz` — **exists**.
3. Velocity join authorization — **exists**, needs a client-side ticket
   transport (DECISION-010) to be trustworthy.
4. Auto-update wired into startup — implemented, **not wired**.
5. Skin manager SPA — **exists**.
6. Install instructions, env documentation, beta notice — **missing**.

Explicitly out of v1: code signing, multi-server UI, full admin redesign.

---

## 5. Owner decisions still open

- **DECISION-004** — GPLv3 distribution model for the Prism-derived launcher
  parts. Needs counsel; blocks public release.
- Whether the static admin token remains a full superuser once per-permission
  enforcement lands (asked in `TASK-admin-permission-enforcement.md`).
- Whether to delete the two unused root `web/static/*.html` files.

---

## 6. Checks you can rerun

```powershell
# Backend
$env:PATH = "C:\Qt\Tools\Go\bin;$env:PATH"
cd server; go build -buildvcs=false ./...; go vet ./...; go test -count=1 ./...

# Launcher (Windows, Qt 6.6.3 mingw)
$env:PATH = "C:\Qt\6.6.3\mingw_64\bin;C:\Qt\Tools\mingw1120_64\bin;C:\Qt\Tools\CMake\bin;C:\Qt\Tools\Ninja;$env:PATH"
$env:QT_QPA_PLATFORM = "offscreen"
cmake --build build-sync; ctest --test-dir build-sync

# Velocity
$env:JAVA_HOME = "C:\Program Files\Microsoft\jdk-25.0.5.103-hotspot"
$env:PATH = "$env:JAVA_HOME\bin;$env:PATH"
cd velocity; .\gradlew.bat clean build --console=plain
```

---

## 7. Change log of this document

- **2026-12-06** — Rewritten. Removed claims that were false (§9), added the
  launcher command-line defect table, the composition-root gap, the unenforced
  RBAC finding, the per-IP-only rate limit finding, the self-hosted-runner
  reality, the dead root `web/static` copies, and the two fixes merged today.
- 2026-11-16 — Original draft.

---

## 8. Notes

- `docs/TASKS_40.md` remains the granular roadmap; this file is the high-level,
  verified view.
- Anything not executed on 2026-12-06 is labelled "unverified" rather than
  assumed.
- `reference/` is read-only third-party material and is not tracked.

---

## 9. Exact corrections to the previous version

Each line was a verified false statement in the 2026-11-16 draft:

| Previous claim | Reality |
|---|---|
| "No dashboard/admin HTML templates are present … `/dashboard` and `/admin` currently serve nothing useful" | A 38-file SPA is embedded and served; `/dashboard` and `/admin` are real routes with views |
| "No forgot-password" (listed as missing backend feature N2–N4) | `forgot.go` implements both endpoints, with tests |
| "Admin panel backend: list users, ban/unban, delete — not implemented" | All present, plus roles, permissions, approvals, invites, audit, tripwires |
| "No registration page" | `views/register.js` exists and `/register` is an app route |
| "`ResolveLibraries` / `ResolveAssets` launch steps are stubs" | Both download and SHA-1 verify; tests `test_resolve_libraries`, `test_resolve_assets` pass |
| "DECISION-004 … Blocks `ResolveLibraries`/`ResolveAssets`" | They are implemented; metadata source is DECISION-009 and resolved |
| "Auto-update … implemented but not wired" | True, retained in §2B |
| "23/23 CTest" | 31 tests on this machine; stated as measured here |
