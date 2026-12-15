# Launcher GUI – completion plan

Status: implemented; the gap table below is kept as the historical plan and the
resolutions are recorded in "Review of the delivered work" at the end.
Spec: `docs/LAUNCHER_GUI_DESIGN.md` (7.2, 7.3, 8.4, 10.2, 11.3).
Branch: `feat/launcher-gui-foundation`.

## What already exists

- Window shell: frameless window, 32 lp custom title bar, native resize frame.
- Auth entry screen (7.1) with local validation, one form at a time.
- Hub composition (7.2): banner label, server selector, 3D skin, play button,
  right rail, settings button.
- Settings overlay (7.3): appearance, performance, account, launcher, server,
  developer, lazy admin card.
- Tokens, contrast checks, generated stylesheet, tier reflow, geometry clamping.
- `ServerConfig` parser for `GET /api/v1/launcher/config` (unused by the window).
- Painter-based `SkinView`: walking cycle, drag rotation, palette sampling.
- 35 CTest suites green on the local Qt 6.6.3/MinGW build.

## Outcome

All fourteen gaps are closed except the two that have no honest data source
(news and server status, rows 13-14). Both cards stay in their neutral state.
The suite count is now 36; `launcher_window` has 23 cases, `launcher_gui` 19.

## Gaps that block "fully working"

| # | Gap | Spec | Data source |
|---|---|---|---|
| 1 | Config endpoint not consumed; hub identity is the instance list | 10.2, 10.4 | `GET /api/v1/launcher/config` |
| 2 | No background image, blur, scrim or vignette | 7.2.1 | config `background` |
| 3 | Banner is a text label, not the server PNG with tier height | 7.2.2 | config `banner_url` |
| 4 | Server selector never comes from the server list; no 6-row limit | 7.2.2 | config `servers` |
| 5 | Extra link buttons (max 4 + overflow), https-only, new dot | 7.2.3 | config `links` |
| 6 | Accent/on-accent override with contrast guard; play label/colour | 7.2.6, 10.2 | config `theme`, `play_button` |
| 7 | `min_launcher_version` gate screen missing | 10.2 | config |
| 8 | No offline switch in the UI (honoured from file only) | 7.3.2 | settings |
| 9 | Skin is colour-sampled; no per-face texture mapping | 7.2.4 | local skin PNG |
| 10 | No hover outline, no 3 s idle return, drag is 0.6°/lp not 0.35°/lp | 7.2.4 | – |
| 11 | No skin edit overlay, no 5 cached slots, no upload validation UI | 7.2.5, 7.3 | local cache + `POST /skin-files` |
| 12 | Play button becomes a 56 lp progress bar; no phase labels, thin bar | 8.4 | launch task state |
| 13 | News rail is empty until clicked; headline not loaded on open | 7.2.7 | `GET /api/v1/news` |
| 14 | Hub status card has no data source | 7.2.7 | none |

## External limits (must stay honest in the UI)

- `GET /api/v1/news` is a static stub on the backend; the card shows whatever it
  returns, else the neutral "not available" state.
- There is no server-status/player-count endpoint. The card stays in the neutral
  state; it must not be faked.
- `/api/v1/account/me` carries no skin id. The 5 cached slots are local
  (content-addressed PNGs in the app data directory); choosing a slot re-uploads
  that PNG so the backend owns the new skin. A re-uploaded skin enters the
  existing approval workflow, which the overlay states.
- The launch pipeline emits no per-step progress. The button therefore shows
  "Ellenőrzés…" while the task runs and a 2 lp indeterminate bar; phase and
  percentage become available when `LaunchTask` grows progress signals.

## Work packages

### A. Server-config-driven hub (subagent 1)

Files: `gui/ServerConfig.*`, `gui/Theme.*`, `gui/LauncherWindow.*`,
`core/SettingsStore.*`, new `gui/HubBackdrop.*`, `CMakeLists.txt`, tests.

1. Fetch and parse `/api/v1/launcher/config` after the window opens; persist the
   chosen server id; keep the last good config in memory. Failure is neutral:
   the built-in hub stays, the settings server card says why.
2. `HubBackdrop` widget: paints the active server background with cover fill,
   a downscale/upscale blur (0–24 lp), the theme scrim (server override 0–100%
   with a 4.5:1 floor enforced by the caller) and an optional vignette. Async
   image load; `bg-base` until loaded; a failure line in settings.
3. Banner: image from `banner_url`, height 48/40/56 lp by tier, width capped at
   320 lp, right edge cropped, text fallback when absent or broken.
4. Server selector: visible only when more than one server; menu rows with the
   name, check mark on the selected one, max 6 rows then scrolling.
5. Extra buttons: up to 4 links in the top-right row, the rest behind a "…"
   menu; `https://` only (loopback http allowed); open in the system browser;
   static "new" dot when the config marks it.
6. Accent: validate `accent_fill`/`on_accent` at 4.5:1, then derive hover and
   pressed shades without breaking the existing token contrast tests.
7. Play button label and colours from config; keep the 4.5:1 floor.
8. `min_launcher_version` gate: replace the hub with an "update required"
   screen and a single button.
9. Tests: config parsing edge cases, accent rejection, selector visibility,
   link filtering, version gate, backdrop geometry helper, settings round-trip.

### B. Player surface and launch state (subagent 2)

Files: `gui/SkinView.*`, `gui/LauncherWindow.*`, new `gui/SkinEditOverlay.*`,
new `core/SkinSlotStore.*`, `core/SkinClient.*`, `CMakeLists.txt`, tests.

1. `SkinView`: per-face UV mapping from the 64x64/64x32 skin (head, body, arms,
   legs, overlay ignored), hover hairline outline, 0.35°/lp drag, 3 s idle
   return with a 1.2 s ease, click-without-drag signal, reduced-motion aware.
2. `SkinSlotStore`: up to 5 local PNG slots in the app data directory, deduped
   by SHA-256, newest first, atomic index write; load at startup and paint the
   last one.
3. `SkinEditOverlay`: card above the hub (scrim, X, Esc, focus trap) with the
   player name, a 3D preview, local PNG validation (PNG signature, 64x64 or
   64x32, size limit), upload via `SkinClient` + set-active call, error line,
   and the 5 cached slots as selectable avatars. Also reachable from the
   settings account card; clicking the hub skin opens it (7.2.5).
4. Offline switch in settings (Launcher card): persists `offline_mode`, updates
   the auth screen and the play button reason.
5. Play button states per 8.4: label phases ("Ellenőrzés…", "Indítás…"), a 2 lp
   progress bar below the button (8 lp gap, indeterminate), "JÁTÉK FUT" after
   success, "ÚJRAPRÓBÁLÁS" after failure; the button never changes size.
6. Tests: UV sampling helper, click-vs-drag, idle return, slot store rotation
   and dedupe, overlay open/close, offline persistence, play label phases.

## Sequencing

1. A, reviewed and committed.
2. B, rebased on A's result, reviewed and committed.
3. Final: full build, CTest, docs (AI_CONTEXT, PROGRESS, WORK_STATE, CHANGELOG),
   push the branch.

## Acceptance for this plan

- Both packages build with `-Wall -Wextra -Werror` and all CTest suites pass.
- The hub still opens and launches with no config endpoint (offline backend).
- No token, secret or internal URL is written to settings or logs.
- Every simulated or unavailable feature is named as such in the docs and in
  the UI where the user can see it.

## Findings while Package B runs (2026-12-08)

Fixed on the backend, not yet compiled locally (no Go toolchain on this
machine; `backend.yml` and `linux-ci.yml` run `go test ./...` on push):

1. `sanitizeLauncherServer` dropped the link-level `new` flag, so the static
   "new" dot of 7.2.3 could never appear in production even though the client
   parses it. Added `New` to `launcherLink` and to the Go test.
2. The same sanitizer dropped `background.vignette` (7.2.1, optional). Added
   `Vignette *bool` and a test assertion.
3. The play button label was cut with `label[:40]` on bytes, which splits an
   accented Hungarian letter and puts invalid UTF-8 into the JSON response.
   Replaced with `truncateRunes`, plus a Go test using `utf8.ValidString`.

Open findings, not fixed in this package:

- `GET /api/v1/news` is a hardcoded stub, so the rail card repeats fixed
  content. It must not be presented as live news.
- There is no server status/player-count endpoint; the status card stays in the
  neutral "Nem érhető el" state rather than inventing numbers.
- If Windows DPAPI is unavailable, `TokenStorage` falls back to a plaintext
  token file without telling the user (`docs/AUTH.md` documents it). Refusing to
  persist would be safer but is a product decision, not a silent change.

## Review of the delivered work (same day)

Fixed after the review:

4. **The game was killed right after it started.** `LauncherWindow` destroyed
   the `LaunchTask` on `succeeded()`, which destroys the step's `QProcess`; the
   Qt destructor terminates its child. The task now stays alive while the game
   runs, a clean exit comes back as `LaunchTask::gameStopped()` (button returns
   to `JÁTÉK INDÍTÁSA`), and `closeEvent` calls `detachRunningProcess()` so
   quitting the launcher leaves the game running (8.4). Covered by
   `game_exit_diagnostics`.
5. **7.3.4:** the crash dialog now names the exact host name and OS string that
   travel with the request, shows the launch log it appends, and lets the user
   leave the log out entirely. Covered by `launcher_window`.

Still open: the news and status data sources above. Reduced motion and the
destructive-action modals of 7.3.4 are built on
`feat/launcher-gui-motion-and-confirmations` (`core/SystemMotion`,
`gui/ConfirmDialog`; DECISION-016). Qt 6.6 has no portable preference, so the
launcher reads `SPI_GETCLIENTAREAANIMATION` and follows it until the player
flips the new Megjelenés switch.

