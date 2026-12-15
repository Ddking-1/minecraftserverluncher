# BACKEND API

Reference for the project-owned Go + SQLite auth backend (`server/`). All
responses are JSON. Unless stated otherwise, request bodies must be JSON objects
capped at 1 MiB.

Base path: `/api/v1`.

## Authentication

Protected endpoints expect a bearer access token:

```
Authorization: Bearer <access_token>
```

Access tokens are short-lived (default 15 minutes). Refresh tokens establish a
session and are capped at 30 days. Tokens are opaque; only their SHA-256
digests are stored server-side.

## Rate limiting

All route groups are rate limited per client IP (token bucket, default 60
requests/minute, configurable with `AUTH_RATE_LIMIT_PER_MINUTE`). The limiter
keys on the TCP peer address unless `AUTH_TRUST_PROXY` is enabled; only then
are `X-Forwarded-For` / `X-Real-IP` honoured. Exceeding the limit returns
`429 Too Many Requests` with `Retry-After`.

## Auth endpoints

### POST /api/v1/auth/register

Creates an account and a session.

Request:
```json
{ "username": "player1", "password": "supersecret", "device_id": "dev-1", "device_name": "Desktop",
  "display_name": "Kovács István", "email": "player@example.com" }
```
- `username`: 3-32 chars, `[A-Za-z0-9_-]`.
- `password`: minimum 8 chars.
- `display_name` (optional): 2-64 characters. Stored for the launcher hub.
- `email` (optional): a valid address, at most 254 characters. Throwaway
  domains are refused and the address is unique case-insensitively. The web
  form does not send it; the launcher always does.

Responses:
- `201 Created` — token response (below).
- `400 Bad Request` — invalid username/password/display name/e-mail, or a
  temporary e-mail provider.
- `409 Conflict` — username or e-mail already taken.

### POST /api/v1/auth/login

Request:
```json
{ "username": "player1", "password": "supersecret", "device_id": "dev-1", "device_name": "Desktop" }
```
- `username` accepts the account name **or** the registered e-mail address; an
  identifier containing `@` is looked up as an e-mail. Unknown identifier and
  wrong password stay indistinguishable (one 401, dummy bcrypt comparison).

Responses:
- `200 OK` — token response.
- `401 Unauthorized` — invalid credentials (unknown user and bad password are
  indistinguishable).
- `403 Forbidden` — account or hardware is banned.

### GET /api/v1/launcher/config

Public. The server list, banner, background, accent pair, play-button label,
extra links, hub cards and minimum launcher version. Served from the JSON file
named by `AUTH_LAUNCHER_CONFIG` (an unset path returns an empty list and the
launcher keeps its built-in default theme).

```json
{
  "servers": [
    {
      "id": "sajat-szerver",
      "display_name": "Saját Szerver",
      "banner_url": "https://cdn.example.com/banner.png",
      "background": { "light": "https://…", "dark": "https://…", "blur": 16, "scrim": 72 },
      "theme": { "accent_fill": "#276B4C", "on_accent": "#FFFFFF" },
      "play_button": { "label": "JÁTÉK INDÍTÁSA", "texture": null },
      "links": [ { "id": "shop", "label": "Bolt", "icon": "cart", "url": "https://…" } ],
      "cards": [ { "id": "status", "type": "server_status" } ],
      "min_launcher_version": "1.4.0"
    }
  ]
}
```

Rules: unknown fields are ignored; assets and links must be `https://` (plain
`http://` only for loopback development); only `accent_fill` and `on_accent` may
override a token; blur is clamped to 0-24 and scrim to 0-100; at most 20 servers
and 8 links are served. A broken file answers `500` so the failure is visible
instead of silently serving an empty list. The response is cacheable for 60
seconds.

### GET /api/v1/launcher/servers/{id}/instance

Public. The signed desired state of one server's game instance: component
versions (Minecraft, Fabric loader, Java major), the mod jars with their
SHA-256 and optional ZIP content digest, the protected server files, and the
permission table. This is what the launcher provisions and verifies against;
see `docs/INSTANCE_PROVISIONING.md`.

```json
{
  "instance": {
    "id": "local-dev",
    "display_name": "Helyi Fejlesztői Szerver",
    "revision": 3,
    "min_launcher_version": "0.9.0",
    "components": {
      "minecraft": "1.21.11",
      "fabric_loader": "0.19.2",
      "java": { "major": 21, "vendor": "temurin" }
    },
    "mods": [
      {
        "id": "launcher-join-ticket",
        "filename": "launcher-join-ticket-0.1.0.jar",
        "sha256": "<64 hex>",
        "content_digest": "<64 hex, optional>",
        "size": 48213,
        "source": { "kind": "github", "project": "…", "version": "0.1.0", "url": "https://…" },
        "required": true
      }
    ],
    "files": [
      {
        "path": "config/server-rules.toml",
        "sha256": "<64 hex>",
        "size": 312,
        "protected": true,
        "source": { "kind": "backend" }
      }
    ],
    "permissions": {
      "tunable": ["render_distance", "fov", "…"],
      "bounded": { "render_distance": { "min": 2, "max": 32 } },
      "locked": ["gamma", "entity_reach", "hitbox_scale"],
      "tripwire": ["gamma", "fov"]
    },
    "signature": "<64 hex HMAC-SHA256>",
    "key_id": "default"
  }
}
```

- The descriptor is served only for a server present in the public launcher
  config; a stale file cannot resurrect a removed server.
- The id must match `^[a-z0-9][a-z0-9_-]{0,63}$`; the on-disk file name is
  `AUTH_INSTANCE_CONFIG_DIR/<id>.json` and the path is authoritative over the
  `id` field inside the file.
- `signature` is HMAC-SHA256 over the descriptor without `signature`/`key_id`,
  keyed by `AUTH_INSTANCE_SIGNING_KEY`. A mismatch is rejected by the launcher.
- A missing descriptor answers `404`; an unconfigured or partially configured
  deployment answers `503` (startup already refuses a half-configured setup).
  An invalid descriptor file answers `500` and is logged, never served
  partially. `Cache-Control: no-store` — a stale manifest would delay a forced
  update.

### POST /api/v1/integrity/report

Bearer-token endpoint. A running instance reports what it observed: per-mod
`state` (`ok`, `modified`, `missing`, `extra`, `unreadable`) with full-file
SHA-256 and ZIP content digest, the classified settings (`tunable`,
`bounded_violation`, `locked`), and a list of findings. The report is a
**tripwire**, never a verdict — any code in the game process can fake it.

```json
{
  "instance_id": "local-dev",
  "revision": 3,
  "reporter": "launcher",
  "session_id": "optional opaque id",
  "snapshot_digest": "<64 hex>",
  "mods": [ { "filename": "a.jar", "sha256": "<64 hex>", "content_digest": "<64 hex>", "size": 10, "state": "ok" } ],
  "settings": [ { "key": "render_distance", "value": "24", "class": "tunable" } ],
  "findings": [ { "kind": "extra_mod", "detail": "b.jar" } ],
  "observed_at": 1765363200000
}
```

Response: `{ "accepted": true, "changed": bool, "stored": bool,
"report_count": int }`. Only the first report per `(account, instance)` and a
report whose `snapshot_digest` changed write a new snapshot; a repeat bumps
`report_count`. Findings become tripwire events only when the snapshot changed
(and at most 8 per change), so a client cannot fill the table on a heartbeat.

Budget: one report per 30 s per account, at most 40 per 10 minutes; over that
the server answers `429` with `Retry-After`. Payload limits (256 KiB body,
256 mods, 64 settings, 32 findings) are enforced by rejection, not truncation.
A malformed or over-limit payload answers `422` / `413`.

### POST /api/v1/auth/refresh

Request:
```json
{ "refresh_token": "<token>" }
```
Responses:
- `200 OK` — token response with a fresh access token.
- `401 Unauthorized` — invalid or expired refresh token.

### POST /api/v1/auth/logout

Revokes the session identified by the refresh token. Idempotent.

Request:
```json
{ "refresh_token": "<token>" }
```
Response: `200 OK` `{ "status": "ok" }`.

### POST /api/v1/auth/logout-all

Requires a bearer access token. Revokes every session for the account.

Response: `200 OK` `{ "status": "ok" }`.

## Account endpoints

### GET /api/v1/account/me

Requires bearer auth. Returns the current account profile.

Response `200 OK`:
```json
{ "id": 1, "username": "player1", "display_name": "Kovács István",
  "email": "player@example.com", "admin": false,
  "created_at": "2026-01-01T00:00:00Z" }
```
- `display_name` and `email` are empty for accounts created before the fields
  existed or through the web form.
- `admin` says whether the account holds `admin.access`. It is for showing or
  hiding the settings "Admin" card only; every admin action is still authorised
  by the backend.

### POST /api/v1/account/password

Requires bearer auth. Changes the password and revokes all sessions.

Request:
```json
{ "current_password": "supersecret", "new_password": "newsecret1" }
```
Responses:
- `200 OK` `{ "status": "password changed" }`
- `400 Bad Request` — new password too short.
- `401 Unauthorized` — current password incorrect.

### GET /api/v1/account/sessions

Requires bearer auth. Lists the account's sessions, newest first.

Response `200 OK`:
```json
{ "sessions": [
  { "id": 2, "device_id": 0, "revoked": false,
    "created_at": "...", "last_used_at": "...", "refresh_expires_at": "..." }
] }
```

### POST /api/v1/account/sessions/revoke

Requires bearer auth. Revokes one of the caller's sessions.

Request:
```json
{ "session_id": 2 }
```
Responses:
- `200 OK` `{ "status": "revoked" }`
- `403 Forbidden` — the session belongs to another account.
- `404 Not Found` — unknown session id.

## Crash report endpoint

### POST /api/v1/crash-reports

Requires bearer auth. The launcher sends a player-written message and, when
attached, a copy of its own log. The endpoint is best-effort: a log write
failure does not fail the request, but the payload is validated first.

Request:
```json
{
  "message": "…",
  "logs": "…",
  "machine": "PC-NAME",
  "os": "Windows 11 …"
}
```
Unknown fields are ignored (the handler decodes into a fixed struct).

Limits: message ≤ 4000 runes, `logs` ≤ 256k runes, request body ≤ 2 MiB.

Responses:
- `202 Accepted` `{ "status": "accepted" }`
- `400 Bad Request` — malformed body, wrong field type, or no message and no log.
- `413 Request Entity Too Large` — a field or the body exceeds its limit.
- `422 Unprocessable Entity` — the log matches an attack-payload rule
  (`cmd /c`, `powershell -enc`, `rm -rf /`, `mkfs`, `dd if=/dev/zero`,
  `/bin/sh -c`, `bash -c`, `curl … | sh`, OSC 52 / screen clear,
  `<script` / `javascript:`, `../../../`). The offending line is not logged.

## Token response

```json
{
  "access_token": "<opaque>",
  "refresh_token": "<opaque>",
  "token_type": "Bearer",
  "expires_in": 900
}
```

## Join ticket and presence endpoints

Bearer-token endpoints:

- `POST /api/v1/join-ticket` — mint a single-use ticket. Body:
  `{ "takeover": bool }` (optional; `true` only after the player explicitly
  agreed to close an existing session). Response:
  `{ "ticket", "username", "expires_in" }`. The ticket is bound to the
  account, the username, the requesting network and, when a geo database is
  installed, the country.
- `GET /api/v1/presence` — whether the account is already in game. Response:
  `{ "in_game": bool, "server_name"?: string, "since"?: string,
  "switches_remaining": int }`. An expired lease reads as `in_game: false`.

Proxy endpoints, gated by `X-Admin-Token` and called by the Velocity plugin:

- `POST /api/v1/proxy/join` — spend a ticket. Body:
  `{ "ticket", "username", "address", "connection_id", "server_name" }`.
  `address` is the **player's** address as the proxy observed it; the backend's
  own `RemoteAddr` is the proxy and cannot be used. A denial carries a
  machine-readable `code`: `network_changed`, `network_unverified`,
  `session_active` or `switch_limit`. Success:
  `{ "status": "ok", "switches_remaining": int }`.
- `POST /api/v1/proxy/presence/heartbeat` — body
  `{ "connection_id", "server_name" }`; answer `{ "status": "ok" }` or
  `{ "status": "displaced" }`. `displaced` means another connection took the
  account over and this one must be disconnected.
- `POST /api/v1/proxy/presence/release` — body `{ "connection_id" }`; drops the
  claim when its connection ends. A release from a connection that no longer
  holds the claim is a no-op.

See `docs/NETWORK_BINDING.md` for the ladder, the lease model and the geo
database.

Admin endpoints are disabled (return `404`) unless `AUTH_ADMIN_TOKEN` is
configured. Requests must present the token in the `X-Admin-Token` header,
compared in constant time.

### POST /api/admin/hwid/ban

Request: `{ "device_id": "<hwid>" }`. Response: `200 OK`.

### POST /api/admin/hwid/unban

Request: `{ "device_id": "<hwid>" }`. Response: `200 OK`.

### GET /api/admin/hwid/bans

Response `200 OK`: `{ "bans": ["<hwid>", ...] }`.

### POST /api/server/start

Administrative server-start hook. Disabled unless `AUTH_ADMIN_TOKEN` is set.
Runs the configured Pterodactyl control script with a 30s timeout and never
returns command output to the client.

## Skin endpoints

All skin endpoints require a bearer access token.

Account-scoped named skins (variant is a user-chosen name, e.g. `default`):

| Method | Path | Purpose |
|--------|------|---------|
| PUT | `/api/v1/skins/{variant}` | Upload/replace a named skin (PNG or JPEG, 64x64 or 64x32, max 1 MiB, max 2 uploads / 3h). |
| GET | `/api/v1/skins` | List the authenticated account's skins. |
| GET | `/api/v1/skins/{account}/{variant}` | Fetch another account's named skin. |
| DELETE | `/api/v1/skins/{variant}` | Delete own named skin. |
| POST | `/api/v1/skins/upload/{variant}` | Async upload: `202 Accepted` + `task_id`. |

Processed skin files (immutable PNG plus derived 64x64 head avatar). Ids are
`<accountID>-<uuid>`; delete and activate are owner-only and answer 404 for
other accounts:

| Method | Path | Purpose |
|--------|------|---------|
| POST | `/api/v1/skin-files` | Multipart upload; field name `skin`. Returns `skin_id` and `avatar_url`. |
| GET | `/api/v1/skin-files/{id}` | Raw processed PNG. |
| GET | `/api/v1/skin-files/{id}/avatar` | 64x64 avatar PNG (face + hat overlay composited). |
| DELETE | `/api/v1/skin-files/{id}` | Delete the file and avatar (owner only). |
| POST | `/api/v1/skin-files/{id}/active` | Mark a recent skin as active (owner only, rate limited). |

Async task status: `GET /api/v1/tasks/{id}` (only the account that created the
task can read it).

## Operational endpoints

### GET /healthz

Liveness. Always `200 OK` `{ "status": "ok" }` while the process is running.

### GET /readyz

Readiness. Pings the database. `200 OK` `{ "status": "ready" }` when reachable,
`503 Service Unavailable` otherwise.

## Error format

```json
{ "error": "human-readable message" }
```

## Security headers

Every response includes `X-Content-Type-Options: nosniff`,
`X-Frame-Options: DENY`, `Cache-Control: no-store` and
`Referrer-Policy: no-referrer`.
