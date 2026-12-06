# TASK: Play button, launch panel, and a real visual design for the launcher

Branch: `feat/launcher-play-and-design`
Status: brief only, not started. Starts after `fix/launch-command-reconstruction`
is merged, because both touch `launcher/gui/MainWindow.*` and
`launcher/CMakeLists.txt`.

## What exists today, measured

`launcher/gui/MainWindow.cpp` is 789 lines and contains: backend URL field,
login/logout buttons, RAM slider, offline mode checkbox, news/crash/modpack
buttons, a skin preview and a status bar. Nothing else.

Three specific gaps, each verified in the source:

1. **No Play button and no instance awareness.** `MainWindow` has no
   `InstanceList` member. `main.cpp` builds an `InstanceList`, loads it, and
   prints the instances to the log, then drops it. The window and the instance
   list never meet. `MinecraftInstance::createLaunchTask` has no caller outside
   tests.
2. **No launch feedback.** `LaunchTask` emits `logLine`, `stateChanged`,
   `succeeded` and `failed`. Nothing is connected to any of them, so a launch
   would be invisible and a failure silent.
3. **No visual design.** There is no `.qss` file, no `setStyleSheet` call for
   the window, no `.qrc` resource. The launcher is stock Qt widgets. This is not
   a bug, it is an unfinished product, and it is the first thing a player sees.

## Part 1: Wire the launch (correctness)

- `MainWindow` gains the instance list (owned or injected; injection is better
  because `test_main_window` already constructs the window bare).
- The window shows the selected instance's name and a Play button.
- Play is enabled only when: an instance is selected, a session exists
  (`SessionManager::currentSession()` is non-null), and not already launching.
- Play calls `instance->createLaunchTask(session, target)`, connects
  `logLine` to a visible log view, `failed` to a readable error panel, and
  `succeeded` to a running state, then calls `start()`.
- When the process ends (the task reports failure after `succeeded()` for a
  crashing game, see the note in `LaunchTask.h`), the button returns to Play.
- Offline mode must block Play with an explanation, because the launch depends
  on the backend session.
- `main.cpp` hands its loaded list to the window instead of printing and
  discarding it.

**Java path resolution is part of this.** `MinecraftInstance::setJavaPath` is
called only from `load()` (from `launcher.json`) and from nowhere in production
code, so a fresh instance has an empty Java path and `VerifyJava` fails the
launch with "no Java runtime configured". `JavaDetector::detectJava24()` already
exists and returns a usable path or an empty string; it is called only from
`JavaDetector` itself. Wire it: when the instance has no Java path, ask
`JavaDetector`, use the result for the launch, and persist it so the next launch
does not re-detect. When detection finds nothing, say so in the UI with the
detail that matters (no Java 21+ found, install one) instead of failing inside
the pipeline.

Keep the existing session/login behaviour intact. The existing
`test_main_window` tests must keep passing.

## Part 2: Visual design (this is the part that needs care)

Read `.agents/skills/ui-design/SKILL.md` and `.agents/skills/frontend-design/SKILL.md`
before writing any style code. Also read `.agents/skills/deslop-ui/SKILL.md` and
treat its list as things to avoid.

Constraints:
- Qt widgets only, styled with a single `.qss` resource. No new dependency, no
  QML rewrite.
- One coherent palette, defined once at the top of the `.qss` in comments and
  used through named values in the code that builds widgets. No per-widget
  inline colors scattered through `MainWindow.cpp`; the existing
  `setStyleSheet("color: #d33;")` in `LoginDialog.cpp` is the only exception and
  may stay.
- Typography: pick a small scale (3-4 sizes) and apply it consistently.
- Spacing: one spacing scale, used through layout margins and spacing.
- The window must stay usable at 1024x700 and readable at 150% DPI.
- Focus states must be visible on every interactive widget, because this is a
  keyboard-reachable application.
- Disabled states must be distinguishable from enabled ones without relying on
  color alone.
- No decorative gradient blobs, no glowing borders, no nested card-in-card
  layouts, no emoji as icons.

Do not invent a fake logo or brand mark.

## Tests

Qt Test, offscreen (`QT_QPA_PLATFORM=offscreen`, already how the widget tests
run):

1. Play is disabled with no session.
2. Play is disabled with no instance selected.
3. Play is disabled in offline mode, and the status text says why.
4. Selecting an instance and having a session enables Play.
5. A task that fails produces visible error text (feed a fake/aborted task, do
   not start a real JVM).
6. The log view receives lines from `logLine`.

Do not start a real Java process in tests. `LauncherPartLaunch` already refuses
to run without a Java path; use a task whose steps fail early.

## Verify

```
$env:PATH = "C:\Qt\6.6.3\mingw_64\bin;C:\Qt\Tools\mingw1120_64\bin;C:\Qt\Tools\CMake\bin;C:\Qt\Tools\Ninja;" + $env:PATH
$env:QT_QPA_PLATFORM = "offscreen"
cd D:\projektek\ai\minecraftserverluncher
& "C:\Qt\Tools\CMake\bin\cmake.exe" --build build-sync -j 4
& "C:\Qt\Tools\CMake\bin\ctest.exe" --test-dir build-sync --output-on-failure
```

Baseline is the post-launch-fix count. The suite must be fully green, and you
must quote the real ctest summary.

## What you cannot verify

You cannot see the window. Do not claim the design looks good. State plainly
that the visual result needs a human look, and describe what you changed so the
owner knows where to look.

## Rules

- Branch only. No master commits.
- Docs in the same commit: `docs/CHANGELOG.md`, `docs/PROGRESS.md`,
  `docs/WORK_STATE.md`, `docs/AI_CONTEXT.md`.
- No unrelated refactors. `MainWindow.cpp` may grow, but do not reformat it.
- Commit and push as part of the task.

## Out of scope

- Instance creation UI (there is no wizard yet; that is its own task).
- Mod management UI.
- Real native extraction.
- Any backend change.
