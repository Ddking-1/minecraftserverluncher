# SKIN SYSTEM

## Desired architecture

Web / Launcher
→ Skin API
→ Account / Minecraft identity
→ server/network skin assignment

## Requirements

The skin belongs to an account/identity, not only to one launcher installation.

The system should eventually support:
- custom launcher Java
- normal Java
- linked Bedrock
- future cosmetics

## User operations

Potential operations:
- upload skin
- validate skin
- select skin
- change skin
- remove/reset skin

## Security

Only the account owner may modify the account skin.

Uploaded files must be validated.

Do not accept arbitrary file paths or server-side executable content.

## Alpha channel handling

The skin processor (`server/skins/ProcessSkin`) normalizes alpha channels to
prevent invisible players:

- Body region pixels (head, body, arms, legs) are forced to full opacity (alpha=255).
- The overlay layer (hat/jacket at x>=32, y>=32 in 64x64 skins) keeps its original alpha.
- Transparent pixels outside the skin template but within the 64x64 box get minimal alpha (1/255)
  to avoid rendering holes while preserving intended transparency.
- Pixels outside the 64x64 box remain fully transparent.

Only 64x64 and 64x32 PNGs are accepted. Non-PNG files and wrong dimensions are rejected.
The server re-encodes the PNG to strip metadata, EXIF, and extra chunks.

## Storage

Prefer simple external/object storage or a lightweight backend strategy.

Do not put large binary assets into SQLite unless architecture proves it necessary.

## Third-party system

Before implementing custom skin processing, evaluate mature existing solutions compatible with:
- Velocity
- custom/offline identities
- Geyser/Floodgate
- website/launcher workflows

Prefer reuse where legally and technically appropriate.

## Live pipeline (SzetfagyunkSMP, 1.20.1, offline/`legacy` accounts)

1. **Launcher upload** — the skin editor uploads to `lite-server`
   (`POST /api/v1/skin-files`, owner-only checks, PNG 64x64/64x32, max 100 KiB,
   re-encoded, max 10 per account) and sets it active
   (`POST /api/v1/skin-files/{id}/active`). Nothing in the launcher 0.2.4 has
   to change for this.
2. **Server-side SkinRestorer** (2.11.1+1.20-fabric, `mods/`) — on join its
   custom `yggdrasil` provider (`szetfagyunksmp`, `useProviderSignature: true`,
   `baseUrl = https://szetfagyunksmp.hopto.org`, `cache.enabled: false`) calls:
   - `GET /minecraft/profile/lookup/name/{name}` → `{"id": offlineUUID, "name": ...}`
   - `GET /session/minecraft/profile/{uuid}?unsigned=false` → a **`textures`
     property whose value is plain base64 JSON (not zlib)** and whose `SKIN`
     URL is `https://szetfagyunksmp.hopto.org/skins/by-id/<skin_id>.png`.
   The property has no signature (`"signature": ""`) on purpose: it comes
   from our own backend, no external signing service (MineSkin) is used.
   SkinRestorer stores the value in `world/skinrestorer/<uuid>.json` and sends
   it to the client as the player's profile property
   (`join.refreshSkin: true`, `autoFetch: {enabled: true, overrideExisting: true,
   providers: ["szetfagyunksmp", "mojang"]}`, `mineskin.enabled: false`).
3. **Why the skin id is in the URL** — 1.20.1 clients use the file name in the
   URL path as the texture hash (resource location + on-disk cache name), so
   `.../skins/by-id/<skin_id>.png` gives every activated skin a fresh URL and
   avoids stale cached textures after a skin switch. `/skins/{name}.png` still
   exists for simple links but is not used in the property any more.
4. **Client side** — stock vanilla 1.20.1 (authlib 4.0.43) rejects the
   property: `PlayerInfo.registerTextures()` asks for textures with
   `secure=true`; authlib requires a Mojang signature
   (`InsecurePublicKeyException$MissingException`) and only allows texture URLs
   on `.minecraft.net` / `.mojang.com` (`TextureUrlChecker`). That is why the
   skin stayed the default skin in game.
   The **`launcher-skin` Fabric client mod** (`client-skin-mod/`, 1.20.1,
   Java 17+, loader ≥0.16.10, mixin on
   `YggdrasilMinecraftSessionService#getTextures(GameProfile, boolean)`)
   accepts unsigned textures whose URLs point at our own host
   (`-Dlauncherskin.hosts=` overrides the default
   `szetfagyunksmp.hopto.org`) and otherwise falls through to vanilla
   unchanged. It is distributed through the launcher instance manifest:
   `instance/mods/launcher-skin-0.1.0.jar` on LXC 141; the launcher syncs it
   to clients automatically. Vanilla-only players (without the launcher's
   modpack) still see the default skin — that is a vanilla authlib rule, not a
   backend bug.
   The same jar (still named `launcher-skin-0.1.0.jar`, 12837 bytes, SHA-256
   `7ec9eb9724cff950cc8d4a0d9ad24718244dcc1dd3a9461d430262a7761eee2a`)
   also carries the client half of the server-side join gate: it answers the
   Minecraft server's login query (`minecraftserverlauncher:join-ticket`) with
   the launcher's single-use join ticket from the handoff file
   (`LauncherJoinTicketClient` / `TicketHandoff` in
   `net.minecraftserverlauncher.client`), and it closes Minecraft when the
   player leaves a multiplayer server. The gate itself is described in
   `docs/TOKEN_TRANSPORT.md`.

### Verified end to end (2026-12-21)

- Real 1.20.1 Fabric client (Modrinth meta version `1.20.1-0.20.1`, Zulu 25,
  full instance mods + `launcher-skin-0.1.0.jar`), offline account
  `SkinTeszt` with an uploaded cyan/green test skin.
- Client log: `Using local skin textures for SkinTeszt from
  [...url=https://szetfagyunksmp.hopto.org/skins/by-id/<id>.png, hash=<id>]`.
- Client downloaded the PNG (`<Modrinth meta>/assets/skins/7a/<sha1>`, 308
  bytes = the stored test skin) and the third-person camera showed the test
  skin (green/black striped body) in game on the server.
- Server log: `SkinTeszt joined the game`; SkinRestorer wrote
  `world/skinrestorer/69b106bf-….json` with the by-id URL.
- The test account and its skins were removed afterwards (state + skin files
  + SkinRestorer entry); a backup was left at
  `/opt/mc-launcher-lite/data/state.json.bak-before-testuser-cleanup`.
- Note: `Mikix963`'s stored SkinRestorer entry (from 15:39) still carries the
  old `/skins/Mikix963.png` URL; it remains valid, and autoFetch refreshes it
  to the by-id URL on the next join.

### Random first skin from a pool (backend-only, 2026-12-21)

New accounts (and existing accounts that still have no active skin) get a
random skin from an operator-managed pool, with no launcher change:

- Pool directory: `skin_pool_dir` in `config.json`, default
  `<data_dir>/skin-pool` (`/opt/mc-launcher-lite/data/skin-pool` live),
  created by `newApp` on start. Every `*.png` there goes through the same
  `decodeSkinPNG` validation/re-encoding and `avatarFromSkin` as an upload
  (64x64 or legacy 64x32, max 100 KiB); invalid files are logged and skipped.
  The directory is read on demand, so skins dropped in or removed are picked
  up without a restart.
- Trigger points: `handleRegister` (new account), and lazily for an existing
  account without an active skin on the mod's
  `GET /minecraft/profile/lookup/name/{name}` or
  `GET /session/minecraft/profile/{uuid}`, and on `GET /skins/{username}.png`.
- Storage: the chosen pool PNG is copied under a fresh random skin id into
  `<data_dir>/skins/` (PNG + avatar) and registered as a normal
  `skinRecord{Owner: <account>}` with `ActiveSkins[<account>] = id`. The
  existing owner checks, pruning (the active skin is never pruned), avatar
  endpoint and Yggdrasil provider therefore treat it as the player's own skin:
  it shows in game and the player can replace it by uploading and activating
  their own. Existing active skins are never overwritten; repeated Yggdrasil
  calls do not re-roll.
- Slim model (0.2.8): `texturesPropertyValue` now emits
  `metadata.model: "slim"` when the skin is slim. Slim detection (same rule
  in `lite-server` `detectSkinModel` and launcher `detectSlimSkin`): a 64x64
  texture is slim iff a 2x12 arm strip is fully transparent - cols 54-55 rows
  20-31 (right arm) OR cols 46-47 rows 52-63 (left arm); legacy 64x32 is
  never slim. Old `skinRecord`s without `Model` are classified lazily from
  the PNG on disk (`skinModelForLocked`, no state rewrite). In game the
  model comes from the profile's `textures` property, so it also needs the
  server's SkinRestorer to fetch the new profile (rejoin once after a skin
  or model change).
- Web skin viewer (2026-12-29):
  `server/web/static/assets/js/components/skin-viewer.js` drew every skin
  with classic 4 px arms and classic limb UVs, so a slim skin's outer layer
  was sampled from the wrong columns and looked cut off. It now uses the
  same `detectSlimSkin` strip rule as the backend/launcher, draws slim arms
  3 px wide (`x = ±5.5`) and samples `SLIM_LIMB_RECTS` (front/back 3 px,
  right/left shifted 1 px left, top/bottom 3 px) for both the base and the
  overlay layer; the model chip shows `64×64 Slim · 1.8`.
  The launcher `SkinView` was already correct: verified on the live
  `3cee659ba169c0e74fd18113259a17f3.png` (outer-layer diff 21384 px, four
  yaw views) and the served PNG has intact overlay pixels. The web viewer is
  not served live (the live `/` is the lite-server root page), so no
  deployment was needed for it.
- Tests: `TestRegisterAssignsRandomPoolSkin`,
  `TestPoolSkinAssignedLazilyOnFirstJoin`, `TestPoolNeverOverridesOwnActiveSkin`,
  `TestMissingSkinPoolDisablesAssignment`. Live check: temporary test PNG in
  the pool → throwaway registration → lookup/profile 200 with a by-id URL
  serving the processed PNG → test user, skin and pool file removed and
  `state.json` restored from backup.
- Live pool (2026-12-21): the 17 owner-provided skins from
  `C:\Users\koppa\Downloads\startrandomskinek` (all 64x64 PNG, 721–3935
  bytes) are in `/opt/mc-launcher-lite/data/skin-pool/` on LXC 141 and a
  local master copy is in `skin-pool/` in the repo. Verified live: three
  throwaway registrations (`PoolTesztA/B/C`) got three distinct pool skins,
  each by-id URL served a 64x64 PNG, journal logged
  `assigned random skin ... pool=...`; the test accounts/skin files were
  removed and `state.json` restored (state consistent: 6 skin records of the
  real accounts, 12 files, no orphans; pool digest matched the local files).

### Rebuild / deploy

- Client mod: `cd client-skin-mod && .\gradlew.bat build` →
  `build/libs/launcher-skin-0.1.0.jar` (12837 bytes, SHA-256
  `7ec9eb9724cff950cc8d4a0d9ad24718244dcc1dd3a9461d430262a7761eee2a`), then
  upload to LXC 141 `/opt/mc-launcher-lite/instance/mods/launcher-skin-0.1.0.jar`
  (same file name overwritten in place; the manifest is computed from disk
  with hash + revision, so launchers pick up the new jar on their next start,
  no backend restart needed). Tests: `TicketHandoffTest` 4/4. The jar also
  carries `ClientConnectionReadFixMixin` (login read re-arm, see
  `docs/TOKEN_TRANSPORT.md`).
- Backend: `go vet ./... && go test ./...`, cross-compile linux/amd64, deploy
  per `docs/ALLAPOT_ES_DEPLOY.md` → "Lite-server bináris frissítése".
- The skin cache on a player's machine lives under the Modrinth meta
  `assets/skins/` (or `<gameDir>/assets/skins` for other launchers).
