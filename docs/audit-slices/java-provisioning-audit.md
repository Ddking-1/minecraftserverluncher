# Java Auto-Provisioning Audit (`audit/java-provisioning`)

Audit scope:
- [`launcher/launch/java/JavaProvisioner.h`](file:///D:/projektek/ai/minecraftserverluncher-audit/launcher/launch/java/JavaProvisioner.h)
- [`launcher/launch/java/JavaProvisioner.cpp`](file:///D:/projektek/ai/minecraftserverluncher-audit/launcher/launch/java/JavaProvisioner.cpp)
- [`launcher/tests/test_java_provisioning.cpp`](file:///D:/projektek/ai/minecraftserverluncher-audit/launcher/tests/test_java_provisioning.cpp)
- Build wiring for the test target in [`launcher/CMakeLists.txt`](file:///D:/projektek/ai/minecraftserverluncher-audit/launcher/CMakeLists.txt#L76-L84) (ignored stray duplicate `launcher/launch/java/test_java_provisioning.cpp` as requested).

## Build & Test Execution

- Configure: `cmake -S . -B build-audit -G Ninja` — **PASSED** (configured cleanly; note CMake warning at `launcher/CMakeLists.txt:379` that OpenSSL 3 DLLs were not found).
- Build: `cmake --build build-audit --target test_java_provisioning` — **FAILED** (compile error):
  - `JavaProvisioner.cpp:23:10: fatal error: QtCore/private/qzipreader_p.h: No such file or directory`
  - `test_java_provisioning.cpp:12:10: fatal error: QtCore/private/qzipwriter_p.h: No such file or directory`
  - Cause: `test_java_provisioning` in `launcher/CMakeLists.txt:83` omits `Qt6::CorePrivate` (unlike `launcher_minecraft` and `test_extract_natives`).
- Test: `ctest --test-dir build-audit -R java_provisioning --output-on-failure` — **NOT RUN / BLOCKED** by the `test_java_provisioning` build failure.
- Note: `cmake --build build-audit --target launcher_minecraft` **PASSED** (confirming `JavaProvisioner.cpp` compiles when `Qt6::CorePrivate` is linked).

## Remediation Status (2026-12-15)

All ten findings are fixed on `feat/instance-provisioning` and verified by the
full launcher suite (`ctest --test-dir build` → 40/40 passed).

| Finding | Status | Fix |
|---|---|---|
| `JP-01` | Fixed | `cancel()` and `~JavaProvisioner()` null the reply before aborting; `finished` handlers match the reply pointer and a generation counter. |
| `JP-02` | Fixed | The probe runs inside `runtime-staging` before `runtime/` is touched; a `runtime-backup` swap restores the previous runtime on any failure. |
| `JP-03` | Fixed | `setTransferTimeout`, streaming `readyRead` writes into a `QFile`, limits enforced while downloading. |
| `JP-04` | Fixed | `Qt6::CorePrivate` linked for `test_java_provisioning`. |
| `JP-05` | Fixed | Symlink entries rejected, short `fileData()` reads fail, POSIX executable bit set. |
| `JP-06` | Fixed | `https`-only `package.link`, `QJsonParseError`, non-negative size, URL-encoded query values. |
| `JP-07` | Fixed | `isProvisioned` validates `javaExe` with `PathGuards::pathInside` and compares architecture/imageType; `writeRecord` propagates write errors. |
| `JP-08` | Fixed | `probeRuntime` rejects a directory, uses `QProcess::nullDevice()` for stdin, checks the exit code and one bounded wait. |
| `JP-09` | Fixed | Zip-slip test asserts the failure, plus coverage for cancel, rollback, limits and the provisioning record. |
| `JP-10` | Fixed | `metadataUrl` uses the host OS instead of a hardcoded `windows`. |

## Summary by Severity

| Severity | Count | Findings |
|---|---:|---|
| Critical | 0 | — |
| High | 4 | `JP-01`, `JP-02`, `JP-03`, `JP-04` |
| Medium | 5 | `JP-05`, `JP-06`, `JP-07`, `JP-08`, `JP-09` |
| Low | 1 | `JP-10` |
| **Total** | **10** | |

---

## Findings

### [JP-01] High — Null-pointer dereference in `cancel()`, stale-reply hijacking, and `QNetworkReply` leak in `~JavaProvisioner()`

**Evidence:**
- `JavaProvisioner.cpp:291-301` (`cancel()`):
  ```cpp
  m_cancelled = true;
  if (m_reply) {
      m_reply->abort();
      m_reply->deleteLater();
      m_reply = nullptr;
  }
  ```
- `JavaProvisioner.cpp:315-323` (`fetchMetadata()` lambda) and `373-385` (`onDownloadFinished()`):
  ```cpp
  QNetworkReply *reply = m_reply;
  m_reply = nullptr;
  if (!reply)
      return;
  reply->deleteLater();
  if (m_cancelled)
      return;
  ```
- `JavaProvisioner.cpp:77-80` (`~JavaProvisioner()`): calls `cleanup()` only, never aborting or deleting `m_reply`.
- `JavaProvisioner.cpp:305, 315` and `365, 373`: `emit progress(...)` is called before `m_network->get(request)` without rechecking `m_cancelled` afterwards.

**Impact:**
1. **Crash on `cancel()`:** Qt's `QNetworkReply::abort()` emits `QNetworkReply::finished()` synchronously before returning. The connected slot runs inside `abort()`, sets `m_reply = nullptr`, and schedules `reply->deleteLater()`. When `abort()` returns to `cancel()`, line 296 executes `m_reply->deleteLater()` on a null pointer.
2. **Stale reply hijacking on `cancel()` + `start()`:** Neither `cancel()` disconnects `m_reply` nor do the `finished` handlers verify `sender() == m_reply`. If `finished` is queued and the caller invokes `cancel()` followed immediately by `start()`, the old reply's `finished` delivery reads the *new* `m_reply`, schedules `deleteLater()` on the active second request, and clears `m_reply`.
3. **Reply leak on destruction:** `m_reply` is owned by `m_network` (not `this`). Destroying `JavaProvisioner` mid-transfer leaves `m_reply` running and leaking until `m_network` is destroyed.
4. **Progress slot reentrancy:** Calling `cancel()` from a slot connected to `progress()` does not stop `fetchMetadata()` or `downloadArchive()` from immediately issuing a new `m_network->get(request)` with `m_cancelled == true` and `m_running == false`.

**Concrete Fix:**
- In `cancel()`: move `m_reply` to a local pointer before aborting, disconnect signals from `this`, then abort and schedule deletion:
  ```cpp
  m_cancelled = true;
  if (QNetworkReply *reply = std::exchange(m_reply, nullptr)) {
      reply->disconnect(this);
      reply->abort();
      reply->deleteLater();
  }
  cleanup();
  m_running = false;
  ```
- In `~JavaProvisioner()`: perform the same `m_reply` abort/disconnect/`deleteLater` teardown (without emitting signals) plus `cleanup()`.
- In both `finished` handlers: identify the reply via `auto *reply = qobject_cast<QNetworkReply *>(sender());`, return early after `reply->deleteLater()` if `!reply || reply != m_reply`, and only then clear `m_reply = nullptr`.
- Check `if (m_cancelled) return;` immediately after `emit progress(...)` in `fetchMetadata()` and `downloadArchive()`.

---

### [JP-02] High — Destructive `removeRecursively()` deletes working runtime before probe/rename, breaking rollback invariant

**Evidence:**
- `JavaProvisioner.h:21-23`: documents that *"a failed provisioning leaves the previous runtime untouched until the new one has been probed."*
- `JavaProvisioner.cpp:445-474` (`installArchive()`):
  - Line 446 calls `QDir(target).removeRecursively();` **before** moving `javaHome`/`staging` into `target` (lines 449, 455) and **before** `probeRuntime(javaExe, &version)` (line 463) and `version.major != m_request.javaMajor` (line 468).
  - Lines 464 and 469 again call `QDir(target).removeRecursively();` on probe failure.
  - All `removeRecursively()` calls (lines 429, 446, 450, 454, 456, 464, 469) discard the `bool` return value.

**Impact:**
- Any failure during `rename()` (e.g., Windows file lock / AV scan on new binaries), `probeRuntime()`, or major-version verification leaves the instance with **no Java runtime at all**, destroying the previously working runtime.
- If a file inside `runtime/` is locked on Windows, `QDir(target).removeRecursively()` returns `false` after partial deletion, causing `rename()` to fail with a half-deleted `runtime/` directory on disk.

**Concrete Fix:**
- Probe `javaExecutable(javaHome)` **inside `staging` before touching `target`**:
  ```cpp
  JavaVersion version;
  if (!probeRuntime(javaExecutable(javaHome), &version) || version.major != m_request.javaMajor) {
      QDir(staging).removeRecursively();
      finishWithError(...);
      return;
  }
  ```
- Perform a reversible swap:
  1. Remove any stale `runtime-backup` (fail if removal returns `false`).
  2. If `QDir(target).exists()`, `QDir().rename(target, backup)` (fail cleanly without losing `target` if locked).
  3. Rename `javaHome` to `target`; on failure, restore `QDir().rename(backup, target)` before failing.
  4. Write `runtime.json` (`writeRecord`); only after commit succeeds, remove `backup` and `staging`.

---

### [JP-03] High — Unbounded RAM buffering (post-hoc `kArchiveLimit`/`kMetadataLimit` checks) and missing network transfer timeout

**Evidence:**
- `JavaProvisioner.cpp:29-30`: `kMetadataLimit = 512 * 1024`, `kArchiveLimit = 512LL * 1024 * 1024`.
- `JavaProvisioner.cpp:329-333` (`fetchMetadata()`) and `393-401` (`onDownloadFinished()`): neither request connects `readyRead` or `downloadProgress`, nor sets `setReadBufferSize` or `setTransferTimeout`. Both call `reply->readAll()` after the entire response finishes and only then compare `body.size()` against the limit.

**Impact:**
- A malicious, compromised, or misbehaving server/redirect can stream multi-gigabyte data until the process runs out of memory (OOM crash) before `body.size() > kArchiveLimit` is ever reached.
- Even valid ~100–200 MB JRE archives are buffered entirely in `QNetworkReply` and copied into `QByteArray body` before touching disk (~2x memory spike).
- A stalled TCP connection hangs `JavaProvisioner` in `m_running == true` indefinitely because no `transferTimeout` is configured.

**Concrete Fix:**
- Set `request.setTransferTimeout(30000)` (or an explicit configurable timeout) on both `QNetworkRequest` instances.
- For metadata (`fetchMetadata()`): check `Content-Length` header if present and connect `QNetworkReply::readyRead` / `downloadProgress` to abort (`reply->abort()`) immediately when received bytes exceed `kMetadataLimit`.
- For archive (`downloadArchive()`): stream chunks on `QNetworkReply::readyRead` directly into a `QSaveFile` (or temp `QFile` in `instanceRoot`) while feeding `QCryptographicHash(QCryptographicHash::Sha256)` incrementally, aborting immediately if `Content-Length > kArchiveLimit` or cumulative written bytes exceed `kArchiveLimit`.

---

### [JP-04] High — `test_java_provisioning` target fails to compile (`Qt6::CorePrivate` missing)

**Evidence:**
- `launcher/CMakeLists.txt:76-84`:
  ```cmake
  target_link_libraries(test_java_provisioning PRIVATE Qt6::Core Qt6::Network Qt6::Test)
  ```
- `JavaProvisioner.cpp:23` includes `<QtCore/private/qzipreader_p.h>` and `test_java_provisioning.cpp:12` includes `<QtCore/private/qzipwriter_p.h>`.
- Observed compiler output on `cmake --build build-audit --target test_java_provisioning`: `fatal error: QtCore/private/qzipreader_p.h: No such file or directory` and `qzipwriter_p.h: No such file or directory`.

**Impact:**
- The `test_java_provisioning` binary cannot be built and the `java_provisioning` CTest suite cannot run at all.

**Concrete Fix:**
- Add `Qt6::CorePrivate` to `target_link_libraries(test_java_provisioning PRIVATE ...)` in `launcher/CMakeLists.txt:83` (matching `launcher_minecraft` and `test_extract_natives`).

---

### [JP-05] Medium — Unbounded ZIP decompression (zip bomb), silent 0-byte extraction on `fileData()` failure, unhandled symlinks, and missing POSIX executable bit

**Evidence:**
- `JavaProvisioner.cpp:183-211` (`extractArchive()`):
  - Does not check `info.size`, cumulative extracted bytes, or entry count before calling `reader.fileData(name)` (line 206).
  - Does not check `data.size() == info.size` or `reader.status() == QZipReader::NoError` before `out.write(data) != data.size()` (lines 206-208).
  - Only branches on `if (info.isDir)` (line 193); does not check `info.isSymLink` or `!info.isFile`.
  - Uses `QFile out(target)` without propagating executable permissions (`info.permissions`) on non-Windows (`#else` in `javaExecutable()`).
- Contrast with `launcher/launch/steps/ExtractNatives.cpp:23, 140, 150-155, 179-186`.

**Impact:**
- **Zip bomb / OOM / disk fill:** A small valid ZIP (< `kArchiveLimit`) with high compression ratio expands without bound in `reader.fileData(name)` and on disk.
- **Silent corruption:** If `reader.fileData(name)` fails decompression or CRC check and returns an empty `QByteArray`, `out.write(data) != data.size()` (`0 != 0`) evaluates to `false`, silently creating a 0-byte file and returning `true`.
- **Symlink entries:** Symlink entries in an archive are silently written as text files containing the link target rather than being rejected.
- **POSIX execution failure:** Extracted `bin/java` lacks `+x` permission on Linux/macOS.

**Concrete Fix:**
- Reject entries where `info.isSymLink` or `(!info.isDir && !info.isFile)`, and reject entries containing `\` if not expected (`ExtractNatives.cpp:159`).
- Enforce per-entry uncompressed size limit (`info.size < 0 || info.size > kMaxEntrySize`), total extracted size cap (e.g., `2 GiB`), and max entry count.
- Verify `data.size() == info.size` and `reader.status() == QZipReader::NoError`; use `QSaveFile` (or check `out.flush()` and `out.error()`).
- On non-Windows, apply safe executable permissions from `info.permissions` (or `QFileDevice::ExeOwner` for `bin/*` binaries) when `info.isFile`.

---

### [JP-06] Medium — Unvalidated `package.link` URL scheme (HTTP downgrade / `file://` read), loose Adoptium JSON parsing, and query injection in `metadataUrl()`

**Evidence:**
- `JavaProvisioner.cpp:92-99` (`metadataUrl()`): formats `architecture` and `imageType` directly with `.arg(architecture, imageType)` without URL encoding.
- `JavaProvisioner.cpp:101-133` (`selectPackage()`):
  - `QJsonDocument::fromJson(metadata)` without checking `QJsonParseError`.
  - `static_cast<qint64>(package.value("size").toDouble())` without checking type/finite/bounds (UB on `NaN`/`Inf`/overflow; accepts `<= 0` or `> kArchiveLimit`).
  - Accepts any non-empty `link` string without checking `QUrl::isValid()`, `!isRelative()`, or `scheme() == "https"`.
  - Does not check `binary.os` / `binary.architecture` / `binary.image_type` or `Package::isValid()` (`JavaProvisioner.h:45` only checks `checksum.size() == 64`, not hex digits or URL validity).
- `JavaProvisioner.cpp:367-370` (`downloadArchive()`) and `387-401` (`onDownloadFinished()`): passes `QUrl(m_package.link)` directly to `m_network->get()` with `NoLessSafeRedirectPolicy`, and never checks HTTP `200..299` status or `body.size() == m_package.size`.

**Impact:**
- If metadata is untrusted or intercepted before parsing, `package.link` can be `http://...` (allowing `http -> http` redirects and plaintext MITM since `NoLessSafeRedirectPolicy` only blocks `https -> http` downgrades) or `file:///...` (read by `QNetworkAccessManager`).
- `Package::isValid()` accepts non-hex 64-char checksums and arbitrary/invalid URLs.
- Caller-supplied `architecture` or `imageType` containing `&`/`?`/`#` injects arbitrary query parameters into the Adoptium API URL.
- Malformed JSON `size` values trigger undefined behavior in `double -> qint64` conversion, and truncated/mismatched-size downloads are not caught before hashing.

**Concrete Fix:**
- Build `metadataUrl()` with `QUrl` and `QUrlQuery::addQueryItem()`.
- Check `QJsonParseError` in `selectPackage()`; verify `size` is a JSON number within `(0, kArchiveLimit]`, and verify downloaded byte count equals `m_package.size` when provided.
- Enforce `QUrl url(link); url.isValid() && !url.isRelative() && url.scheme() == QLatin1String("https")` (and check `isHexSha256(checksum)`) in both `selectPackage()` and `Package::isValid()`, and re-validate in `downloadArchive()`.
- Verify HTTP status code is `200..299` when HTTP attributes are present.

---

### [JP-07] Medium — `isProvisioned()` trusts unvalidated `javaExe` paths in `runtime.json`, ignores `architecture`/`imageType`, and `writeRecord()` swallows write errors

**Evidence:**
- `JavaProvisioner.cpp:214-226` (`isProvisioned()`): reads `javaExe` from `runtime.json` and calls `QFileInfo::exists(QDir(instanceRoot).filePath(javaExe))` without `PathGuards::isSafeRelativePath` or `PathGuards::pathInside`, and without checking `architecture` or `imageType`.
- `JavaProvisioner.cpp:281-285` (`start()`): emits `finished(m_request.instanceRoot, javaExecutable(runtimeRoot(m_request.instanceRoot)))` rather than the `javaExe` checked by `isProvisioned()`.
- `JavaProvisioner.cpp:482-503` (`writeRecord()`): returns `void`; silently returns on `open()` failure (line 500-501); ignores `file.write()` result (line 502); uses `QIODevice::Truncate` instead of `QSaveFile`.

**Impact:**
- A tampered or stale `runtime.json` with `"javaExe": "../../anything"` or an absolute path like `"C:/Windows/System32/cmd.exe"` makes `isProvisioned()` return `true`, after which `start()` returns `runtime/bin/java.exe` even if that binary does not exist.
- Switching `Request::architecture` or `Request::imageType` for an instance silently reuses the wrong cached runtime.
- A disk-full or permission failure in `writeRecord()` leaves a missing or truncated `runtime.json` while `installArchive()` still emits `finished()`.

**Concrete Fix:**
- In `isProvisioned()`: check `QJsonParseError`, validate `PathGuards::isSafeRelativePath(javaExe)` and `PathGuards::pathInside(instanceRoot, resolved)`, verify `QFileInfo(resolved).isFile()`, and verify `resolved` matches `javaExecutable(runtimeRoot(instanceRoot))`.
- Check `architecture` and `imageType` when evaluating whether the cached runtime satisfies `Request`.
- Change `writeRecord()` to return `bool` using `QSaveFile` (`open`, `write`, `commit`), and call `finishWithError()` if it fails.

---

### [JP-08] Medium — Synchronous `probeRuntime()` freezes caller's event loop up to 42s, ignores exit code, and cannot be cancelled

**Evidence:**
- `JavaProvisioner.cpp:228-256` (`probeRuntime()`):
  - Calls `QFileInfo::exists(javaExe)` (true for directories) instead of `isFile()`.
  - Does not close child stdin (`setStandardInputFile(QProcess::nullDevice())`).
  - Blocks synchronously with `waitForStarted(20000)` + `waitForFinished(20000)` + `waitForFinished(2000)`.
  - Never checks `process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0` before calling `JavaVersionParser::parseFromJavaVersionOutput(output)`.
- `JavaProvisioner.cpp:423-475` (`installArchive()`): executes both `extractArchive()` and `probeRuntime()` synchronously inside `onDownloadFinished()`.

**Impact:**
- Calling `start()` on the GUI thread blocks the Qt event loop during extraction and for up to 42 seconds if `java` hangs; `cancel()` cannot interrupt either operation.
- A crashing or failing `java` binary (non-zero exit code) that prints any number in an error message (e.g., error code or path containing `21`) can be misparsed as a valid `JavaVersion`.

**Concrete Fix:**
- Require `QFileInfo(javaExe).isFile()` (and `isExecutable()` on POSIX), attach `QProcess::nullDevice()` to stdin, and fail unless `process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0`.
- Make `installArchive()` asynchronous: extract on a worker thread (checking a cancellation flag) and probe via asynchronous `QProcess` signals + `QTimer` timeout (similar to `VerifyJava.cpp:31-47`) so `cancel()` can kill the probe immediately.

---

### [JP-09] Medium — False-pass Zip-Slip test and missing coverage for async, rollback, probe, and limit paths

**Evidence:**
- `launcher/tests/test_java_provisioning.cpp:143-163` (`extractArchiveNeverEscapesDestination()`):
  - Uses `QZipWriter::addFile("../escaped.txt", ...)`, which strips `../` before `extractArchive()` ever sees it (a Qt behavior already documented in `launcher/tests/test_extract_natives.cpp:114-117`).
  - Does not assert `QVERIFY(!JavaProvisioner::extractArchive(...))` or check `error`: if `extractArchive()` succeeds and extracts `out/escaped.txt`, the test still passes.
- `launcher/tests/test_java_provisioning.cpp:1-203` has zero tests for:
  - `start()`, `cancel()`, `~JavaProvisioner()` mid-flight, HTTP errors, redirects, `kMetadataLimit`, `kArchiveLimit`, or download checksum mismatch.
  - `installArchive()` rollback (preserving an existing `runtime/` when `probeRuntime()` fails or reports a mismatched major).
  - `probeRuntime()` (valid version output, timeout, non-zero exit).
  - `extractArchive()` zip-bomb/size cap, CRC-corrupt entry (`fileData()` returning empty), symlink entry, or `a/../../evil.txt` / backslash / colon traversal.
  - `isProvisioned()` traversal `javaExe` or corrupt `runtime.json`.

**Concrete Fix:**
- Rewrite `extractArchiveNeverEscapesDestination()` using raw stored ZIP bytes (matching `test_extract_natives.cpp:118-160`) with `"a/../../escaped.txt"`, `"..\\escaped.txt"`, and `"C:escaped.txt"`, asserting `QVERIFY(!JavaProvisioner::extractArchive(...))` and `!error.isEmpty()`.
- Add a local `QTcpServer` (or fake `QNetworkAccessManager` / `QNetworkReply`) test suite covering `start()`, `cancel()` during an active reply, destruction mid-flight, size-limit abort, rollback preservation of an existing `runtime/`, `probeRuntime()`, and `isProvisioned()` path-guard rejection.

---

### [JP-10] Low — `metadataUrl()` hardcodes `os=windows` while `javaExecutable()` supports non-Windows `#else`

**Evidence:**
- `JavaProvisioner.cpp:95-96`: `metadataUrl()` hardcodes `&os=windows&vendor=eclipse`.
- `JavaProvisioner.cpp:140-147`: `javaExecutable()` uses `#ifdef Q_OS_WIN ... "bin/java.exe" #else ... "bin/java"`.

**Impact:**
- On non-Windows hosts, `JavaProvisioner` requests and downloads a Windows `.zip` containing `bin/java.exe`, then `locateJavaHome()` searches for `bin/java` and fails with `"the java archive has no bin/java entry"`.

**Concrete Fix:**
- Select the `os` query parameter via `#ifdef Q_OS_WIN` / `#elif defined(Q_OS_MACOS)` / `#else` (or a field on `Request`), and handle `.tar.gz` or restrict provisioning to platforms whose archive format `JavaProvisioner` supports.
