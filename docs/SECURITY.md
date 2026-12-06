# Security

This document summarizes the hardening applied to the Minecraft Launcher ecosystem
and how to report a vulnerability.

## Principles

- The client is never the final security authority. Server-side authorization is
  authoritative.
- Never trust client-supplied identity, metadata, or headers (X-Forwarded-For is
  ignored unless `AUTH_TRUST_PROXY` is set).
- Admin access has two credentials with different meaning (DECISION-012):
  - `X-Admin-Token` is the shared deployment credential. It is a superuser and
    is not permission-checked. Treat it as root.
  - A bearer token for an account holding `admin.access`. That account must also
    hold the specific permission each route declares in
    `server/api/admin_routes.go`.
- A user admin without the route's permission receives `403` with
  `{"error":"insufficient permissions","code":"permission_denied","permission":"..."}`.
  `401` means "not signed in"; `403` means "signed in, not allowed".
- The route -> permission map is a single table. `mountAdminRoutes` panics on an
  admin route with no permission, so a new route cannot fall back to allow.
- The ten permission names are shared with the admin UI
  (`server/web/static/assets/js/core/permissions.js`): `admin.access`,
  `accounts.view`, `accounts.delete`, `players.ban`, `players.kick`,
  `players.mute`, `skins.approve`, `roles.assign`, `server.manage`,
  `audit.view`. The UI is presentation; the backend is the authority.

## Hardening in place

- Passwords: bcrypt (cost 12).
- Sessions: short-lived access tokens + refresh tokens, device binding.
- HWID/IP bans enforced server-side.
- Skin uploads: size cap, dimension allow-list, PNG re-encode (strips metadata),
  decompression-bomb guard (header decoded before full decode).
- Rate limiting: per-IP token bucket, per-username login limiter, per-account
  skin upload limit.
- Anti-bot: honeypot field `website`, per-username sliding window, sanitized
  `X-Request-Id`.
- Account & skin approval workflows (admin-gated).
- CAPTCHA: Cloudflare Turnstile (config-gated; dev mode when secret unset) OR
  ALTCHA (self-hosted alternative).
- Tripwires: persisted anomaly events + admin review endpoint.
- Security headers: X-Content-Type-Options, X-Frame-Options, Referrer-Policy,
  Cache-Control: no-store, Content-Security-Policy.
- Update manifest: HMAC-SHA256 signature verification in launcher + backend.
- SQL: parameterized queries throughout; no string concatenation in queries.
- Path traversal: skin ids validated against `^[A-Za-z0-9_-]{1,128}$`.

## Reporting

Open an issue or contact the maintainer. Do not post exploit details publicly.
Secrets must never be committed; use environment variables / Sites Secrets.
EOF
echo created