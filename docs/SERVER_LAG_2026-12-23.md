# Server lag / boat rubber-band diagnosis (2026-12-23)

Live server host `192.168.1.5`, Pterodactyl volume
`6af01242-c17e-4dec-8d1e-381d03c1ec43`, session started 18:22 UTC, player
`ddking` online from 18:23 UTC. Findings are from `logs/latest.log`,
`top -H`, Docker inspect and `config/DistantHorizons.toml`; no config or
deployed file was changed.

## Symptoms in the log

- 224 `Boat (vehicle of ddking) moved too quickly!` lines in 16 minutes; bursts
  of 116 lines at 18:38:24 and 46 lines at 18:32:17. Vanilla
  `ServerPlayNetworkHandler.onVehicleMove` treats a >10 block squared delta as
  invalid and teleports the vehicle back to its old position, which is the
  rubber-band the player sees.
- 12 `Can't keep up! Is the server overloaded?` lines, 2.0-6.0 s behind (up to
  120 ticks). Every big boat-warning burst ends with one of these.
- 65 `Hanging entity at invalid position` errors, emitted by
  `DH-World Gen Thread[*]` and `C2ME worker #*`.
- `snowfix: converted ...` summary lines every 5 minutes
  (17 144 powder snow blocks converted, 174 625 chunk scans in 15 minutes).

## CPU cause

`top -H` on the server JVM (PID 1076257):

| Thread | CPU |
| --- | --- |
| 5x `DH-World Gen Thread[*]` | 79-100% each, ~9.5 min CPU each in 18 min |
| 4x `DH-Update Prop*` | 5-50% |
| `Server thread` | ~8% |

Docker limits: `CpuQuota=850000 CpuPeriod=100000` (8.5 cores), Memory
11274289152 bytes. Host has 10 cores, load average ~5.6.

`config/DistantHorizons.toml` (server side):

- `maxGenerationRequestDistance = 512` chunks (8 192 blocks radius)
- `maxSyncOnLoadRequestDistance = 1024`
- `realTimeUpdateDistanceRadiusInChunks = 128`
- `generationRequestRateLimit = 10`, `syncOnLoadRateLimit = 30`
- `enableRealTimeUpdates = true`
- `[common.multiThreading] numberOfThreads = 5`, `threadRunTimeRatio = "1.0"`

Distant Horizons server-side LOD generation is therefore continuously building
terrain from player requests at 5 threads. It keeps running while the player is
AFK, which is the ~500% CPU seen with no gameplay input. LOD data lives in
`world/data/DistantHorizons.sqlite` (221 MB + 12 MB WAL, still growing). The
`Hanging entity` errors are DH/C2ME worldgen threads generating chunks with
structures. Server thread tick stalls (up to 6 s) likely come from chunk-gen
contention; each stall turns queued vehicle-move packets into `moved too
quickly` teleports and the boat stops.

## Secondary contributor: snowfix 1.0.3

Source matches deployed jar (SHA-256 `215bf392...2acc83d`; `gradlew build
--offline` succeeds, no unit tests). `RESCAN_INTERVAL_TICKS = 40` re-queues
all loaded chunks within `view-distance` (289 chunks) around every player
every 2 seconds, forever, even when the chunk has already been cleaned;
`SCAN_BUDGET_NANOS = 4_000_000` lets it spend up to 4 ms of every server tick
(up to ~80 ms per second of main-thread time). The `Server thread` used
~2 min CPU in 18 min (~11% of a core), and 17k block writes during the session
add block updates/chunk saves. This is not the 500% CPU source but it
aggravates tick time and log noise.

## Suggested mitigation (needs restart -> user approval)

1. Lower DH server-side generation: `maxGenerationRequestDistance` 512 -> 64
   (or 96), `maxSyncOnLoadRequestDistance` 1024 -> 256,
   `realTimeUpdateDistanceRadiusInChunks` 128 -> 64,
   `generationRequestRateLimit` 10 -> 2-3, `syncOnLoadRateLimit` 30 -> 10,
   `numberOfThreads` 5 -> 2, optionally `enableRealTimeUpdates = false`.
2. Optionally remove/disable server-side DH generation entirely if clients can
   live without LODs.
3. Change snowfix periodic rescan from 40 ticks to a long interval (e.g. 6000
   ticks) and/or only scan cleaned chunks once, rebuild jar and redeploy.
4. Restart the Minecraft container through the Wings power API; verify with
   `top -H` that `DH-World Gen Thread` count/CPU is low and that
   `Can't keep up` / `moved too quickly` lines stop.


## Applied fix set (2026-12-23, live server)

Live paths: `$V=/var/lib/pterodactyl/volumes/6af01242-c17e-4dec-8d1e-381d03c1ec43`.

- `config/DistantHorizons.toml` (backup `DistantHorizons.toml.bak-before-lag-fix-20261223`):
  `maxGenerationRequestDistance = 256`, `maxSyncOnLoadRequestDistance = 256`;
  generation speed settings restored to original values
  (`realTimeUpdateDistanceRadiusInChunks = 128`, `generationRequestRateLimit = 10`,
  `syncOnLoadRateLimit = 30`, `threadRunTimeRatio = "1.0"`, `threadPriority = 4`);
  `numberOfThreads = 4`.
- `config/c2me.toml` (backup `c2me.toml.bak-before-lag-fix-20261223`):
  global `globalExecutorParallelism = 5`; `[fixes] enforceSafeWorldRandomAccess = false`
  (hard `ConcurrentModificationException: ThreadLocalRandom accessed from a different thread`
  thrown by Frostiful `WindEntity` during worldgen aborted chunk/LOD generation; after the fix CME count is 0).
- snowfix 1.0.4: `RESCAN_INTERVAL_TICKS` 40 -> 600, `SCAN_BUDGET_NANOS` 4 ms -> 1 ms
  (old jar kept at `/var/backups/snowfix-20261223/snowfix-1.0.3.jar`).
- Host systemd timer `dh-renice.timer` (`/usr/local/bin/dh-renice.sh`, every 10 s)
  renices all `DH-*` threads of the server JVM to nice 19 (absolute `renice 19 -p TID`);
  Server thread and C2ME workers stay at nice 0.
- `mods/spark-1.10.53-fabric.jar` installed (Modrinth version `XGW2fviP`, SHA-512 verified) for live profiling.
- `mods/blossom-tpa-2.2.1+1.20.jar` + `mods/blossom-lib-2.5.4+1.20.jar` installed
  (Modrinth, SHA-512 verified) with `config/BlossomMods/BlossomTpa.json`
  (`cooldown = 120` s, `timeout = 60`s, `standStill = 3`s). Applies on next restart.
- `server.properties`: `difficulty=normal` (persisted); live command `difficulty normal`
  and `gamerule playersSleepingPercentage 0` (one sleeping player skips the night)
  were sent through the Pterodactyl client API.

### Verification evidence

- 75 s JFR profile (`/tmp/lag.jfr`, 27 384 `jdk.ExecutionSample`): `Server thread` 696 samples,
  only 2 in DH code; stalls are vanilla chunk lookups/synchronous `ServerChunkManager.getChunk`
  waiting on C2ME chunk loading, while DH threads consume CPU in worldgen/SQLite/LOD building.
  Container CPU quota was ~9.5 cores with 0.2-1.1 s throttling per 5 s window during the test.
- Restart 19:34 UTC (DH=4, C2ME=5, quota `CpuQuota=1000000 CpuPeriod=100000`):
  0 `Can't keep up`, 0 `moved too quickly`, 0 CME, 0 throttle observed with no players online.
- Live console commands confirmed in `latest.log`:
  `The difficulty has been set to Normal`,
  `Gamerule playersSleepingPercentage is now set to: 0`.
- TPA mod not yet active in the running JVM (requires restart); config prepared in advance.

### Live gameplay tweaks (same evening, applied without restart)

- `server.properties`: `view-distance=6`, `simulation-distance=4` (backup
  `server.properties.bak-before-vd-20261223`); takes effect on next restart.
- Snowball hit datapack `world/datapacks/snowball-hit` (namespace `snowballhit`,
  `pack_format 15`, active via `/reload`): tracks snowballs with `sb_age`, and from
  age 3 ticks checks `@e[type=!#snowballhit:nonliving,distance=..0.45]`
  (non-living entity type tag lists ~44 projectile/vehicle/display IDs with
  `required: false`). On hit: `damage @s 0.25 minecraft:thrown`, push 0.25 blocks
  along the dominant throw axis from stored `Motion[0]`/`Motion[2]`, snowball
  particle, kill snowball. Affects players and living mobs; creative players are
  immune (vanilla `/damage` rule).
- Player Locator Plus 2.2.0 was installed and removed again: its
  `fabric.mod.json` has a `client` entrypoint and client mixins, so vanilla
  1.20.1 clients cannot render it (the vanilla locator bar only exists in
  1.21.6+). No ready server-only 1.20.1 locator mod was found (Companion Locator
  requires the client; Compass Manhunt is compass/locator based).
- Server-side locator datapack `world/datapacks/player-locator` (namespace `ploc`,
  `pack_format 15`, generated by `gen_locator.py`, active via `/reload`):
  v1 (world-axis arrows, nearest player only) was replaced because the arrows were
  not camera-relative (always looked left) and only one player was shown.
  v2 every 10 ticks: stores `loc_px`/`loc_pz` (Pos x10) for all players, then for
  each viewer gets the yaw-only forward vector from a temporary
  `minecraft:marker` summoned at `^ ^ ^1` (`rotated as @s rotated ~ 0`), ranks all
  other players by squared distance in `loc_dx`/`loc_dz`/`loc_cd`, and shows the
  3 nearest in the actionbar: `<arrow> <name> <dist>m` separated by two spaces.
  Arrow comes from dot/cross of forward and target vectors: axis-aligned when
  `|cross|*100 <= 41*|dot|` (or `|dot|*100 <= 41*|cross|`), else diagonal
  quadrant (`↑ → ↓ ← ↗ ↘ ↙ ↖`, codes 1..8); name via
  `{"selector":"@p[tag=ploc_sN]"}`, distance via integer sqrt in `loc_dN`.
  Empty actionbar when alone. Objectives `loc_tmp, loc_px, loc_pz, loc_dx, loc_dz,
  loc_cd, loc_d1..3` (old `loc_dist` removed). Reloaded clean at 21:16 UTC;
  `show1_*`/`show2_*` command parse verified via console. Live 2-player check
  at 23:38 UTC (`ddking` + temporary offline account `LocatorTest`): each client
  showed the other with name, distance and a camera-relative arrow matching the
  dot/cross result (`↑ ddking 320m` on LocatorTest, `→ LocatorTest 208m` on
  ddking), verified from window captures. 3-player check at 23:44 UTC with a
  second temporary offline account `LocatorTest2` (separate instance
  `locator-test2`): `LocatorTest` had `loc_d1=1` (ddking) and `loc_d2=883`
  (LocatorTest2), i.e. the two-slot ranking/calc path works with 3 players;
  `ploc:viewer` ran 271 commands from console without errors. A visual capture
  of the two-entry actionbar was not possible because all three clients had the
  pause menu open at capture time.

- Held light source warmth mod `heldwarmth` 1.0.0 (source `heldwarmth/`,
  GPL-3.0-only, server-only): `mods/held-light-warmth-1.0.0.jar`. Frostiful
  1.0.11 warms only from block light at the entity position
  (`warmth = 2 * (lightLevel - 5)` while cold); the mod reads the luminance of
  the item in main/off hand (BlockItem default state luminance, lava bucket 15),
  treats it as a light source placed in the adjacent block
  (`lightLevel = luminance - 1`) and adds the same warmth with
  `HeatingModes.PASSIVE` via Thermoo 2.3.3 while `thermoo$isCold()`. Built with
  `gradlew build` against Thermoo 2.3.3 (Modrinth SHA-512 verified). Activated
  by the 22:25 UTC restart: startup log lists `heldwarmth 1.0.0`,
  `blossom-tpa 2.2.1+1.20` and `blossom-lib 2.5.4+1.20`, mods count 59,
  `server.properties` view-distance=6, simulation-distance=4.

- Player Locator Plus 2.2.0 (`player-locator-plus-2.2.0.jar`, GPL-3.0-or-later,
  client+server mod, counter-based locator bar on the XP bar) chosen to replace
  the actionbar locator. Modrinth SHA-512 verified
  (`50593e66...c7159f744`), SHA-256 `109c72eb7f63b154e767b65fb2adde03d14fc6ef08fb7044462e2e23e47fa76c`,
  4428772 bytes. Deployed 2026-12-24:
  server `$V/mods/player-locator-plus-2.2.0.jar` (mods count 60) and launcher
  modpack `/opt/mc-launcher-lite/instance/mods/player-locator-plus-2.2.0.jar`
  on LXC 141 (79 mods; cloth-config 11.1.165 and fabric-api 0.92.13 already
  present both sides). Launcher instance manifest
  `/api/v1/launcher/servers/koppany/instance` is now revision
  `1429a2aea3df3bc2`, lists the mod with the matching SHA-256 and the
  `/files/koppany/mods/...` download hash/size match. Client load checked in
  the `locator-test` instance: `player-locator-plus` appears in the Fabric mod
  list and the client joins the server without errors. The old
  `world/datapacks/player-locator` datapack was moved to
  `backup/player-locator-20261224` (server still has it in memory until the
  next restart). The server-side mod activates on the next server restart
  (no restart performed); live locator-bar verification with multiple players
  is pending that restart.

### Open points

- Re-test with a player: check `Can't keep up` / boat warnings with DH=4 + C2ME=5.
- Possible follow-up: narrow `dh-renice` to `DH-World Gen*` only if LOD delivery feels slow.
- TPA/BlossomTpa, view-distance=6, simulation-distance=4 and held-light-warmth
  are active since the 22:25 UTC restart (mods count 59).
- In-game confirmation pending for snowball damage/knockback (survival mode) and
  held-light warmth. The actionbar locator was confirmed live with 2 players
  (`ddking` + temporary `LocatorTest` account) before it was replaced by Player
  Locator Plus; the new locator bar still needs a multi-player check after the
  next server restart.
- Note: since the 22:25 UTC restart `logs/latest.log` stops after startup; live
  server console output is available via `docker logs` of the server container.


### BareLauncher 0.2.12: update-first Play gate and window-based running state (2026-12-24)

- **Update-first Play:** every Play click checks the signed update manifest
  before doing anything else. If a newer version exists the game does NOT
  start: the installer is downloaded automatically, a single-use
  pending-launch marker is written, and the installer takes over. The new
  launcher consumes the marker and resumes Play automatically once the
  session, instance and Java are ready. A failed or timed-out check (12 s)
  fails open so an unreachable update server cannot block launching.
- **Content sync before launch:** after the update gate, Play always runs a
  fresh server manifest sync (mods/configs) and only starts Minecraft when it
  finished. A failed sync aborts the launch and leaves an `ÚJRAPRÓBÁLÁS`
  retry button. This also fixes the missing client-side mod after an update
  published while the launcher was already open.
- **Running state waits for the window:** after the JVM starts the launcher
  shows `JÁTÉK INDUL…` / „A Minecraft indul…" and keeps the progress bar and
  slow-launch hint. `JÁTÉK FUT` appears only when `GameWindowProbe` detects
  the visible Minecraft window (Win32 `EnumWindows`, `GLFW30`/`LWJGL` class or
  `Minecraft` title for the launched PID). Non-Windows platforms treat the
  window as visible.
- Version bump to 0.2.12 (`Version.h`, `barelauncher.rc`, `BareLauncher.nsi`,
  `build-installer.ps1`); HMAC signing key embedded at configure time. New
  tests: `playBlocksLaunchUntilUpdateCheckAnswers`,
  `gameRunningStateWaitsForMinecraftWindow`; full ctest 44/44.
- Installer `BareLauncher-0.2.12-setup.exe` (15440812 bytes, SHA-256
  `de4e369a5c121dcfc8fdf453032f951059748e2499fb5f79092fee8754290fe3`)
  deployed to LXC 141 `/opt/mc-launcher-lite/updates/`; `config.json`
  `update.version = 0.2.12`, `update.sha256` set, backup
  `config.json.bak-before-0.2.12`; `mc-launcher-lite` active. Verified live:
  `/api/v1/updates/manifest` returns 0.2.12 with valid HMAC signature, the
  downloaded installer hash/size matches, root page links 0.2.12.
- **Manual action:** server restart is still needed to load the server-side
  Player Locator Plus jar and drop the old datapack; existing clients must
  relaunch/update BareLauncher to 0.2.12 (the update installs and resumes
  Play automatically).
