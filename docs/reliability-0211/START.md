# Resume here — local reliability review, not a live security assessment

Base b3032d8f16f9e920cf02fc574c97c2972360caca, branch docs/reliability-handoff-0211. WORK_STATE.md opening entry reports launcher 0.2.11 deployed. That is historical evidence only. Backend revision unknown. No live requests, production changes or update authorization. Never call a local result a confirmed production issue without matching the exact source revision to a release record.

Interrupt-safe protocol: read this file and only the chosen ticket. Check git status -sb and git diff -- <ticket paths>. Many unrelated local edits predate this review. Do not reset, stash, clean, stage all, edit existing dirty files, or build a release from this checkout. If scope conflicts, stop. Use a clean isolated checkout of the verified release for any later fix. No changes to auth, sessions, signing, updater, secrets, database, deployment, or reference/. No network tests. Do not weaken checks to make a test pass.

One ticket per change. Record before each pause in a sibling <ID>-progress.md: base SHA, status (not started / red / green / blocked), exact changed paths, command, observed vs expected result, next single action. If cut off, inspect diff first; never assume an edit or test completed. Re-run the failing test before changing code. If already green on the intended base, stop and reconcile versions. Only fix with explicit approval. No product changes requested in this pass.

## Checkpoint 2026-12-23 — notes complete for this pass

1. [B1](B1.md) — reproduced local news size mismatch. Cheapest: editorial workaround, no release. Existing three news tests green, added standalone diagnostic red on long fixture only.
2. [C2](C2.md) — probable reader reopen race, source only. Next investigation if authorized: deterministic UI test before edits. CMake target test_launcher_window, CTest name launcher_window.
3. [C1](C1.md) — reproduced one-pixel placement error. Smallest self-contained fix for a future client batch. CMake target test_launcher_gui, CTest name launcher_gui.

No emergency update justified by these tests. Before any later rollout: require the operator's release record for each affected component (version, source SHA, build ID, previous known-good artifact). Record unknowns as blocked, not passed. Preserve existing release verification. Do not mix client and service changes. Test the exact candidate offline and in approved staging, check the named behavior plus unchanged baseline, then ask for separate rollout approval. If a regression occurs stop promotion and use the existing approved rollback process; don't hand-edit manifests. Never paste secrets or raw production logs into tickets.

This is a limited offline functional review, not coverage of the whole product. No security assurance, external probes, live backend access, or production update. Security maintenance handoff: use the established owner-reviewed release checklist and existing regression results; track any missing sign-off as unknown. Do not infer deployment status from HEAD or local binaries.

Original queue: C1 inspect launcher/gui/WindowGeometry.cpp with launcher/tests/test_launcher_gui.cpp; B1 check the local news feed in lite-server/content.go. WORK_STATE.md 2026-12-22 records mc-launcher-lite. git ls-files lite-server returns nothing: do not substitute server/, force-add lite-server, or assume a clean worktree will contain that service. Obtain the corresponding source snapshot from the operator before any fix. Read sibling tickets if present; they supersede this initial queue. Use existing fixtures, not live accounts.
