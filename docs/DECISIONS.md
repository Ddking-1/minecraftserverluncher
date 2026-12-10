# DECISIONS

This file records architectural decisions.

## Decision format

### DECISION-NNN

Date:
Status:
Decision:
Reason:
Alternatives:
Consequences:
Affected files:
Reversible:
Legal review required:

## Recorded decisions

### DECISION-001 — Launcher foundation direction

Date: 2026-09-05

Status: APPROVED (direction) / LEGAL REVIEW REQUIRED (licensing)

Decision:
The launcher is built as a Prism Launcher fork, but the approved direction is
**required Prism core + own launcher core + own backend**.

This explicitly means:
- only the Prism functionality actually required by this project should remain in the distributed launcher
- unused Prism subsystems are to be removed/disabled over time, not carried along
- all project-specific launcher logic (accounts, sessions, devices, trusted launch authorization, server profiles, updater, integrity) lives in the project's own launcher core layer
- the backend is project-owned (Go + SQLite)
- the Velocity plugin is project-owned
- Geyser, Floodgate and the Limbo components are external integrations/dependencies, not project-owned code

The architecture must NOT be described as "full Prism Launcher + custom layer".

Reason:
A trimmed Prism core reduces attack surface, maintenance cost, binary size and the scope of the GPL source-distribution obligation, and keeps project-specific security logic in code the project fully controls.

Alternatives:
- launcher written from scratch (rejected for now: high cost, mature Minecraft instance/launch logic already exists in Prism)
- unmodified full Prism plus a plugin/custom layer (rejected: carries unused subsystems and blurs the ownership boundary)

Consequences:
- a component-level inventory of "required Prism functionality" must be produced before implementation
- the Prism/GPL licensing analysis in `docs/LICENSE_AUDIT.md` remains a blocking checkpoint
- the launcher core boundary must be defined architecturally before code is written

Affected files:
`docs/ARCHITECTURE.md`, `docs/AI_CONTEXT.md`, `docs/LICENSE_AUDIT.md`, `docs/THIRD_PARTY_COMPONENTS.md`

Reversible: yes, before implementation starts

Legal review required: YES (Prism Launcher GPL obligations, distribution and public source availability)

### DECISION-002 — `reference/` is not tracked in Git

Date: 2026-09-05

Status: APPROVED

Decision:
The local third-party reference sources under `reference/` are excluded from version control via `.gitignore` and are not committed to the private repository.

Reason:
They are read-only research material (~67 MB, ~4300 files across 8 upstream projects), not product source. Committing them would mix third-party code into the project history before any license decision exists, bloat the repository, and make later license/provenance auditing harder.

Alternatives:
- commit them directly (rejected: history pollution, licensing/provenance risk)
- Git submodules pinned to exact upstream commits (deferred: preferred future option because it records the exact inspected commit, which the license audit needs)

Consequences:
- each agent/developer must obtain the reference sources locally
- exact upstream commit identification for the license audit is currently NOT captured by Git and must be recorded manually in `docs/LICENSE_AUDIT.md`

Affected files:
`.gitignore`, `AGENTS.md`, `docs/THIRD_PARTY_COMPONENTS.md`

Reversible: yes (may be replaced by pinned submodules)

Legal review required: no

### DECISION-003 — Prism minimal-core boundary

Date: 2026-09-05

Status: APPROVED (architecture baseline)

Decision:
The launcher core boundary is defined by the component-level inventory in
`docs/PRISM_MINIMAL_CORE.md`:

- retained (adapted where noted): meta/version/component resolution
  (Minecraft + Fabric), the instance model, the `net/` download core,
  library/asset/native download tasks, Java detection and optional runtime
  download, the launch step framework and the Java process bootstrap,
  settings/tasks/include infrastructure, minimal console
- replaced by project-owned launcher core: all Prism auth
  (MSA/Xbox/Mojang accounts), the ClaimAccount launch step, Prism's updater,
  the UI, branding
- not needed: news, screenshots, tools, archive/import, filelink, macsandbox,
  worlds, launcher-side skins, mod-platform integrations (first release),
  legacy loaders/assets, offline mode, pre/post-launch commands

Reason:
Smallest Prism subset that still provides mature instance/version/launch
logic, per DECISION-001; everything else is replaced by project-owned code
or removed.

Alternatives:
- unmodified full Prism (rejected: carries unused subsystems, DECISION-001)
- full from-scratch rewrite (rejected: cost, DECISION-001)

Consequences:
- trimming is incremental (build-level exclusion, compile check per step);
  removed subsystems must not be re-added without a new decision
- the launch-authorization injection seam (ClaimAccount / LauncherPartLaunch
  argument assembly / AccountList-AuthSession consumers) is the interface
  between the Prism core and the project launcher core
- the metadata source is a separate pending decision (DECISION-005)

Affected files:
`docs/PRISM_MINIMAL_CORE.md`, `docs/PRISM_ARCHITECTURE_REVIEW.md`, `docs/ARCHITECTURE.md`

Reversible: yes, before implementation

Legal review required: no (licensing handled by DECISION-004)

### DECISION-004 — Launcher GPLv3 distribution and source publication model

Date: 2026-09-05

Status: APPROVED (final)

Note (2026-10-05): Executive approval granted by project owner. DECISION-004
is now final and no longer blocking. The launcher source may be published in
a separate public repository under GPL-3.0-only, with per-release source tags
and preserved third-party notices, as recorded below.

Decision:
- the distributed launcher (Prism fork + project launcher core) is one
  combined GPLv3 work
- the launcher source is published in a separate PUBLIC repository; every
  distributed release binary has a matching source tag
- the central repository stays private (backend, Velocity plugin,
  infrastructure, governance docs) and contains nothing whose publication
  the launcher GPL would require
- the backend (Go + SQLite) and all server-side components are outside the
  launcher GPL boundary (separate programs / separate works)
- Prism/PolyMC/MultiMC and third-party notices are preserved; the per-release
  obligations checklist is `docs/PRISM_ARCHITECTURE_REVIEW.md` section 3.4
- client-side launcher logic is treated as public knowledge; security must
  never depend on launcher-source secrecy (server-side authorization is
  authoritative)

Reason:
GPLv3 section 6 requires offering complete corresponding source to every
recipient of the distributed binaries; players are third-party recipients.
A public launcher source repository is the lowest-risk compliance model and
standard practice for Prism forks.

Alternatives:
- private source with source-on-request (rejected: operationally fragile,
  compliance risk with anonymous downloads)
- no GPL launcher at all (rejected: contradicts DECISION-001)

Consequences:
- launcher core code is project-copyright but GPL-bound at distribution
  time; code that must stay proprietary must not be linked into the launcher
  executable
- creating the public launcher repository requires owner action when
  implementation starts
- no secrets, backend code or infrastructure may ever be committed to the
  launcher repository

Affected files:
`docs/PRISM_ARCHITECTURE_REVIEW.md`, `docs/LICENSE_AUDIT.md`, `docs/ARCHITECTURE.md`

Reversible: yes, with effort (before first public distribution)

Legal review required: YES (final sign-off before production implementation)

### DECISION-005 — Minecraft/loader metadata source

Date: 2026-09-05

Status: APPROVED

Note (2026-10-05): Executive approval granted by project owner. DECISION-005
is now decided. The Go backend's own internal database is the authoritative
metadata source; client-side resolution must not depend on a third-party meta
endpoint. Build-time metadata serving from the backend is the implementation
path.

Decision:

- (a) self-hosted mirror of the Prism meta index on project infrastructure
  (recommended: control, availability, no third-party trust dependency)
- (b) continue using `https://meta.prismlauncher.org` (zero maintenance,
  third-party availability/trust dependency)
- (c) vendored frozen meta snapshot in the launcher repository
  (deterministic, manual updates)

The endpoint is a build-time variable (`Launcher_META_URL`, upstream
`CMakeLists.txt:200`), so switching is a build-configuration change, not a
code rewrite.

Selected: (a) self-hosted metadata served by the Go backend's internal
database; `Launcher_META_URL` is pointed at the backend.

Reason:
The meta index drives Minecraft version and loader resolution; its source
affects availability, update freshness and trust.

Consequences:
- must be resolved before the first launcher build
- if (a): backend/static-hosting scope grows slightly and a sync process is
  needed

Affected files:
`docs/PRISM_MINIMAL_CORE.md`, `docs/PRISM_ARCHITECTURE_REVIEW.md`

Reversible: yes

Legal review required: no

## Rules

Do not silently overwrite decisions.

If a decision changes:
1. create a new decision
2. reference the old decision
3. explain why it changed

Important unresolved decisions must be explicitly marked:

STATUS: PENDING

Legal uncertainty must be marked:

LEGAL REVIEW REQUIRED

## DECISION-006 — Skin file API namespace and ownership

Date: 2026-11-15
STATUS: ACCEPTED (implemented)

Context:
Two skin APIs coexisted: account-scoped named skins
(`/api/v1/skins/{variant}`, backed by the `skins` table) and id-addressed
processed skin files (upload, raw PNG, avatar, delete, activate). Both were
registered under the same `/api/v1/skins` prefix, which creates a Go 1.22+
ServeMux pattern conflict (`{id}` vs `{variant}` for `DELETE`). The file
endpoints had been parked on a mux that was never mounted, so every launcher
upload/avatar request returned 404, and the destructive file endpoints had no
authorization when they were reachable.

Decision:
- Account-scoped named skins remain under `/api/v1/skins` (bearer token).
- Processed skin files live under `/api/v1/skin-files` (bearer token):
  `POST /api/v1/skin-files`, `GET /api/v1/skin-files/{id}`,
  `GET /api/v1/skin-files/{id}/avatar`, `DELETE /api/v1/skin-files/{id}`,
  `POST /api/v1/skin-files/{id}/active`.
- A skin-file id starts with the owning account id (`<accountID>-<uuid>`);
  delete and activate require ownership and answer 404 otherwise. Reading the
  image/avatar is available to any authenticated user.
- The Pterodactyl webhook is mounted on the public group and authenticated by
  its HMAC signature. `/api/server/start` is mounted on the admin group.
- Rate limiting is applied exactly once per route group.

Consequences:
- The launcher must use `/api/v1/skin-files` and send the bearer token; it now
  syncs the access token from `SessionManager` into `BackendAuthClient`.
- The OpenAPI document, security endpoint table and endpoint READMEs are
  updated with the new namespace.
- The skin file store is concurrency-safe and can persist to disk
  (`AUTH_SKIN_STORAGE_DIR`).

Affected files:
`server/api/router.go`, `server/api/skins_handler.go`, `server/api/ratelimit.go`,
`server/api/queue.go`, `server/skins/processor.go`, `server/main.go`,
`launcher/core/SkinClient.cpp`, `launcher/auth/BackendAuthClient.cpp`,
`docs/openapi.yaml`

Reversible: yes

Legal review required: no

### DECISION-007 — Update host: GitHub Releases primary, backend as redirect/backup

Date: 2026-11-16

Status: APPROVED (owner decision, 2026-11-16 discussion)

Decision:
Update artifacts (manifest + files) are published on GitHub Releases of the
public launcher repository. The client checks BOTH the backend and the GitHub
host; the backend may tell the client that the update host moved (DNS/URL
change), and the client refreshes its stored update location from that
response. This gives a primary (GitHub) and a backup (backend-directed) path,
so a lost domain or moved repository does not brick installed clients.

Reason:
The repository is already public for legal reasons (DECISION-004/008), so
GitHub Releases is free, versioned and CDN-backed. The backend redirect keeps
clients recoverable if the GitHub URL ever changes.

Alternatives:
- backend-only hosting (rejected: single point of failure, bandwidth cost)
- client-only GitHub URL (rejected: no recovery path if the URL changes)

Consequences:
- The launcher needs an "update host" setting that can be overwritten by a
  backend response, with signature verification on the manifest (already
  implemented in UpdateManager).
- Update host changes must be authenticated (admin-only) on the backend.
- The manifest format (docs/UPDATE_SPEC.md) stays the contract.

Affected files:
`launcher/updates/UpdateManager.{h,cpp}`, `docs/UPDATE_SPEC.md`,
`server/api/*` (new redirect endpoint), `docs/AI_CONTEXT.md`

Reversible: yes

Legal review required: no

### DECISION-008 — Legal publication scope: publish only what is legally required

Date: 2026-11-16

Status: APPROVED (owner decision, 2026-11-16 discussion)

Decision:
Keep the repository private by default. Publish publicly ONLY the components
that a license (notably Prism's GPLv3 for the launcher) legally requires to be
public, and prefer publishing slightly more than the bare minimum when that
reduces legal risk. Do not publish the backend, the website, secrets, or
internal tooling unless a license requires it.

Reason:
The owner wants to minimise public exposure while staying legally safe; when in
doubt, err on the side of publishing a little more rather than risking a
license violation.

Alternatives:
- fully public repository (rejected by owner: unnecessary exposure)
- fully private with no public source (rejected: violates GPLv3 for the
  Prism-derived launcher)

Consequences:
- The launcher source (and its Prism-derived parts) must be published; the
  backend and website need not be.
- Update artifacts (manifest + files) are published on GitHub Releases of the
  public launcher repository (DECISION-007).
- A public-repository split may be needed later; document the boundary in
  docs/LICENSE_AUDIT.md.

Affected files:
`docs/LICENSE_AUDIT.md`, `docs/THIRD_PARTY_COMPONENTS.md`,
`docs/PRISM_MINIMAL_CORE.md`, `docs/PRISM_ARCHITECTURE_REVIEW.md`

Reversible: yes, before the first public release

Legal review required: YES (confirm exact GPLv3 obligations with counsel)

### DECISION-009 — Metadata source: online with local cache fallback

Date: 2026-11-16

Status: APPROVED (owner decision, 2026-11-16 discussion)

Decision:
The launcher fetches Minecraft and Fabric version metadata from the official
online sources (Mojang version manifest, Fabric meta server) at runtime, and
caches the result locally so it keeps working offline (cache-first with
network refresh, bundled fallback list as last resort).

Reason:
Always up to date without shipping a new launcher release for every Minecraft
update, while still working on a machine without internet (cache). Matches
the owner's stated preference ("online + local cache").

Alternatives:
- online only (rejected: breaks offline use)
- bundled offline list only (rejected: goes stale, requires frequent releases)

Consequences:
- `ResolveLibraries`/`ResolveAssets` launch steps can be implemented against
  this contract; network calls must be cached and must not block the UI.
- The cache location and TTL must be documented and tested.
- A bundled fallback list ships with the installer as last resort.

Affected files:
`launcher/updates/*`, `launcher/minecraft/*`, `docs/UPDATE_SPEC.md`,
`docs/AI_CONTEXT.md`

Reversible: yes

Legal review required: no

### DECISION-010 - Trusted-launch token transport and player identity binding

Date: 2026-12-06

Status: DECIDED by the project owner (2026-12-06). The identity-binding half is
implemented and merged (`cdf10cb`, branch `fix/proxy-identity-binding`). The
transport half is implemented on branch `feat/join-ticket-transport`
(2026-12-09); see the "Transport implementation" note below for what changed
against this decision and what is still unverified.

Decision:
The launcher's access token reaches the proxy through a Fabric client mod that
answers the proxy's query during authentication. The launcher obtains a single-use
join ticket from the backend after sign-in and hands it to the mod; the proxy
presents the ticket and the joining username, and the backend consumes it.
Authorization is decided in `LoginEvent`, before the player is admitted, and the
backend remains the only authority. The GameProfile property channel is abandoned.

Reason:
The current channel cannot work. The plugin reads a
`minecraftserverlauncher-token` property, but a vanilla client cannot write its
own GameProfile properties; they are produced by the Mojang session server, or by
the proxy itself in `GameProfileRequestEvent`. A property the proxy can write is
not evidence of client identity. A client mod is the only channel that moves
launcher-issued data into the authentication exchange, and a working example
exists in `reference/limboauth-clientmod`.

Alternatives:
- GameProfile property set by the launcher (rejected: the launcher cannot write
  it, and anything the proxy can write proves nothing about the client)
- authlib-injector with an own Yggdrasil-compatible endpoint (viable, larger: an
  auth server, a public key, and an auth protocol subset to implement and keep
  compatible; this is the fallback if the mod approach fails the timing spike)
- username plus source IP ticket (rejected: a username alone is never a trust
  basis per the security rule in AGENTS.md, and IP plus timing is a heuristic,
  not a boundary)

Consequences:
- The mod is untrusted input. Only the signed, expiring, single-use ticket and
  the backend's binding check provide security.
- The ticket binds account id, username and expiry and is consumed on use, so a
  captured ticket cannot be replayed or reused under another name.
- The check moves from `PostLoginEvent` to `LoginEvent`. A refused player is
  stopped before authentication completes.
- Every supported client needs the mod. A client without it cannot join, which
  must be an explicit, documented beta constraint, not a silent failure.
- The launcher does not launch a game yet (no caller of
  `MinecraftLauncher::launchGame`), so the transport work waits for the launch
  path.
- Open risk: whether the mod's answer arrives before `LoginEvent` is unmeasured.
  A spike measures it first; the fallback is to hold the connection until the
  payload arrives or the timeout fires.
- The impersonation gap found on 2026-12-06 is closed independently of this
  transport work: a valid token presented under another username is denied.

Transport implementation (2026-12-09, branch `feat/join-ticket-transport`):

- The hook is `PreLoginEvent`, not `LoginEvent`. Velocity 4.2 exposes
  `LoginPhaseConnection.sendLoginPluginMessage` there, which is the only
  channel that can carry a client-mod answer *before* the login completes and
  that the proxy waits for. `LoginEvent` fires after the login exchange, so a
  query sent there would arrive too late; a play-phase plugin message cannot be
  delivered at all before the player has a backend connection.
- The open timing risk above is therefore resolved by construction: the proxy
  blocks the login until the answer arrives, and a 5-second timeout turns a
  silent client into a denial instead of a hang.
- A client without the mod answers "not understood" (empty body), which is a
  denial. The beta constraint in this decision is now enforced, not assumed.
- The query channel is `minecraftserverlauncher:join-ticket` and carries one
  version byte. That is a new protocol surface and is documented in
  `docs/TOKEN_TRANSPORT.md`.

Affected files:
`docs/TOKEN_TRANSPORT.md`, `docs/AI_CONTEXT.md`, `docs/CODE_WIKI.md`,
`server/api/proxy.go`, `server/api/join_ticket.go`, `server/database/*`,
`velocity/src/main/java/**`, `client-mod/**`, `launcher/core/JoinTicketHandoff.*`,
`launcher/launch/steps/LauncherPartLaunch.cpp`, `launcher/auth/BackendAuthClient.*`,
`launcher/gui/LauncherWindow.cpp`

Reversible: yes, before the first public release

Legal review required: no

Amendment (2026-12-10): DECISION-021 narrows this transport further. The ticket
is bound to the requesting network and the backend allows one live game
connection per account, and the access token is no longer exported to the game
process in `MCSERVER_SESSION_TOKEN` - the handoff file path is the only value the
child process receives. The env-variable wording in the 2026-12-06 text above
describes the state before that amendment.

### DECISION-011 - Launch command reconstruction requires the real client launch path

Date: 2026-12-06

Status: RECORDED (finding, not a choice). Blocks the transport half of
DECISION-010.

Decision:
No trusted-launch work can be end-to-end verified until the launcher actually
starts a game. That path does not exist today.

Reason:
`launcher/game/MinecraftLauncher.cpp:17` builds a command line that has no
classpath and no main class argument, and no caller invokes `launchGame` outside
its own tests. `docs/AI_CONTEXT.md` describes library/asset resolution as
complete, and that is true of those steps, but the process launch itself is a
stub. A token transport cannot be measured on a client that never starts.

Alternatives:
- build the mod transport now and verify it with a manually launched client
  (rejected for end-to-end claims: the claim would be about a manual setup, not
  the product)
- build the real launch path first, then the transport (chosen ordering)

Consequences:
- The next task is the launch path: classpath from the resolved libraries, main
  class from version metadata, natives, and an actual `launchGame` caller.
- `docs/TOKEN_TRANSPORT.md` stays marked "blocked until launch path" until that
  exists.
- No security property depends on this ordering. Only verifiability depends on it.

Affected files:
`launcher/game/MinecraftLauncher.cpp`, `launcher/launch/*`, `launcher/ui/*`,
`launcher/CMakeLists.txt`, `docs/WORK_STATE.md`

Reversible: yes

Legal review required: no

#### Correction (2026-12-06) — the finding above overstates the gap

The decision stands: the launch path cannot run a game, so the transport stays
unverifiable. But two statements in the Reason section are wrong and would send
the next agent to build something that exists:

1. "That path does not exist today" — **false**. A real pipeline exists:
   `MinecraftInstance::createLaunchTask()` (`launcher/minecraft/MinecraftInstance.cpp:139`)
   composes `ClaimAuthSession`, `ResolveLibraries`, `ResolveAssets`,
   `ExtractNatives`, `VerifyJava`, `LauncherPartLaunch`, and `LaunchTask`
   (`launcher/launch/LaunchTask.cpp`) drives them with start/abort/state. What
   is missing is a caller in `main.cpp`/`MainWindow`, not the pipeline.
2. "`MinecraftLauncher.cpp:17` builds a command line that has no classpath and
   no main class argument" — the code at that line *does* pass `-cp` and a main
   class. The real defects are different and more specific: the classpath value
   is the literal placeholder `__CLASSPATH__`, the main class is
   `net.minecraft.launcher.Main` instead of `net.minecraft.client.main.Main`,
   `--assetIndex` is missing, and `--server`/`--port` were removed in 1.20.

The corrected blocker list lives in `docs/PROJECT_STATUS.md` §2A. The ordering
decision (repair the launch path before the transport work) is unchanged.

Also note: `MinecraftLauncher` (in `launcher/game/`) is a separate, unused,
correct-in-shape launch path that already passes the token through the
`MCSERVER_SESSION_TOKEN` environment variable. `LauncherPartLaunch` — the one
the pipeline actually uses — passes `--accessToken` on the command line. The fix
should take the token handling from the former, not invent a third variant.

### DECISION-012 - The shared admin token is a deployment superuser; user admins are permission-checked

Date: 2026-12-06

Status: ACCEPTED

Decision:
`X-Admin-Token` keeps full access to every admin route and is not
permission-checked. A bearer-token admin must hold `admin.access` to enter the
admin area and the specific route permission to act. Every admin route declares
its permission in `server/api/admin_routes.go`; a route with no permission
refuses to mount.

Reason:
The shared token is a deployment credential used by operators, the CLI, tests
and the Velocity plugin's proxy-auth call. It is not a user and has no
`account_roles` rows, so it cannot be expressed in the role model; pretending
otherwise would require a synthetic account or a special-case role, both of which
are larger and less honest than saying "this is root". The per-route permission
therefore short-circuits for it. A user account, which can be granted any subset
of the ten permissions, is checked at both the outer (`admin.access`) and inner
(route permission) gates.

Alternatives:
- Permission-check the shared token: rejected, it has no account to check and
  inventing one would make the audit trail lie about who acted.
- Remove the shared token entirely: rejected in this task, the proxy-auth
  endpoint and deployment tooling depend on it; that removal is a separate
  change with its own migration.
- Leave the shared token as the only admin credential: rejected, that is the
  defect this task fixes.

Consequences:
- Any holder of the shared token can do everything. Treat it as root: rotate it,
  keep it out of the UI bundle, do not hand it to support staff.
- A compromised user admin is limited to its granted permissions; a compromised
  shared token is not. The 403 body
  (`code=permission_denied`, `permission=...`) names the missing permission so
  the UI can explain the denial.
- The route table is the review point. Adding an admin route without a
  permission panics at mount time, so the model cannot silently regress to the
  old binary gate.
- `adminAuthorized` remains only for `/api/v1/proxy/auth`, which is outside the
  admin group and is called by the proxy with the shared token.

Affected files:
`server/api/admin_routes.go`, `server/api/rbac.go`, `server/api/admin.go`,
`server/api/router.go`, `server/database/accounts.go`, `docs/SECURITY.md`

Reversible: yes

Legal review required: no

### DECISION-013 - Launcher GUI: hub-plus-overlay shell, data-driven server theme

Date: 2026-12-07

Status: ACCEPTED (owner instructed implementation to start on 2026-12-08;
the answers this decision needs are recorded in DECISION-014)

Decision:
The launcher GUI is redesigned around a single hub composition instead of the
current sidebar with four pages. The hub holds exactly one primary action (the
play button) and five fixed corners: server banner and server picker at the top
left, a rotatable 3D skin at the bottom left, the play button at bottom centre,
and the gear plus extra buttons at the top right. Settings open as an overlay
above the hub, not as a page. The window keeps native Win32 framing behaviour
(DWM resize, snap, animations) while drawing its own 32 lp title bar with
44x32 lp window buttons, has a 480x300 lp minimum and opens at 1024x576 lp
(16:9) only when no geometry is saved. Light and dark themes are both required
and the server supplies the theme, banner, background and play-button
configuration as data, so a new server needs no rebuild.

Reason:
The current one-column layout makes account forms, the memory slider and the
launch button compete for attention, so nothing reads as the main action and
technical detail (logs, Java path, backend address) sits in front of the player.
The product is server-centric: the player picks a server and presses play, and
the server owner assembles the modpack. That identity has to come from the
selected server, not from a launcher-wide skin, which is why the theme is data.

Alternatives:
- Keep the sidebar shell and restyle it: rejected, the multi-page structure is
  the cause of the competition for attention, not the styling.
- Embedded browser (Electron/WebView2) UI: rejected by the owner; the launcher
  must stay native and start fast without a web runtime.
- One hard-coded dark theme: rejected; a server-specific look requires both a
  light and a dark variant, and it must not need a rebuild.
- Free colour choice per server: rejected; every accent is contrast-checked
  against its text colour, and a failing pair falls back to the token default.

Consequences:
- The existing `MainWindow` sidebar navigation and its four pages are replaced
  by the hub plus overlay; the offscreen tests that assume pages need rework.
- `launcher/resources/launcher.qss` grows into a two-theme token set. The accent
  moves from `#3F8F6E` (3.9:1 with white text, below WCAG AA) to `#276B4C` for
  fills (6.4:1) and `#63BD92` for accent text (8.0:1).
- Registration asks for full name, username, e-mail, password and confirmation.
  The backend does not store e-mail or display name today, so Q2 must be
  answered before the form can submit real data.
- The 3D skin viewer becomes a real component (`SkinViewer`), replacing the
  64x64 `SkinPreviewWidget`; it is separable from the rest of the hub.
- Server configuration is untrusted input: unknown fields are ignored, URLs must
  be `https://`, and theme colours are contrast-checked in the launcher.

Affected files:
`docs/LAUNCHER_GUI_DESIGN.md`, `docs/mockups/launcher-gui-mockup.html`,
`launcher/gui/MainWindow.h`, `launcher/gui/MainWindow.cpp`,
`launcher/resources/launcher.qss`, `launcher/ui/SkinPreviewWidget.cpp`,
`server/api/router.go`, `server/database/accounts.go`

Reversible: yes (design only; no product code changed in this task)

Legal review required: no (the mockup is original work, not third-party code)

### DECISION-014 - Launcher profile fields and a server configuration endpoint

Date: 2026-12-08

Status: ACCEPTED (owner: "kezd el a backendet felkészíteni ... és pontosan
kövesd a leírást")

Decision:
1. The launcher is the existing C++/Qt 6 application. The conversation's "Go
   6.6.3" is Qt 6.6.3; Go stays the backend language. (Q1 = A)
2. The account gains an optional `email` and `display_name`. Registration
   stores them when present and refuses a malformed address, a throwaway
   domain (a small built-in blocklist) and a duplicate address. Login accepts
   either the username or the e-mail in the `username` field. `GET
   /api/v1/account/me` returns `display_name`, `email` and an `admin` flag for
   presentation only. (Q2)
3. The server list, banner, background, accent pair, play-button label, links,
   cards and minimum launcher version come from the public `GET
   /api/v1/launcher/config`, served from the JSON file named by
   `AUTH_LAUNCHER_CONFIG`. An unset path means "no server configured" and the
   launcher keeps its built-in default theme. (Q3)
4. The launcher enforces the web form's stricter username rule (3-16,
   `[A-Za-z0-9_]`); the API keeps accepting 3-32 with `-` so existing accounts
   remain usable. This is deliberate divergence, not an oversight. (Q4)
5. The settings button sits in the bottom-right of the hub; server-provided
   extra link buttons sit top-right. The attached owner specification states
   this final decision twice, so it wins over the design document's earlier
   top-right placement. (Q5)

Reason:
The GUI is data-driven by requirement: a theme or banner change must not need a
new launcher binary, and the launcher must never be the security authority. The
profile fields are needed because the registration form the owner specified
cannot be submitted truthfully to the old API. Keeping the e-mail optional at
the API layer preserves the existing web form and all its tests while the
launcher always sends and enforces it.

Alternatives:
- Require e-mail at the API immediately: rejected; it breaks the web
  registration flow, which is a different task.
- Serve the server list from the launcher binary: rejected; that is exactly the
  rebuild-per-theme the owner ruled out.
- Store the server list in D1/a table with an admin editor: postponed; there is
  no creator UI yet, and a validated read-only JSON file is enough for the
  first launcher build.

Consequences:
- `accounts` gains two columns through the existing idempotent migration.
- The launcher config endpoint is public, bounded and sanitized: unknown fields
  are ignored, remote plain-http URLs and non-https assets are dropped, only
  the accent pair may override a token, and at most 20 servers / 8 links are
  served.
- The GUI client re-validates the same payload (ServerConfig) because the
  backend's filtering is not a reason to trust it.

Affected files:
`server/api/launcher_config.go`, `server/api/handlers.go`, `server/api/router.go`,
`server/api/account.go`, `server/database/accounts.go`, `server/config/config.go`,
`launcher/gui/Theme.*`, `launcher/gui/AuthView.*`,
`launcher/gui/WindowGeometry.*`, `launcher/gui/ServerConfig.*`

Reversible: yes (the profile columns are additive; the endpoint can be removed
without touching stored data)

Legal review required: no

## DECISION-015: Frameless route B, one hub and a lazily built admin card

Date: 2026-12-08
Status: ACCEPTED
Task branch: `feat/launcher-gui-foundation`

Context:
The specification (5.1/5.2) asks for a launcher without the native title bar that
still resizes, snaps and maximises like a normal Windows window. It also
replaces the page shell with one hub and turns settings into an overlay.

Decision:
- Route B: `Qt::FramelessWindowHint` plus the native thick frame. The client
  handles `WM_NCCALCSIZE` (no non-client area), `WM_NCHITTEST` (caption, the
  three buttons and 6 lp resize edges) and `WM_GETMINMAXINFO` (480x300). Qt keeps
  ownership of resize, snap and animation.
- One window, one stack: `AuthView` until a session exists, the hub after it,
  the settings overlay above the stack. No pages, no sidebar, no navigation
  history.
- The admin settings card is created only when `/api/v1/account/me` reports
  `admin: true`; after logout or a normal account it is deleted. A player never
  sees a disabled admin row.
- The hub's play button becomes a progress bar in place rather than opening a
  dialog, and the skin slot is a labelled placeholder until 7.2.4 lands.

Alternatives:
- Client-side resizing with `QSizeGrip` and a manual hit test: rejected, it
  loses Windows snap, shadow and animation.
- Hiding the admin card with `setVisible(false)` but keeping it in the tree:
  rejected, the tests now pin that it does not exist at all.
- Keeping `MainWindow` behind a feature flag: rejected, two shells would drift.

Consequences:
- Windows-only native handling; other platforms keep a plain Qt window with the
  same content.
- `launcher_window` suite covers the entry screen, the removed sidebar, the
  overlay, theme persistence, admin gating, tiers, disabled play and the window
  buttons.
- `launcher.qss`, `resources.qrc`, `MainWindow` and its three suites are gone.

Affected files:
`launcher/gui/LauncherWindow.*`, `launcher/gui/TitleBar.*`, `launcher/gui/Theme.cpp`,
`launcher/auth/BackendAuthClient.*`, `launcher/auth/SessionManager.*`,
`launcher/main.cpp`, `launcher/CMakeLists.txt`, `launcher/tests/test_launcher_window.cpp`

Reversible: yes (the old shell remains in git history)

Legal review required: no

---

## DECISION-016: Destructive settings actions stay local and the OS decides motion until the player chooses

Date: 2026-12-08
Status: ACCEPTED
Task branch: `feat/launcher-gui-motion-and-confirmations`

Context:
The design (7.3.4) requires a confirmation modal for "Profil törlése" and a
two-step one for "Launcher törlése". The backend exposes account endpoints
(`/api/v1/account/me`, password, sessions) but **no self-service account
deletion**, and only an admin route can delete a user. Design 6.7 also asks the
launcher to respect the OS reduced-motion preference.

Decision:
- "Profil törlése" removes **local** profile data only: the DPAPI token, the
  remembered username, the cached skin slots and the in-memory status/identity.
  It never claims to delete the server-side account; the modal body states that
  the account remains and points to the web UI or an admin. A server-side
  deletion endpoint would be a separate, permission-checked backend feature, not
  a launcher button.
- "Launcher törlése" is two steps (warning, then typed `TÖRLÉS`). It removes
  `launcher.json`, `launcher.log`, `tokens/` and `skins/`, then quits. It does
  **not** delete the program directory or uninstall anything.
- Confirmation is an in-window `ConfirmDialog` (scrim inside the settings
  overlay), not a `QDialog`, so the theme and `uiScale` apply and the hub stays
  visible behind two scrims. Guards: exact trimmed typed-text match, a 3 s arm
  delay with a live countdown, Esc / outside-card click to cancel, and a focus
  trap so Tab cannot reach the widgets behind the scrim.
- Reduced motion: `launcher.json` stores `reduced_motion` only after an explicit
  choice. While the key is absent the launcher follows Windows
  (`SPI_GETCLIENTAREAANIMATION`) at every start, so changing the OS switch is
  honoured without the player touching the launcher. The switch stops the skin
  walk/inertia/return animation; manual dragging still works.

Alternatives:
- Hiding the profile button when logged out: rejected, the settings card would
  change shape and the action would look like an account deletion.
- A backend "delete me" call without an endpoint: rejected, it would silently
  fail and mislead the player.
- Persisting the OS-derived value on first run: rejected, it would freeze the
  OS preference and later Windows changes would be ignored.
- A `QDialog` with `Qt::FramelessWindowHint`: rejected, it would need its own
  palette/scale plumbing and could not stack on the settings scrim.

Consequences:
- The profile modal must say "local" plainly; support must not promise account
  deletion from the launcher until a backend endpoint exists.
- `launcher_window` pins the persisted/OS-following behaviour, the parked skin
  and the modal guards (typed match, arm delay, cancel paths, focus trap).
- The launcher deletion flow ends the process; nothing restarts it.

Affected files:
`launcher/gui/ConfirmDialog.*`, `launcher/core/SystemMotion.*`,
`launcher/gui/LauncherWindow.*`, `launcher/gui/SkinView.*`,
`launcher/gui/SkinEditOverlay.*`, `launcher/core/SettingsStore.*`,
`launcher/gui/AuthView.*`, `launcher/gui/Theme.cpp`,
`launcher/tests/test_launcher_window.cpp`

Reversible: yes

Legal review required: no

## DECISION-017: One global UI scale owned by the launcher window

Date: 2026-12-08
Status: ACCEPTED
Task branch: `feat/launcher-gui-motion-and-confirmations`

Context:
The player asked for one slider that enlarges the whole interface, with a
default around 150% and a 100–200% range. The GUI already has a damped
`uiScale` used by the play button, skin stage, settings card, confirm dialog
and skin editor; per-widget font sliders would fragment the layout.

Decision:
- `LauncherWindow::uiScale()` stays the single source. The stored value is
  `ui_scale_percent` (100–200, default 150); the applied factor is
  `percent / 150.0`, clamped to 0.55–2.1, so 150% reproduces the designed size.
- `applyUiScale()`/`applyTier()` drive the stylesheet, the fixed-size widgets
  and the two skin previews. The Appearance slider writes the setting on every
  step, so closing the launcher mid-drag keeps the last value.
- The scale is independent of the OS DPI scale: Qt's device pixel ratio still
  applies on top, so a 4K display with Windows scaling keeps crisp rendering.

Alternatives:
- Scaling the window itself: rejected, it would resize the saved geometry and
  the screen position.
- A separate font-size token: rejected, it would not scale the play button,
  the skin stage or the overlays consistently.
- Persisting only on slider release: rejected, a crash or close mid-drag would
  silently lose the choice.

Consequences:
- New screens must build their fixed sizes from `uiScale()` and call
  `applyTier()` on scale changes.
- The saved `ui_scale_percent` is a user setting; it is not server-controlled.

Affected files:
`launcher/gui/LauncherWindow.*`, `launcher/core/SettingsStore.*`,
`launcher/gui/AuthView.*`, `launcher/gui/SkinView.*`, `launcher/gui/Theme.*`,
`launcher/tests/test_launcher_window.cpp`

Reversible: yes

Legal review required: no

## DECISION-018: The skin nameplate uses a system font, not the Minecraft font

Date: 2026-12-08
Status: ACCEPTED
Task branch: `feat/launcher-gui-motion-and-confirmations`

Context:
The nameplate above the 3D character is the only place that should read like
the in-game label. Shipping the Minecraft font with the launcher would copy a
third-party font asset into the product, and the repository has no documented
license decision allowing that (AGENTS.md, third-party rule). The tag still
needs a pixel-art look that survives rotation.

Decision:
- Render the name with the system `Consolas` (monospace) at a small pixel size,
  then blow it up 2× with nearest-neighbour sampling. The result is blocky and
  crisp without shipping a third-party font.
- The plate is drawn with square corners and a two-step border; the text image
  size, not the native font metrics, defines the plate so the label cannot
  bleed over the frame.
- The tag is a child of the head transform: it follows yaw (squeeze/tilt) and
  pitch (foreshorten) instead of staying screen-aligned.

Alternatives:
- The original Minecraft font: rejected without a license decision and a
  distribution notice; it would also need a separate public-source review.
- A bundled open pixel font: deferred; it would add another asset and license
  file for a purely decorative label.
- Keeping the tag screen-aligned: rejected, it detached from the rotating head.

Consequences:
- The tag is not pixel-identical to the game; it is a deliberate near-match.
- Any future font swap must keep the 2× nearest-neighbour path and the
  plate-sizing rule.

Affected files:
`launcher/gui/SkinView.cpp`, `launcher/gui/SkinView.h`,
`docs/LAUNCHER_GUI_DESIGN.md`

Reversible: yes

Legal review required: no

Amendment (2026-12-08):
The plate is no longer a child of the rotated head. At 90° yaw the squeezed
plate became unreadable, so it is drawn as a screen-aligned billboard that
keeps its width and height (`foreshorten = 1.0`) and is clamped to the top of
the head. The font, 2× nearest-neighbour upscale and plate sizing rules are
unchanged. `SkinView::restYawDegrees()` exposes the -15° rest pose for tests.

## DECISION-019: The caption bar and the news feed survive every overlay

Date: 2026-12-08
Status: ACCEPTED
Task branch: `feat/launcher-gui-motion-and-confirmations`

Context:
The settings, news and skin-editor overlays cover the whole client area, so the
title bar was pushed under them and minimize / maximize / close became dead
while a card was open. An earlier attempt hosted the overlays inside the
`QStackedWidget`, which hid them from the accessibility tree (the stack only
exposes its current page). The news overlay also needed a reliable 1 px
separator at 80% width, which Qt rich text does not draw: `<hr>` ignores
alignment and an `<table bgcolor>` row rendered 2-3 px on Windows.

Decision:
- Every overlay is a child of `centralWidget()`, not of the screen stack, and
  `m_titleBar->raise()` runs after each open. The scrim stays, the caption
  buttons stay clickable, and the overlay remains visible to assistive tech.
- Overlay motion is a 140 ms `OutCubic` fade in and a 120 ms `InCubic` fade
  out. `m_settingsOpen` is logical state (not `isVisible()`), and a
  `m_overlayFadeToken` counter stops a stale fade from hiding a panel that was
  reopened during the animation.
- Screen changes (auth ↔ hub) and theme changes dissolve through a `grab()`
  snapshot (`QLabel#themeFadeVeil`, 200/220 ms). Reduced motion makes every
  transition immediate.
- The news feed is a real widget list (`QScrollArea` + `QWidget#newsList` +
  `QVBoxLayout`), one label each for title, date and body. A separator is a
  `QFrame` fixed to 1 px, centred between two equal stretches
  (`addWidget(line, 8)` for the 80% width). The card height follows
  `m_newsList->sizeHint().height()` + 96 lp chrome, clamped to the available
  height. Today's entry shows only `HH:mm`; older entries show a short date.
- The light hub scrim drops to 25% so the daylight art reads; the overlay veil
  stays at 58% for card legibility.

Alternatives:
- A `QDialog` for the news reader: rejected, it would break the scrim/card
  pattern and the theme inheritance.
- Rich text with `<hr>`/tables: rejected after measuring 2-3 px lines that
  ignored the 80% width.
- Keeping the title bar outside the overlay (no scrim over it): it still
  looked disconnected from the dimmed hub.

Consequences:
- Overlays must be raised again if a later feature inserts a widget above
  them; the settings/news/skin-editor paths already do it.
- The fade token is the only guard against overlapping animations; new overlay
  code must bump it through `fadeOverlayIn/Out`.

Affected files:
`launcher/gui/LauncherWindow.cpp`, `launcher/gui/LauncherWindow.h`,
`launcher/gui/Theme.cpp`, `docs/LAUNCHER_GUI_DESIGN.md`

Reversible: yes

Legal review required: no

## DECISION-020: Crash reports are refused when empty or payload-looking

Date: 2026-12-08
Status: ACCEPTED (both sides)
Task branches: `feat/launcher-gui-motion-and-confirmations` (client),
`feat/server-crash-report-validation` (server)

Context:
The crash report is uploaded to a server other people operate and later shown
in an admin UI. A report with no message and no log gives the developer
nothing, and a log line can carry a shell command, a terminal escape or HTML
aimed at the reader. Opening a file picker for "view logs" also let the player
attach arbitrary files, which the report never promised.

Decision:
- `CrashReportDialog` shows only this machine's own log (launch log +
  `crash.log`, capped at 256k characters). "Napló megtekintése" toggles the
  viewer; without a log it says so instead of opening a picker.
- A report with neither a message nor a log cannot be sent: the send button
  stays disabled, and the handler refuses again with a status line.
- Before upload, `core/LogSafetyScanner` scans the log for unambiguous attack
  shapes: `cmd /c` / `powershell -enc`, `rm -rf /`, `mkfs`, `dd if=/dev/zero`,
  `/bin/sh -c` / `bash -c`, `curl … | sh`, OSC 52 / `\x1b[2J`, `<script` /
  `javascript:`, `../../../`. A hit refuses the upload, reports the rule and
  the line number, and unchecks the log so the report can still be sent.
- The server must repeat the scan on `/api/v1/crash-reports` and escape the
  log before storing or rendering it; implemented in
  `server/api/crash_report.go` (see the amendment below).

Alternatives:
- Trusting the client scan: rejected, a modified client can skip it.
- A full antivirus/heuristic engine: rejected, it would misclassify normal
  stack traces and add a heavy dependency.
- Refusing every report that contains a control character: rejected, ANSI
  colour codes are normal in logs and must pass.

Consequences:
- The scanner is a courtesy filter, not a security boundary; the server check
  remains the authoritative one.
- New payload shapes require a rule plus a test in
  `tests/test_log_safety_scanner.cpp` and `server/api/crash_report_test.go`.

Affected files:
`launcher/gui/CrashReportDialog.cpp`, `launcher/gui/CrashReportDialog.h`,
`launcher/core/LogSafetyScanner.cpp`, `launcher/core/LogSafetyScanner.h`,
`launcher/tests/test_log_safety_scanner.cpp`, `launcher/gui/Theme.cpp`,
`server/api/crash_report.go`, `server/api/crash_report_test.go`,
`docs/LAUNCHER_GUI_DESIGN.md`, `docs/API.md`, `docs/BACKLOG.md`

Reversible: yes

Legal review required: no

Amendment (2026-12-09, server side implemented):
`handleCrashReport` now mirrors the launcher's seven rule groups in
`server/api/crash_report.go` (Go RE2, so no backtracking risk) and decodes into
a fixed struct (`message`, `logs`, `machine`, `os`) instead of a free-form
map, so unknown keys never reach the log. The limits are the launcher's:
4000 runes for the message and 256k runes for the log (runes, not bytes, so
accented Hungarian logs are not rejected), with a 2 MiB request-body cap that
leaves room for JSON escaping. Responses:

| Case | Status |
|---|---|
| malformed body or wrong field type | 400 |
| no message and no log | 400 |
| message or log over its limit, or body over 2 MiB | 413 |
| a payload rule matched the log | 422 |
| accepted | 202 |

A rejection logs only `event=crash_report_rejected rule=… line=… account_id=…`;
the offending line is never echoed. An acceptance logs the sanitized fields
with `%q` (control characters removed, quotes/backslashes escaped) plus
`log_bytes` and `log_lines`.

There is still no database table or admin screen for crash reports, so
"escape before storing or rendering" has no target yet. When such a store or
view is added it must use `html/template` (auto-escaping) or
`html.EscapeString`, never string concatenation: the scanner recognizes only
unambiguous payload shapes and is not an HTML sanitizer.

## DECISION-021: Join credentials are network-bound and one account may hold only one live game session

Date: 2026-12-10
Status: accepted and implemented

The join ticket from DECISION-010 is bound to the network it was requested
from, and the backend enforces one live game connection per account. The goal
is to make a captured credential worth nothing from another location and to
close the duplication window a second simultaneous session opens.

Network binding. At issue the backend stores a coarse prefix (`/24` IPv4, `/64`
IPv6) and, when a geo database is installed, the country. At spend the proxy
sends the player's address and the backend accepts `Exact`, `SamePrefix`,
`SameRegion` and `SameCountry`; anything else is refused. Only the prefix is
stored, never the exact address, so the database is not a location log.

Geo data. The optional country half uses DB-IP IP to City Lite under CC BY 4.0:
free, no registration, directly downloadable, monthly. GeoLite2 was rejected
because it requires an account and its EULA restricts redistribution. The file
is not committed; the attribution "IP Geolocation by DB-IP" is a licence
condition and is documented in `docs/NETWORK_BINDING.md`. An unreadable
configured file is a fatal startup error rather than a silent fallback to
prefix-only.

Single session. `player_presence` is a 20-second lease keyed by a random
per-connection id. A live lease is only displaced by a ticket that carries the
player's explicit `takeover` consent, and takeovers are budgeted at five per ten
minutes to stop two clients from kicking each other in a loop. The displaced
connection learns it lost the account on its next heartbeat and is disconnected
by the proxy. Check-and-act runs in one transaction with `_txlock=immediate`.

Refresh reuse. A rotated-away refresh digest is remembered; presenting it again
revokes the whole session, and rotation is conditional on the presented digest
so two concurrent refreshes cannot both succeed.

Consequences. An honest IP change costs at most one extra Play press: the refused
ticket is burned, a fresh one is minted from the current network, and the player
sees a clear message in between. The launcher asks before displacing a session
and styles the confirm button as destructive (red). A crashed proxy frees its
account after 20 seconds. The country level is a usability improvement and is
never treated as a hard security boundary.

Legal review required: yes for the DB-IP attribution, which must be shown by any
deployment that uses the database. The database file itself must not be
redistributed from this repository.

## DECISION-022: One instance per server, provisioned from a signed descriptor; client integrity reports are tripwires

Date: 2026-12-10
Status: accepted; instance creation, manifest composition and the local
integrity core are implemented, the in-game reporter and Java provisioning are
specified in `docs/INSTANCE_PROVISIONING.md`.

The launcher creates exactly one game instance per server id from
`/api/v1/launcher/config`. The id is the directory name and is validated as
`^[a-z0-9][a-z0-9_-]{0,63}$` before use. Minecraft libraries, the client jar and
assets come from Mojang piston-meta; the loader profile from meta.fabricmc.net.
Those are the canonical distribution channels, so no game code is redistributed
by this repository. Mods and server configs come from Modrinth or CurseForge
when available, then an owner GitHub release, then the backend file host. Every
artifact carries a pinned SHA-256 (Mojang artifacts use their SHA-1) and is
verified before activation.

The server publishes a signed instance descriptor (HMAC-SHA256 with
`AUTH_INSTANCE_SIGNING_KEY`, monotonic revision). The manifest is the desired
state; a removed protected file is deleted, and an extra jar in `mods/` is a
finding rather than a launch input.

Integrity cannot rely on file name, size or mtime: a modified jar can be renamed
and its metadata copied. The launcher therefore compares full-file SHA-256 plus a
ZIP central-directory content digest (sorted entry name, uncompressed size,
CRC-32, method). Identical content repacked produces the same content digest;
modified content changes it, and a forged central-directory CRC makes the jar
unloadable.

The client is never the final authority. All client reports are tripwires. The
backend rate-limits and bounds them, stores only changed snapshots or findings,
and the proxy plus server-side gameplay checks decide enforcement. Ghost clients
and OS-level automation are explicitly out of scope for the jar check and are
addressed by server-side behavioural signals.

Player-tunable settings live in a server-provided permission table. Render
distance, simulation distance, FOV, GUI scale, keybinds, audio and language stay
adjustable (render/simulation distance within a server bound); locked keys such
as gamma above 1.0 produce a tripwire event. The table is data, not launcher
code, so a policy change does not need a new binary.

Consequences: a first Play press may take longer while the instance is
provisioned; an offline launch keeps the last activated state and never
downgrades; a signature or hash failure leaves the previous instance intact. The
integrity check is cheap by construction (central directory reads, sampled
in-game re-hashes, batched reports), so 100 players do not create server load:
about 3.3 requests per second in total at the 30-second cadence.

Legal review required: no new third-party code. Modrinth and CurseForge are used
through their public APIs only; their terms of use must be respected by the
deployment, and the CurseForge API key stays server-side. Mojang and Fabric
artifacts are downloaded, not redistributed, by this repository.
