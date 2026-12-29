# Lite backend

Small single-binary launcher backend for one Minecraft server. No web site, no
external dependencies (Go standard library only).

## What it does

- `POST /api/v1/auth/register`, `/login`, `/refresh`, `/logout`, `/logout-all`
  — username + password accounts (display name and e-mail are optional).
- `GET /api/v1/account/me` — display name for the hub.
- `GET /api/v1/launcher/config` — server id, name, address (host:port),
  Minecraft version, Fabric loader version and Java major.
- `GET /api/v1/launcher/servers/{id}/instance` — manifest of the instance
  directory (`mods/`, `config/`, ...) with SHA-256 hashes and download URLs.
- `GET /files/{id}/{path}` — the instance files.
- `GET /api/v1/presence` — always `in_game: false` (no presence tracking).
- `POST /api/v1/join-ticket` (Bearer access token) — issues a real single-use
  join ticket for the account: stored in `state.json` under `join_tickets`
  keyed by the hex SHA-256 of the ticket (never the clear ticket), fields
  `user`, `username`, `network`, `expires`; TTL 120 s; one live ticket per
  account (a reissue deletes the earlier one); bound to the launcher's coarse
  network (`/24` IPv4 or `/64` IPv6, taken from the last `X-Forwarded-For` hop
  appended by the TLS proxy, else the TCP peer; loopback/unspecified/
  multicast/link-local makes the ticket unspendable). Response
  `{ticket, username, expires_in}` with `Cache-Control: no-store`.
- `POST /api/v1/gate/join` — called by the server-side Fabric join-gate mod
  (`server-gate/`, `launcher-join-gate`) during Minecraft login. Header
  `X-Gate-Token` is compared in constant time with `gate.token` from
  `config.json` (missing/wrong → `401 unauthorized`; empty token →
  `503 {"status":"denied","code":"gate_unconfigured"}`). Body
  `{ticket, username, address, connection_id}`; answer is
  `200 {"status":"ok"}` or `200 {"status":"denied","code":"..."}` with codes
  `invalid_ticket`, `network_unverified`, `network_changed`,
  `gate_unconfigured`. The ticket is burned as soon as it matches the
  username and is unexpired, before the network is checked; a wrong username
  does not burn it. Allowed network: same `/24` (v4) / `/64` (v6), or the same
  `/16` (v4) / `/48` (v6) carrier region. Logs: `join-ticket: issued for
  <user> from <net> (valid 2m0s)`, `gate: allowed <user> from <net>`,
  `gate: denied <user> from <net> (<code>)`, `gate: denied: request without
  ticket or username (ticket empty: <bool>)`, `gate: denied: gate token is
  not configured`.
- Skin workflow (the launcher's skin editor):
  - `POST /api/v1/skin-files` — multipart upload (`skin` field, PNG, 64x64 or
    legacy 64x32, max 100 KiB). The image is validated and re-encoded, a 64x64
    head avatar is generated, and the response is
    `{"success":true,"skin_id":"…","avatar_url":"…"}`. Each account keeps at
    most 10 skins; the oldest inactive ones are pruned.
  - `GET /api/v1/skin-files/{id}` and `/avatar` — owner only (Bearer token).
  - `POST /api/v1/skin-files/{id}/active` — sets the account's active skin.
  - `GET /skins/{username}.png` — public, no auth: the active skin of that
    account (username is case-insensitive), 404 if the account has no active
    skin. Kept for simple links/avatars; the game itself uses the versioned
    by-id URL below.
  - `GET /skins/by-id/{skin_id}.png` — public, no auth: one uploaded skin by
    its unguessable id, regardless of who has it active. This is the URL that
    goes into the `textures` property: 1.20.1 clients derive the texture hash
    from the file name in the URL path, so a newly activated skin gets a new
    URL and the client picks it up without stale-cache issues.
  - `GET /minecraft/profile/lookup/name/{name}` and
    `GET /session/minecraft/profile/{uuid}?unsigned=false` — the two
    Yggdrasil-compatible endpoints the server-side SkinRestorer mod uses
    (custom provider type `yggdrasil`, `useProviderSignature: true`). The
    lookup maps a username to the offline-mode UUID
    (`OfflinePlayer:<name>`), and the profile response returns an unsigned
    `textures` property whose `SKIN` URL is
    `<public_url>/skins/by-id/<skin_id>.png`. Both return 404 unless the
    account has an active skin, so the mod can fall through to its next
    provider. Because the property is served locally, no external
    skin-signing service (MineSkin) is involved. Set `public_url` in
    `config.json`; when empty it falls back to `update.base_url`.
    Stock vanilla clients reject unsigned textures from non-Mojang hosts; the
    launcher's `launcher-skin` client mod
    (`client-skin-mod/`, shipped through the instance manifest) accepts them
    for our own host. See `docs/SKIN_SYSTEM.md`.
  - Random first skin (backend-only, no launcher change): an account without
    an active skin gets a random skin from the operator's pool on
    registration, and an existing skinless account on its first
    Yggdrasil lookup / session-profile request (or `/skins/{username}.png`).
    The picked PNG (64x64 or legacy 64x32, max 100 KiB, same validation as
    uploads) is stored as a normal skin record owned by the account, so it
    shows up in game and the player can replace it by uploading and
    activating their own. Existing active skins are never overwritten.
    The pool is the directory `skin_pool_dir` from `config.json`, default
    `<data_dir>/skin-pool`; it is created on start and read on demand, so
    dropping or removing `*.png` files there takes effect immediately. Non-PNG
    and invalid files are logged and skipped; an empty or missing directory
    disables the feature.
  Skins and avatars live in `<data_dir>/skins/`, metadata in `state.json`
  (`skins`, `active_skins`).
- `GET /api/v1/updates/manifest` — launcher update manifest (version, installer
  URL, SHA-256 and an HMAC-SHA256 signature). Returns 404 when `update.version`
  is empty.
- `GET /updates/<file>` — serves the launcher installer from `update.dir`.
- `GET /healthz` — health check.

The launcher downloads the Zulu 25 JRE itself (Azul API, SHA-256 verified),
so the backend does not have to host Java.

## How to update the instance

Edit the files in `/opt/mc-launcher-lite/instance` (for example copy a new mod
into `mods/`). The manifest is computed from the directory on every request, so
the launcher downloads only new or changed files and removes files that are no
longer in the directory. No restart needed.

## How to publish a launcher update

1. Build the installer (`packaging/build-installer.ps1`) so
   `BareLauncher-<version>-setup.exe` is ready.
2. Copy it to `/opt/mc-launcher-lite/updates/` on the server.
3. Set `update.version` in `/opt/mc-launcher-lite/config.json` to that version
   and restart `mc-launcher-lite`. Keep `update.sha256` empty so the server
   hashes the file itself, or fill it to pin the hash.
4. `update.signing_key` must match the key compiled into the launcher. The
   manifest URL uses `update.base_url` (or the request host when empty).

The launcher checks `/api/v1/updates/manifest` on start and from the settings
card, verifies the signature and the installer SHA-256, then runs the setup.

## Deploy on Debian

1. Copy the `lite-server` directory to the server.
2. Edit `deploy/config.example.json` (or `/opt/mc-launcher-lite/config.json`
   after the first run): set `server.id`, `server.display_name` and
   `server.address` (`domain:port` of the Minecraft server).
3. Run `sudo bash deploy/install.sh`.
4. Install Caddy (`apt install caddy`), put `deploy/Caddyfile` in place with
   your launcher domain, reload Caddy. The launcher only accepts HTTPS backends.
5. Copy the client instance content into `/opt/mc-launcher-lite/instance`
   (`mods/`, `config/`, and so on, relative to the `.minecraft` folder).
6. In the launcher settings, enter the backend URL (`https://<domain>`).

The Minecraft server should run with `online-mode=false` (the launcher is the
login gate, the vanilla server does not verify Mojang accounts). To stop
players from joining without the launcher, install the server-side Fabric mod
`server-gate/launcher-join-gate-0.1.0.jar` on the Minecraft server with a
`config/launcher-join-gate.json` whose `gate_token` equals the `gate.token`
secret in this backend's `config.json`:

```json
"gate": { "token": "<shared secret>" }
```

An empty `gate.token` makes the gate endpoint deny every join (fail closed).
See `docs/TOKEN_TRANSPORT.md` for the protocol, the mod log lines and the live
end-to-end results.

## Local run

```sh
cd lite-server
go run . -config deploy/config.example.json
```
