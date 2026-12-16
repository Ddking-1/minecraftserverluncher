# Backlog — Minecraft Launcher Ecosystem

Last updated: 2026-12-06. Created for review while the user is away.

The user should delete or annotate lines they do NOT want. Everything not
rejected will be implemented in order, one item per commit, with tests and a
push. Items are grouped by risk; security/quality items are applied first.

## A. Security

Status as of 2026-12-06: A1, A2, A4, A5 verified already done; A3 is a real,
unfixed gap (see the measurement under A3). A6–A9 not re-measured today.

A1. XSS hardening in the admin UI — replace `innerHTML` table rendering with
    safe DOM construction / escaping for API-derived fields (usernames, skin
    ids, tripwire details).
    **DONE (verified 2026-12-06):** the served UI is
    `server/web/static/assets/js/views/admin.js`; it uses the `esc()` helper
    (34 uses in `admin.js`, 13 in `players.js`) and no unescaped API field was
    found. The old `web/static/admin.html` at the repo root is served by nothing
    and should be deleted (see `docs/PROJECT_STATUS.md` §2G), which would remove
    the confusing duplicate that this item originally referred to.
A2. Decompression-bomb guard in `server/skins/processor.go` — call
    `image.DecodeConfig` and reject oversized dimensions BEFORE full decode in
    both `ProcessSkin` and `ExtractAvatarHead`.
    **DONE (verified 2026-12-06):** `DecodeConfig` runs before the full decode at
    `processor.go:251` and `:351`.
A3. ~~Ensure admin endpoints enforce `RequirePermission("admin")` in addition to
    `adminAuthorized` (finer-grained, per-user RBAC), while keeping the shared
    token path working.~~ **DONE 2026-12-06** on
    `fix/admin-permission-enforcement`: per-route permissions from the explicit
    table in `server/api/admin_routes.go`; a route with an empty permission panics
    at mount time. The shared token is kept as the deployment superuser
    (DECISION-012), so the token path still works as before while bearer admins
    are now checked per action. Verified independently by the supervisor:
    `go build`/`go vet` exit 0, `go test -count=1 ./...` all 10 packages `ok`,
    and the admin route set is identical to master's 33 routes.
A4. Add a Content-Security-Policy + X-Frame-Options + X-Content-Type-Options
    header middleware for served web assets.
    **DONE (verified 2026-12-06):** present at `server/api/middleware.go:86-90`.
A5. Sanitize `X-Request-Id` (already done) — verify no other header is
    trusted for identity (X-Forwarded-For gated behind `AUTH_TRUST_PROXY`).
    **DONE (verified 2026-12-06):** `TrustProxy` is documented and defaults to
    off; no other identity header is trusted.
A6. Skin file route: add explicit traversal test + ensure 404 (not 500) on
    missing id.
A7. Rate-limit verification: confirm login + register + upload + tripwire
    endpoints are all covered; add missing ones.
A8. CSRF: admin web UI uses bearer/token in headers (not cookies) → no CSRF
    needed, but document it. Add SameSite/secure notes for any future cookies.
A9. Secret hygiene: ensure `.env`/`.dev.vars`/secret files are gitignored;
    verify no secrets in repo history (scan).
A10. Server-side crash-report validation — **DONE (2026-12-09)**:
    `server/api/crash_report.go` repeats the launcher's scanner rules on the
    incoming `logs` string (shell commands, OSC 52 / screen-clear escapes,
    `<script` / `javascript:`, path traversal), caps the message at 4000 and
    the log at 256k runes, and rejects oversized bodies with 413. A fixed
    payload struct drops unknown keys; an unsafe log returns 422 and its line
    is never written to the server log. Tests: `server/api/crash_report_test.go`.
    Escape-on-render remains a requirement for the future crash-report store /
    admin view (none exists yet); it must use `html/template` or
    `html.EscapeString`, never concatenation. See DECISION-020.
A11. Join-ticket transport (DECISION-010) — **DONE (2026-12-09, unit-tested,
    not yet proven end to end)**: `join_tickets` table + issue/consume helpers
    (`server/database/join_tickets.go`), `POST /api/v1/join-ticket` (bearer) and
    `POST /api/v1/proxy/join` (admin token), the Velocity login-phase query
    (`PreLoginEvent` + `LoginPhaseConnection.sendLoginPluginMessage`), a Fabric
    1.21.11 client mod (`client-mod/`) and the launcher handoff writer
    (`launcher/core/JoinTicketHandoff`). A ticket is bound to account id,
    username and a two-minute expiry, and is spent by one conditional UPDATE,
    so replay and wrong-name use are denied.
    **Still needed**: a real Velocity instance and a real game client to observe
    the login query end to end; nothing on this machine provides either. The
    legacy `POST /api/v1/proxy/auth` stays for proxies that have not been
    upgraded.
    **E2E status (2026-12-16, `test/join-ticket-transport-e2e`): BLOCKED / NOT
    RUN.** Targeted probes found Java 25 (Microsoft OpenJDK 25.0.5.1) and the
    `.minecraft` and `MinecraftServerLauncher` directories, but
    `%APPDATA%\.minecraft` is empty (no `versions/`, `mods/`, `libraries/`),
    there are no Minecraft version, Fabric loader or mod jars, the launcher
    appdata has no `instances/`, `versions/` or `runtime/` directories, no
    Velocity proxy distribution is present, and there is no `java`/`javaw`
    process or listener on 25565/25566/25577/8089. The previously built plugin
    jar (`velocity/build/libs/minecraftserverlauncher-velocity-0.1.0.jar`) and
    client-mod jar (`client-mod/build/libs/launcher-join-ticket-0.1.0.jar`)
    exist in the repo, but nothing can load them. No download/install was
    attempted and no substitute E2E was fabricated. **Smallest manual steps for
    a later real run:** (1) place a Velocity 4.2+ proxy distribution with the
    built plugin jar in `plugins/`, configured for the backend URL and admin
    token; (2) prepare one Minecraft 1.21.11 + Fabric 0.19.2 instance with the
    client-mod jar and Fabric API in `mods/`; (3) start the backend with a
    join-ticket signing/admin config; (4) launch through the launcher with a
    logged-in test account and observe the login-phase query, accept, replay
    denial and wrong-name denial. **Feasible checks run instead (unit/integration
    only, NOT real E2E):** Go join-ticket API tests pass (10 join/proxy tests,
    `go test ./api -run 'JoinTicket|ProxyJoin|ProxyAuth'`); Go database
    join-ticket tests pass (6 tests, `go test ./database -run JoinTicket`);
    launcher CTest `join_ticket_handoff` passes (1/1); `client-mod` offline
    tests pass (4/4); `velocity` offline tests 18/20 pass with 2 pre-existing
    failures in `BackendAuthClientTest` (the 2-arg `validateJoinTicket` overload
    now rejects empty `connectionId` before HTTP, so the loopback expectations
    never run).

## B. Stability / correctness (applying now)

B1. Image decode error paths return 4xx not 5xx.
B2. Idempotent shutdown of rate-limiter cleanup goroutine (already done) —
    verify in tests.
B3. Async queue: bounded result retention (already done) — add metric.
B4. Launcher: null-pointer guards in SkinPreviewWidget (already done).
B5. Update manifest HMAC verification end-to-end test.

## C. Feature candidates (PENDING USER APPROVAL — NOT applied yet)

These come from research on what users value in Minecraft launchers
(Prism/MultiMC/GDLauncher/SKLauncher comparisons). Filtered against the
project philosophy: secure, closed, fast, easy for any user.

C1. Auto-detect and assign Java per instance (already partially: JavaDetector).
    Finish: per-instance Java path override + version mismatch warning.
C2. Crash log viewer inside the launcher (color-coded, tail last N lines) —
    easy for users, no security impact. HIGH value.
C3. Instance isolation (already) + "duplicate instance" action.
C4. Modpack import from a TRUSTED/curated source only (not arbitrary
    internet downloads) — to keep "closed". Could be a server-hosted modpack
    manifest endpoint. MEDIUM value, MEDIUM risk.
C5. One-click skin apply from launcher (already wired) — polish UX.
C6. Delta updates for launcher (UpdateManager exists) — wire into startup.
C7. RAM preset profiles (Low/Medium/High) instead of raw MB input.
C8. Offline mode: launch last-played version without network (if cached).
C9. News/changelog panel from backend (low priority, adds network).
C10. Multi-language UI (i18n) — only if requested.

## D. Documentation / ops (applying now)

D1. Update docs/AI_CONTEXT, WORK_STATE, PROGRESS, CHANGELOG per batch.
D2. Add a `docs/SECURITY.md` summarizing hardening + how to report.
D3. Add a simple health/readiness endpoint doc.

## E. Explicitly NOT doing (conflicts with philosophy)

- Cracked / offline-account login (violates "secure, closed").
- Arbitrary mod downloads from untrusted CDNs (violates "closed").
- Telemetry / analytics (violates privacy + "fast").
- Heavy web browser embedded in launcher (violates "fast/lightweight").

## Manual user actions still required

- CAPTCHA keys (Turnstile or ALTCHA swap) — see prior report.
- Admin role grant for at least one account.
- Qt toolchain to build/test the C++ launcher (blocked here).
EOF
echo created