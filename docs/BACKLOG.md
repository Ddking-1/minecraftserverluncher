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
    **DONE (2026-12-15, `fix/skin-route-traversal`):** covered by route tests
    only, no product code changed. `server/api/skin_files_route_test.go` proves
    the authenticated read routes reject synthetic invalid ids (traversal and
    malformed shapes) and answer an exact 404 for an absent but valid id.
    Verified with `go -C server test -count=1 ./api -run '^TestSkinFile'` -> ok.
    A7 is next.
A7. Rate-limit verification: confirm login + register + upload + tripwire
    endpoints are all covered; add missing ones.
    **DONE (2026-12-15, `test/route-rate-limit-coverage`):** covered by route
    tests only, no product code changed. `server/api/ratelimit_test.go`
    (`TestRateLimitRouteCoverage`) drives login, register, skin PUT, skin upload,
    skin-file upload, integrity report and admin tripwires through the real
    `Handler()` with a fresh single-unit limiter per subtest: the first request
    passes the limiter, the second returns 429 with `Retry-After`. The admin
    route answers the deliberate 404 gate (no admin token configured), which is
    still past the limiter. Verified with
    `go -C server test -count=1 ./api -run 'RateLimit'` -> ok.
    A8 is next.
A8. CSRF: admin web UI uses bearer/token in headers (not cookies) → no CSRF
    needed, but document it. Add SameSite/secure notes for any future cookies.
    **DONE (2026-12-15, `docs/admin-csrf-boundary`):** documentation only, no
    product code changed. `docs/SECURITY.md` now records the admin CSRF
    boundary: `resolveAdminCaller` (`server/api/admin.go`) accepts only the
    `X-Admin-Token` or `Authorization: Bearer` header (never cookies), and
    `admin-real.js` sends the token explicitly in headers. It also documents the
    same-origin/restrictive CORS posture (no backend CORS headers; allow-list
    only at the proxy, never `*` or credentialed CORS for admin) and the rules
    for any future cookie auth (`Secure`, `HttpOnly`, appropriate `SameSite`,
    plus CSRF protection on mutations). Verified with `git diff --check` -> ok.
    A9 is next.
A9. Secret hygiene: ensure `.env`/`.dev.vars`/secret files are gitignored;
    verify no secrets in repo history (scan).
    **PARTIAL 2026-12-15 (`chore/secret-hygiene`), NOT DONE:** the ignore half
    is verified — `git check-ignore` accepts the root and `server/` `.env`,
    `.dev.vars` and `runner.env`, and `git ls-files` finds none of them tracked.
    The history scan is incomplete: Gitleaks v8.24.3, run locally and redacted,
    `git --all` covered 305 commits and reported 14 matches across 3 commits
    (4 generic-api-key, 1 curl-auth-header, 9 jwt). Whether those are false
    positives or real credentials is NOT confirmed, and no history rewrite is
    authorized. Remaining owner task: review the 14 matches and rotate/revoke
    any real credential as routine hygiene. Matched files and values are
    deliberately not reproduced here. Next independent item: B1; A11 real
    client/server E2E stays separately outstanding.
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

## B. Stability / correctness (applying now)

B1. Image decode error paths return 4xx not 5xx.
    **DONE (2026-12-15, `test/skin-decode-client-errors`):** synthetic truncated
    PNG fixtures added to the existing skin API tests. `server/api/skins_test.go`
    (`TestSkinUploadRejectsTruncatedImage`) proves `PUT /api/v1/skins/{variant}`
    answers 400/415; `server/api/skin_files_route_test.go`
    (`TestSkinFileUploadRejectsTruncatedImage`) proves `POST /api/v1/skin-files`
    answers 400; `server/api/queue_handlers_test.go`
    (`TestAsyncSkinTruncatedImageFailsJob`) proves the async route stays 202 and
    the worker marks the job `failed`. The tests exposed a real gap: a PNG
    truncated after IHDR passed `SniffImage` and was stored with 200. Fixed
    minimally: `server/auth/image.go` adds `ValidateImage` (full decode after
    `SniffImage` + `ValidSkinDimensions`), called by `handleUploadSkin`
    (`server/api/skins.go`, 400) and the async worker (`server/api/router.go`,
    job `failed`). Storage error mapping, upload limits, auth checks and the
    async 202/poll contract are unchanged. Verified with
    `go -C server test -count=1 ./api` -> ok. B2 is next.
B2. Idempotent shutdown of rate-limiter cleanup goroutine (already done) —
    verify in tests.
    **DONE (2026-12-15, `test/rate-limiter-shutdown`):** covered by tests only,
    no product code changed. `server/api/ratelimit_test.go`
    `TestRateLimiterStopIsIdempotentAndConcurrent` proves `RateLimiter.Stop`
    can be called repeatedly and concurrently without panics or blocking, and
    that the `cleanupDone` shutdown signal is closed (the goroutine exits on
    that signal; the test does not assert a deterministic goroutine join).
    Verified with `go -C server test -count=20 ./api -run
    '^TestRateLimiterStop'` -> ok. B3 is next.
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