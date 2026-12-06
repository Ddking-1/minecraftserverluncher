# TASK: Launch command reconstruction (milestone 1)

Branch: `fix/launch-command-reconstruction`
Owner: delegated worker, supervised and verified by the supervisor.

## Why this exists

The launch pipeline is wired: `MinecraftInstance::createLaunchTask`
(`launcher/minecraft/MinecraftInstance.cpp:139-150`) appends ClaimAuthSession,
ResolveLibraries, ResolveAssets, ExtractNatives, VerifyJava and
LauncherPartLaunch. The command line it produces is not runnable.

Measured defects, each with a file and line:

1. `launcher/launch/steps/LauncherPartLaunch.cpp:54` passes the literal string
   `__CLASSPATH__` as the classpath. No code ever replaces it. The comment says
   "filled by library resolver", and nothing does.
2. `LauncherPartLaunch.cpp:55` hardcodes `net.minecraft.launcher.Main` as the
   main class. No metadata carries a main class, so the value cannot be right
   for any real client.
3. `ResolveLibraries` downloads `libraries[]` but never publishes the resolved
   jar paths. There is no way for the launch step to learn them.
4. The Minecraft client jar itself is never part of the classpath. Nothing in
   the launcher downloads or references it.
5. `LauncherPartLaunch.cpp:152` puts the session token on the command line as
   `--accessToken`, so any local process can read it from the process list.
   `core/GameLauncher` already does this correctly through
   `MCSERVER_SESSION_TOKEN` in the environment; the launch step does not use it.
6. `PackProfile::save()` (`launcher/minecraft/PackProfile.cpp`) rewrites
   `version.json` from the component list alone, so a save deletes the
   `libraries` and `asset_index` keys that `ResolveLibraries` and
   `ResolveAssets` read. Saving an instance silently breaks the next launch.

## Scope of THIS task

Make the assembled command line correct and prove it with tests. Do not wire the
GUI, do not extract natives, do not download the client jar from the network.

### 1. Extend the version metadata model

`version.json` is the contract. Extend it, keeping the existing keys working:

```
{
  "components": [ { "uid": "...", "version": "...", "name": "..." } ],
  "main_class": "net.minecraft.client.main.Main",
  "client_jar": { "path": "versions/1.21.11/1.21.11.jar", "sha1": "<40 hex>", "url": "..." },
  "libraries": [ { "path": "...", "sha1": "...", "url": "...", "classpath": true } ]
}
```

Rules:
- `main_class` is required to launch. An empty or missing value is a hard
  failure with a message that names the missing key.
- `client_jar` is optional in the model (a test instance may have none), but
  when present it is downloaded and hash-verified exactly like a library, and it
  goes **first** on the classpath.
- A library entry with `"classpath": false` is downloaded but left off the
  classpath (natives-only artifacts). Absent means `true`.
- Every path stays inside the libraries dir. Reuse the existing
  `isSafeRelativePath` and `pathInside` guards; do not weaken them.

### 2. Publish the resolved classpath

`ResolveLibraries` must expose the ordered list of absolute jar paths it
resolved, so the launch step can build the classpath from real files rather
than a placeholder. Keep the accessor simple and const; a `QStringList` is
enough. Do not hand raw metadata strings to the launch step, only paths that
already passed the guards and exist on disk.

### 3. Rebuild the command line in LauncherPartLaunch

- `-cp` takes the real classpath built with `GamePaths::buildClasspath`
  (`launcher/core/GamePaths.cpp`), which rejects jars outside the library dir.
- The main class comes from `version.json` `main_class`, never a literal.
- The token leaves the command line. Put it in the environment under
  `MCSERVER_SESSION_TOKEN` (same name `core/GameLauncher` uses) and pass the
  username and uuid on the command line as before. Add a test that asserts the
  token string never appears in `buildJvmArgs()` or `buildGameArgs()`.
- Empty classpath or empty main class is a failure with a specific message, not
  a JVM crash.
- `--assetIndex <id>` is emitted, read from the same `asset_index.id` that
  `ResolveAssets` already consumes. The game uses it to find its assets; without
  it the client starts and then fails to load them.
- Server selection uses `--quickPlayMultiplayer <address>` (with `:port`
  appended when a port is set), not `--server` and `--port`. Those two were
  removed in 1.20 (23w14a), so on the targeted 1.21.11 the current code's join
  target is silently ignored.
- Do not emit `--userType`; it was removed in 1.21.9 (25w32a).

Argument facts verified against the Minecraft wiki, Java Edition client command
line arguments page.

### 4. Stop PackProfile from destroying metadata

`PackProfile::save()` must merge: read the existing `version.json`, replace only
the `components` key, keep every other key byte-for-byte. Add a regression test
that writes a `version.json` with `libraries` and `asset_index`, calls save, and
asserts both survive.

## Tests you must add

All go into existing test targets or one new `test_launch_command` target:

1. `main_class` from metadata reaches the command line verbatim.
2. Missing `main_class` fails with a message naming the key.
3. The classpath contains the resolved library jars and the client jar, in that
   order, joined with the platform separator.
4. A library marked `"classpath": false` is downloaded but absent from the
   classpath.
5. The token appears nowhere in the argument lists.
6. `PackProfile::save()` preserves `libraries` and `asset_index`.
7. A traversal path in `client_jar.path` is rejected.
8. `--quickPlayMultiplayer` is emitted for a target with and without a port, and
   `--server`/`--port` are absent.
9. `--assetIndex` carries the id from `asset_index.id`, and a missing
   `asset_index` fails with a message naming the key.

Tests must fail before the change. Run them, see them fail, then implement.

## Build and verify

PATH prefix used on this machine:

```
C:\Qt\6.6.3\mingw_64\bin;C:\Qt\Tools\mingw1120_64\bin;C:\Qt\Tools\CMake\bin;C:\Qt\Tools\Ninja
```

`QT_QPA_PLATFORM=offscreen` for Qt widget tests.

```
cmake --build build-sync -j 4
ctest --test-dir build-sync --output-on-failure
```

The full suite must stay green: 31 tests existed before, the count rises by the
new ones. Quote the real ctest summary line.

## Rules

- Branch `fix/launch-command-reconstruction` only.
- No `reference/` scanning. Targeted reads only.
- No new services, no new dependencies.
- Keep the GPL header comment style used in the touched files.
- Update `docs/CHANGELOG.md`, `docs/PROGRESS.md`, `docs/WORK_STATE.md` and
  `docs/AI_CONTEXT.md` in the same commit.
- Commit and push are part of the task.

## Out of scope

- GUI Play button (next task).
- Real native extraction (next task).
- Downloading the client jar from the network at runtime beyond what
  `client_jar.url` already implies.
- Any change to the backend or the Velocity plugin.
