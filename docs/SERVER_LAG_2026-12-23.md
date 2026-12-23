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
