# TASK: Real native extraction

Branch: `fix/native-extraction`
Status: brief, supervisor-verified facts included.

## The gap

`launcher/launch/steps/ExtractNatives.cpp` creates the natives directory and
emits `readyForLaunch()`. Nothing is extracted. LWJGL then fails with
`UnsatisfiedLinkError`. The header blames DECISION-005, but DECISION-005 is
decided: `version.json` is the metadata source. The stated blocker is gone.

## Supervisor-verified facts (do not re-derive, these were built and run)

1. **Qt has a working zip reader, but only through the private module.**
   Verified on this machine with Qt 6.6.3 mingw_64:
   - headers: `<QtCore/private/qzipreader_p.h>`, `<QtCore/private/qzipwriter_p.h>`
   - CMake: `target_link_libraries(<target> PRIVATE Qt6::Core Qt6::CorePrivate)`
   - `QZipReader::isReadable()`, `::count()`, `::fileInfoList()`, `::fileData(name)`
   - `QZipReader::fileInfoList()` returns `QZipReader::FileInfo { filePath, size, isFile, isDir, ... }`
   - `QZipWriter::addFile(name, QByteArray)` works.
   A scratch project built and ran: it wrote 3 entries and read them back.
   **Do not add QuaZip, minizip or any new dependency.**

2. **CRITICAL TRAP: `QZipWriter` sanitises entry names.** Writing the entry
   `../evil.dll` and reading it back yields `evil.dll`. Qt strips the `..`.
   Therefore a traversal test built with `QZipWriter` proves nothing.
   Build the malicious jar **by hand as a stored (uncompressed) zip**: local
   file header `PK\x03\x04` with the raw name bytes, then the central directory
   `PK\x01\x02` with the same name, then the end record `PK\x05\x06`. Roughly
   120 lines of byte writing in the test. The guard must reject the entry when
   it does validate the name, so the test asserts `failed()` and that no file
   appeared outside the natives dir.

3. **Existing metadata shape** (`ResolveLibraries.cpp:219-260`): each entry in
   `version.json` `libraries` is an object `{ "path", "sha1", "url" }` resolved
   under `instance->libDir()`. Entries may carry `"classpath": false`.
   Extend that same object; do not invent a parallel structure.

4. **Paths**: `MinecraftInstance::libDir()`, `::nativesDir()` (=
   `gameRoot + "/bin/natives"`), `::instanceRoot()`. `GamePaths::safeNativesDir`
   already exists for containment.

5. **Step contract** (`launch/LaunchStep.h`): `executeTask()` must emit exactly
   one of `readyForLaunch()` / `failed(reason)`; `logLine(QString)` appends to
   the launch log. `LauncherPartLaunch` already takes a `ResolveLibraries*`
   constructor parameter added on `fix/launch-command-reconstruction` — use the
   same pattern, do not invent another.

## What to build

1. **Metadata**: a library entry may set `"natives": true`. The platform is
   derived from the entry's `path` string, with one explicit, testable helper:
   `NativePlatform classifyNativesPath(const QString &relPath)` returning
   `Windows`, `WindowsArm64`, `Linux`, `MacOS`, `Other`.
   Match the standard classifier suffixes (`-natives-windows`,
   `-natives-windows-arm64`, `-natives-linux`, `-natives-macos`). Expose the
   helper so a test can assert all five classifications on this machine
   regardless of the host OS.

2. **ResolveLibraries** gains `[[nodiscard]] QStringList nativeJars() const`,
   filled during `executeTask()` with the absolute paths of the jars that were
   downloaded, exist on disk, and are `"natives": true` **and** classify to the
   current host platform. It must not re-download or re-verify anything.

3. **ExtractNatives**:
   - takes `ResolveLibraries*` (defaulted `nullptr`, like the launch step does);
   - cleans the natives dir before extracting: only the files it owns (confirm
     the dir path is the expected `nativesDir()` under the instance root first,
     refuse otherwise);
   - opens each native jar with `QZipReader`, iterates `fileInfoList()`, and for
     each file entry:
     - reject if the name is absolute, contains `..`, or contains `:`
       (reuse/extend the same predicate shape as `isSafeRelativePath` in
       `ResolveLibraries.cpp`; keep one implementation, do not fork it);
     - reject an entry whose uncompressed `size` exceeds a fixed cap (e.g.
       64 MiB) so a crafted jar cannot exhaust the disk;
     - write only allowed extensions for the host platform
       (`.dll` on Windows, `.so` on Linux, `.dylib` on macOS); silently skip
       others with a log line, do not fail the whole launch for a stray `.txt`;
     - resolve the destination and verify it is inside `nativesDir()` before
       writing;
     - write atomically (`QSaveFile`) and overwrite stale files.
   - emit one `logLine` summarising how many files were extracted.

4. **CMake**: link `Qt6::CorePrivate` only where it is needed. If adding it to
   `launcher_launch` or the test target pulls private headers into a public
   header, keep the includes in the `.cpp` only. Do not widen the private
   dependency to unrelated targets.

## Tests first (`launcher/tests/test_extract_natives.cpp`, registered as `extract_natives`)

Write them, run them, capture the real failure output, then implement.

1. A `natives-windows` jar containing `lwjgl.dll` extracts it into the natives
   dir with identical bytes (build the jar with `QZipWriter`).
2. A `natives-linux` jar on a Windows host extracts nothing (classification
   test, host-independent through the helper).
3. A hand-built jar with an entry named `../../evil.dll` fails the step and
   writes nothing outside the natives dir.
4. An entry with a disallowed extension (`.txt`) is not written, and the step
   still succeeds for the rest of the jar.
5. A stale file from a previous run is gone after a successful extraction.
6. `classifyNativesPath` returns the right value for all five suffixes.

Follow the existing test style: the newer launch tests use a small `check()`
helper with `std::fprintf`; match `test_launch_command.cpp`.

## Verify (real output, paste it)

```
$env:PATH = "C:\Qt\6.6.3\mingw_64\bin;C:\Qt\Tools\mingw1120_64\bin;C:\Qt\Tools\CMake\bin;C:\Qt\Tools\Ninja;" + $env:PATH
$env:QT_QPA_PLATFORM = "offscreen"
cmake --build build-sync -j 4
ctest --test-dir build-sync --output-on-failure
```
Baseline on master: 33/33. It must be 34/34 (or whatever the exact count is
after registering; state the real number).

## Rules

- Branch only. Never master.
- Docs in the same commit: `docs/CHANGELOG.md`, `docs/PROGRESS.md`,
  `docs/WORK_STATE.md`, `docs/AI_CONTEXT.md`.
- Do not weaken any existing path guard.
- Do not add a dependency.
- One focused commit, then push.
- Never fake green. Paste the real output.

## Out of scope

- Downloading natives jars (`ResolveLibraries` owns downloads).
- Java version checks (`VerifyJava`).
- Wiring the GUI.
