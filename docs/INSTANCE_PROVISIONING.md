# INSTANCE PROVISIONING AND INTEGRITY

Status: implemented in phases; see "Implementation status" at the end.
Related: `UPDATE_SPEC.md`, `DECISIONS.md` (DECISION-022), `TOKEN_TRANSPORT.md`,
`NETWORK_BINDING.md`, `LAUNCHER_GUI_DESIGN.md`.

## 1. Goal

A player picks a server in the hub and presses Play. There is no "create an
instance" chore, no manual mod folder, no separate Java install step. The
launcher materialises a game instance for the selected server, sources every
component from its canonical upstream, verifies it, and only then enables Play.
The same instance is continuously compared with the server's expected state so a
modified client is detected instead of silently accepted.

Three constraints shape the design:

1. **The client is never the final security authority.** Everything the client
   reports is a signal. Enforcement (kick, ban, refusal) is decided server-side
   by the backend and the proxy.
2. **In the box.** Components are an implementation detail of the product, not
   tools the player has to assemble.
3. **Lightweight.** No Redis, no queue, no polling loop per player. SQLite
   writes happen only when a state actually changes.

## 2. Per-server instance model

One instance belongs to exactly one server. The instance id is the server id
from `/api/v1/launcher/config`, so the hub selection and the launch source can
never drift apart.

```
<instancesDir>/<serverId>/
  instance.json            metadata (id, name, type, traits, playtime)
  launcher.json            per-instance settings (java path, memory, prefs)
  version.json             resolved launch manifest (libraries, assets, main class)
  provisioning.json        source choices, descriptor revision, fingerprints
  integrity.json           last verified snapshot (local cache, not authority)
  runtime.json             provisioned Java record (major, javaExe, checksum)
  runtime/                 per-instance Adoptium Temurin JRE
  .minecraft/
    libraries/             MC + Fabric + mods-as-libraries
    assets/                asset index + objects
    bin/natives/           extracted natives
    mods/                  server-managed mods (desired state)
    config/                server-managed configs
```

Rules:

- `instancesDir` is the launcher's instance root (CLI argument, default
  `instances`).
- The instance id is validated with `^[a-z0-9][a-z0-9_-]{0,63}$` before it is
  used as a path component. An id that fails validation is never turned into a
  directory.
- A missing instance for the active server is created automatically. An existing
  instance is reused; nothing is recreated on every start.
- Instances for other servers are untouched. Switching servers in the hub only
  switches which instance the Play button targets.
- `version.json` keeps the existing simplified schema that `ResolveLibraries`,
  `ResolveAssets` and `LauncherPartLaunch` already consume. It is generated,
  not hand-written.

## 3. Where components come from

| Component | Primary source | Fallback | Verification |
| --- | --- | --- | --- |
| Minecraft client jar, libraries, assets | Mojang piston-meta (`piston-meta.mojang.com`) | official launcher meta mirror configured by the owner | SHA-1 from Mojang metadata, size check |
| Fabric loader | `meta.fabricmc.net` loader profile | pinned profile JSON shipped by the backend | Maven coordinate + SHA-1 of each artifact |
| Java runtime | Adoptium Temurin API (JRE 21, host OS/arch) | owner-pinned archive URL with SHA-256 | SHA-256 of the archive, then `bin/java` probe |
| Server mods | Modrinth version API (primary) | CurseForge files API; then owner GitHub release asset; then the backend's own file host | SHA-256 pinned in the signed instance descriptor |
| Server configs | signed instance descriptor (files with SHA-256) | backend file host | SHA-256 |

Rules:

- The launcher never downloads a component from an unverified URL. Every entry
  carries a SHA-256 (mods, configs, Java) or a SHA-1 (Mojang artifacts) and a
  size, and the bytes are verified before they are written.
- Modrinth and CurseForge are *resolution helpers*: they turn a project slug and
  version into a download URL and a hash. The hash is pinned in the descriptor,
  so a compromised CDN or a replaced file is rejected.
- The fallback chain is tried in order. A component that cannot be verified from
  any source fails the provisioning step with an actionable message; it is never
  installed unverified.
- CurseForge requires an API key. The key lives in the backend configuration,
  never in the launcher, and is only used server-side when the backend resolves
  a CurseForge-only mod into a pinned URL + hash. The launcher only sees the
  resolved entry.
- Files the owner publishes (custom mods, configs) are served from a GitHub
  release asset or the backend file host. Their SHA-256 is pinned in the signed
  descriptor at publish time.

### 3.1 Minecraft metadata composition

The launcher composes the launch manifest from two official documents:

1. Mojang `version_manifest_v2.json` -> the selected version document
   (`libraries`, `assetIndex`, `mainClass`, `client` download, `javaVersion`).
2. Fabric `loader/<mc>/<loader>/profile/json` -> loader libraries and the
   `net.fabricmc.loader.impl.launch.knot.KnotClient` main class.

Normalisation rules, applied once when the manifest is written:

- Only artifacts whose `rules` allow the host OS/arch are kept, including the
  natives classifiers for that host. Rules are evaluated with the same
  allow/disallow semantics as the official launcher.
- Maven coordinates are converted to a path
  (`group:artifact:version[:classifier]` -> `group/with/slashes/artifact/version/...`).
- Duplicate paths keep the first entry; the loader profile wins for classes it
  overrides.
- `client_jar` is the official client jar, downloaded into `libraries/` and put
  first on the classpath.
- The `asset_index` entry carries the index id, URL and SHA-1; `ResolveAssets`
  downloads the index and the objects.
- The final document is written atomically with `QSaveFile`.

If any of this fails, `version.json` is not replaced, `provisioning.json` keeps
the last good revision, and Play stays disabled with a readable reason. A failed
provisioning never destroys a working instance.

## 4. Instance descriptor (server -> launcher)

`GET /api/v1/launcher/servers/{id}/instance` returns the desired state for one
server. The response is public data (no token, no secret), but it is signed so a
tampered manifest is rejected. Signature: HMAC-SHA256 over the canonical JSON
with the instance signing key (`AUTH_INSTANCE_SIGNING_KEY`). The response also
carries `key_id` so a key rotation is explicit.

```json
{
  "instance": {
    "id": "survival",
    "display_name": "Survival",
    "revision": 7,
    "min_launcher_version": "0.3.0",
    "components": {
      "minecraft": "1.21.11",
      "fabric_loader": "0.19.2",
      "java": { "major": 21, "vendor": "temurin" }
    },
    "mods": [
      {
        "id": "launcher-join-ticket",
        "filename": "launcher-join-ticket-0.1.0.jar",
        "sha256": "…64 hex…",
        "content_digest": "…64 hex…",
        "size": 12345,
        "source": { "kind": "modrinth", "project": "…", "version": "…" },
        "required": true
      }
    ],
    "files": [
      {
        "path": "config/server-rules.toml",
        "sha256": "…64 hex…",
        "size": 321,
        "protected": true,
        "source": { "kind": "github", "url": "https://github.com/owner/repo/releases/download/tag/file" }
      }
    ],
    "permissions": {
      "tunable": ["render_distance", "simulation_distance", "fov", "gui_scale", "keybinds", "audio", "language"],
      "bounded": {
        "render_distance": { "min": 2, "max": 32 },
        "simulation_distance": { "min": 2, "max": 32 }
      },
      "locked": ["gamma", "entity_reach", "hitbox_scale"],
      "tripwire": ["gamma", "fov"]
    },
    "signature": "…64 hex…",
    "key_id": "default"
  }
}
```

- `revision` is monotonic. The launcher records the highest revision it has seen
  and refuses an older one (anti-replay).
- `content_digest` is the canonical jar digest described in section 6.2. It is
  the value the in-game check compares, so an identical-content repack is
  accepted while a modified entry is not.
- `required: false` marks optional client mods: the launcher may skip them, but
  the integrity snapshot then declares the absence explicitly.
- A descriptor larger than 1 MiB or containing more than 256 mods / 1024 files
  is rejected. The limits are the same on both sides so the client cannot be
  forced into a memory blow-up.

## 5. Provisioning transaction

```
resolve descriptor
  -> download to staging (per-file temp + hash verify)
  -> validate (hash, size, zip readability, no path traversal)
  -> activate (atomic replace of current files, keep one backup)
  -> remove obsolete protected files listed in the manifest
  -> write provisioning.json (revision, component versions, hashes)
```

- Files are written through `QSaveFile` (temp + rename) so a crash leaves either
  the old or the new file, never a half-written one.
- The manifest is the authoritative desired state for protected files under
  `mods/` and `config/`. A protected file that is no longer in the manifest is
  removed after a successful activation and logged.
- `backup/` holds the previously active protected set for one rollback. It is
  pruned to the last revision, not kept forever.
- The provisioning step is idempotent: files whose SHA-256 already matches are
  not downloaded again, and a matching revision is a no-op.
- An offline launch keeps working with the last activated set. It does not
  downgrade and does not delete anything.

### 5.1 Per-instance Java auto-provisioning (phase 5)

`launcher/launch/java/JavaProvisioner` manages a per-instance runtime so
different servers never share a JRE:

- **Metadata:** queries the Adoptium Temurin endpoint
  (`https://api.adoptium.net/v3/assets/latest/<major>/hotspot`, filtered by
  host OS/arch and `image_type=jre` by default; optional override must be
  `https` or loopback `http`), capped at 512 KiB. Picks the first asset matching
  the requested major version with a 64-hex SHA-256 and size up to 512 MiB.
- **Verification before extraction:** downloads to `runtime-download.zip` under
  the instance root, checks byte limits, and verifies the full-file SHA-256
  before opening the archive.
- **Archive safety:** extracts into `runtime-staging/` via `QZipReader`,
  running `PathGuards::isSafeRelativePath` and `PathGuards::pathInside` on every
  entry and rejecting symlinks, backslashes, entries over 256 MiB, or expanded
  output over 768 MiB.
- **Probe and activation:** runs `<javaExe> -version` inside
  `runtime-staging/` (supporting flat, single-top-dir, and macOS `Contents/Home`
  layouts) and checks that the reported major version matches. Only then does
  it swap into `<instanceRoot>/runtime/` (keeping `runtime-backup/` for
  rollback) and write `<instanceRoot>/runtime.json` atomically via `QSaveFile`.
  Later launches validate `runtime.json` with `PathGuards` via `isProvisioned`.

## 6. Integrity model

### 6.1 What is compared

The desired state is the server-signed descriptor. The observed state is what is
actually on disk inside the instance:

- every protected file: presence, size, SHA-256;
- every mod: file name, size, SHA-256, and the **content digest**;
- the full mod set: no extra jar, no missing jar (a jar added under a new name is
  still an extra entry);
- the resolved launch manifest (`version.json`) and the selected Java runtime;
- the player-tunable settings that the permission table permits.

### 6.2 Why size and metadata are not enough

A modified jar renamed to the expected file name, with a copied timestamp and
the same displayed size, defeats any check based on name, size or mtime. Two
independent values are therefore used:

1. **Full-file SHA-256.** Any byte change changes it. This is the primary check.
2. **Content digest.** The launcher parses the ZIP central directory (no
   decompression), sorts entries by name and hashes the canonical serialisation
   of `name`, `uncompressed size`, `CRC-32` and compression method. The CRC-32 is
   derived from the entry's actual content, so:
   - changing a class inside the jar changes its CRC-32 and therefore the digest;
   - re-zipping identical content reproduces the same digest even though the
     full-file SHA-256 differs;
   - forging the central-directory CRC to the old value makes the jar fail at
     load time (the JVM verifies the CRC), so it cannot be used as a stealth edit.

The digest is cheap: the central directory is a few KiB even for a large jar, so
scanning a 100-mod folder is a metadata read, not a full decompression pass.

### 6.3 What the client check can and cannot do

Detection on the client raises the cost of casual tampering (renamed jars,
dropped-in cheat mods, config edits). It cannot stop a determined attacker who
controls the JVM: any client-side code can lie. Therefore:

- a mismatch is a **tripwire**, not a verdict;
- the server decides the consequence (flag, refuse the next launch, kick, or
  nothing) using its own policy and its own signals;
- authoritative anti-cheat stays server-side: movement validation, packet
  validation, server-side block/interaction checks, rate limits and the
  single-session presence lease. Ghost clients that never touch the modpack are
  caught by behavioural signals, not by jar hashes.

### 6.4 Injection and ghost-client hardening

- The classpath is built only from the resolved launch manifest. Any jar that is
  not in the manifest is a finding, not a launch input.
- JVM arguments are allow-listed: no `-javaagent`, no `-agentlib`, no
  `-Xbootclasspath`, no `-Dfml.*` escape hatch. A launcher-owned argument file is
  used instead of an unbounded command line.
- The mods folder is scanned before launch and periodically while the game runs
  (sampled). New files, deleted files and digest changes are reported.
- Log-injection is not treated as evidence: reported strings are length-capped
  and sanitised before they reach logs or admin views (existing tripwire rule).
- The client never receives an access token; the join ticket stays a single-use,
  network-bound credential (DECISION-010/021).

## 7. In-game check protocol

Two channels, one payload shape.

### 7.1 Pre-flight (before the game starts)

The launcher scans the instance after provisioning and before the process
starts. A mismatch against the descriptor blocks the launch locally with a
readable reason ("a szerver által előírt modok nem egyeznek"), and the same
snapshot is queued for the backend. Blocking locally is a courtesy; the backend
still records the event.

### 7.2 In-game (while the game runs)

The launcher keeps a lightweight watcher while the game process is alive:

- every 30 s, at most 8 mods are re-hashed on a rotating cursor (a full pass is
  bounded by the manifest size);
- any file-system change in `mods/` triggers a targeted re-hash of that file;
- a report is sent only when the observed digest set differs from the last
  acknowledged set, when a file event occurs, or once every 5 minutes as a
  heartbeat (so "silence" is distinguishable from "still fine").

The in-game Fabric mod follows the same protocol once the client mod grows a
reporter. Until then the launcher is the reporting party and the protocol is
forward-compatible: `reporter` is a field in the payload.

### 7.3 Payload

```json
{
  "instance_id": "survival",
  "revision": 7,
  "reporter": "launcher",
  "session_id": "…",
  "snapshot_digest": "…64 hex…",
  "mods": [
    { "filename": "a.jar", "sha256": "…", "content_digest": "…", "size": 1234,
      "state": "ok|modified|missing|extra" }
  ],
  "settings": [
    { "key": "render_distance", "value": "24", "class": "tunable" },
    { "key": "gamma", "value": "5.0", "class": "locked" }
  ],
  "findings": [
    { "kind": "extra_mod", "detail": "x.jar" }
  ],
  "observed_at": 1765000000000
}
```

Limits (enforced on both sides):

- one report per 30 s per account, at most 40 per 10 minutes;
- body at most 256 KiB, at most 256 mods, at most 64 settings, at most 32
  findings;
- strings are capped (filename 128, detail 256) and sanitised;
- the server stores a row only when `snapshot_digest` changes or a finding is
  present; repeats only bump a counter.

### 7.4 Server budget at 100 players

100 players x one report per 30 s = ~3.3 requests/s, ~12 KiB each. That is two
orders of magnitude below the existing rate limiter and far below the skin
queue. SQLite work is one indexed upsert per changed snapshot; unchanged
heartbeats are answered from memory. There is no per-player polling loop on the
server: the server never asks, it only answers.

## 8. Permission table

The permission table is server data, not launcher code. Defaults are used when
the descriptor omits it.

| Class | Meaning | Examples |
| --- | --- | --- |
| `tunable` | free within the game's own UI limits | render distance, simulation distance, FOV, GUI scale, keybinds, audio, language |
| `bounded` | allowed inside a server range | render distance 2..32, simulation distance 2..32 |
| `locked` | must keep the server value; a change is a tripwire | gamma above 1.0, entity reach, hitbox scale |
| `tripwire` | a change is reported but not blocked locally | FOV, render distance above the bound |

Rules:

- Render distance and similar performance/appearance settings stay user
  adjustable. A player is never blocked for turning them down.
- A value above a server bound is classified as `bounded_violation` and reported.
- A change to a `locked` key is reported with `class: locked`; the consequence is
  server policy, not a local crash.
- The table is logged with the descriptor revision, so an admin can see which
  policy was in force when an event happened.

## 9. Threat model and non-goals

In scope: renamed/modified jars, added cheat mods, removed required mods,
modified protected configs, forged file metadata, descriptor substitution and
replay, path traversal in manifests, unbounded reports, tampered JVM arguments.

Out of scope (documented honestly): a user who patches the launcher binary
itself, OS-level input automation, network-level manipulation, a compromised
upstream CDN that also compromises the pinned hash at publish time, and
server-side behaviour cheats that do not touch the client files. These are
covered by other layers (update signature, server-authoritative gameplay,
behavioural anti-cheat) or accepted as residual risk.

## 10. Implementation phases

1. **Instance creation** - per-server instance factory, metadata, `version.json`
   composition from Mojang + Fabric, Java selection, Play enabled when ready.
   (This commit.)
2. **Descriptor + provisioning** - signed instance endpoint, mod/file entries,
   staged download and activation, obsolete-file cleanup.
3. **Integrity** - jar fingerprint, snapshot builder, pre-flight and in-game
   watcher, report endpoint with budget, tripwire records, admin view.
4. **Permission table** - parsing, classification, settings diff, UI surfacing.
5. **Java auto-provisioning** - Adoptium Temurin metadata lookup, pre-extraction
   SHA-256 verification, `PathGuards`-checked extraction into staging,
   `java -version` probe, swap into per-instance `runtime/`, and `runtime.json`
   record (`launch/java/JavaProvisioner`). (Implemented.)

Phases 1, 3's local core (fingerprint + snapshot), and 5 (`JavaProvisioner`)
are implemented now; the rest is specified above so the next task does not
redesign it.

## 11. Implementation status

| Area | State |
| --- | --- |
| Per-server instance creation | implemented (`core/ServerInstance`, `minecraft/InstanceProvisioner`) |
| Mojang + Fabric manifest composition | implemented (`minecraft/VersionManifestBuilder`) |
| Jar fingerprint / content digest | implemented (`minecraft/JarFingerprint`) |
| Mod + settings snapshot | implemented (`minecraft/IntegritySnapshot`) |
| Signed instance descriptor endpoint | implemented (`server/api/instances.go`) |
| Integrity report endpoint + budget | implemented (`server/api/integrity.go`) |
| Dev backend mirror | implemented (`tools/dev-backend/server.mjs`) |
| Java auto-provisioning | implemented (`launch/java/JavaProvisioner`) |
| In-game Fabric reporter | specified, not implemented (phase 3, needs a real client) |

## 12. Failure behaviour

- A provisioning failure leaves the previous working instance intact and shows
  the reason on the Play card; Play stays disabled.
- Hash mismatch -> the file is discarded, the source chain continues, and only a
  fully verified file is activated.
- Descriptor signature failure or stale revision -> the descriptor is ignored;
  the last known good revision is used, and the failure is logged.
- Backend unreachable -> the instance still launches from the last activated
  state; the integrity snapshot is queued and retried once, then dropped (the
  server still sees the presence lease and its own signals).
- A report that exceeds a limit is rejected with 413/422, never truncated
  silently on the server.
- Java provisioning failure -> `runtime-download.zip` and `runtime-staging/` are
  cleaned up on any metadata, size, SHA-256, `PathGuards` archive, or
  `java -version` probe error; the previous `runtime/` directory is kept
  untouched until the staged runtime is probed (and restored from
  `runtime-backup/` if moving into `runtime/` or writing `runtime.json` fails).
