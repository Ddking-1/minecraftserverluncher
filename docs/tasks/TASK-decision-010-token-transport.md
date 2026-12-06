# TASK: DECISION-010 — Trusted-launch token transport and player identity binding

## Goal

Record an architecture decision that fixes the broken trusted-launch path. Today the
Velocity plugin requires a `minecraftserverlauncher-token` GameProfile property
(`velocity/.../LauncherVelocityPlugin.java:43`), but the launcher cannot write that
property, so the channel does not exist. Worse, the proxy validates a token without
binding it to the joining player, so a valid token can be replayed under any username.

This task produces **documentation only**. No product code, no build changes.

## Branch

`docs/decision-010-token-transport`

## Required skills (load these, in this order)

1. `writing-plans` — structure the decision before writing prose.
2. `verification-before-completion` — before you report anything as done.
3. `deslop-writing` — the decision text must read as plain technical prose.

Do not load or use `windows-window-inspect`; it is not available on this branch.

## Measured evidence you must reproduce or cite verbatim

The supervisor ran the real backend (`127.0.0.1:18099`, isolated throwaway SQLite DB,
two accounts `alice010` / `bob010`) and obtained:

| Case | Result |
|---|---|
| Alice's real access token + admin header | `200 {"status":"ok"}` |
| Fabricated token | `200 {"status":"denied"}` |
| Alice's token, no admin header | `401` |
| Alice's token presented as a different player | `200 {"status":"ok"}` |

Root causes, verified in source:

- `server/api/proxy.go:14` — `proxyAuthRequest` has exactly one field, `access_token`.
  The proxy never sends the joining player's identity, and the response is
  `{"status":"ok"}` with no identity in it.
- `server/api/proxy.go:70` — the endpoint answers "is this token valid", never
  "does this token belong to this player".
- `velocity/.../LauncherVelocityPlugin.java:106` — the player is authorized by UUID
  only after a token check that is not tied to that UUID.
- `launcher/game/MinecraftLauncher.cpp:33-35` — `--username` and `--uuid` are caller
  supplied; nothing prevents a mismatch with the token.
- `server/database/accounts.go:198-205` — `accounts` has `username` but no
  Minecraft UUID column; `sessions` (`:224-233`) links to `account_id` only.

State these as measured facts, and mark clearly which ones you re-verified yourself.

## Decision content that must appear

Write `DECISION-010` in `docs/DECISIONS.md` following the existing format
(Date, Status, Decision, Reason, Alternatives, Consequences, Affected files,
Reversible, Legal review required).

It must contain:

1. The problem statement above, including that the GameProfile property channel is
   **not viable** for a vanilla client because profile properties are populated by
   the Mojang session server, not by the launcher.
2. Three alternatives, at least: (a) Fabric client mod carrying the token,
   (b) own authlib-injector / Yggdrasil-compatible auth endpoint, (c) username+IP
   ticket. Option (c) must be **rejected explicitly** with the AGENTS.md security
   rule as the reason: a username alone is never a trust basis.
3. The chosen path: **client mod carrying the token, plus a backend-issued signed
   identity assertion**. The mod is not trusted; the signature and the identity
   binding are.
4. Mandatory security requirements for the implementation task:
   - backend issues an assertion binding account id, Minecraft UUID and username,
     with a short expiry;
   - the proxy compares the assertion's UUID/username to the joining player and
     disconnects on mismatch;
   - assertion is single-use or short-lived, so replay under another player fails;
   - fail-closed when anything is missing or unverifiable;
   - the client is never the authority (restate the invariant).
5. The ordering constraint: the client-mod payload must be available before the
   proxy's authorization decision. If the payload arrives only after `PostLogin`,
   say so plainly and name the required change. Do not assume the timing works.
6. A regression-test requirement for the follow-up task: the impersonation case must
   become a failing-then-passing test (`TestProxyAuthBindsIdentityToPlayer` or
   equivalent).
7. Explicit "not in this task" list: no Go changes, no Java changes, no launcher
   changes, no schema migration.

## Files you may touch

- `docs/DECISIONS.md` (append DECISION-010)
- `docs/TOKEN_TRANSPORT.md` (new, short design note for the implementation task)
- `docs/AI_CONTEXT.md` (correct the stale claims about this gap)
- `docs/WORK_STATE.md`
- `docs/PROGRESS.md`
- `docs/CHANGELOG.md`

## Files and directories you must NOT touch

- `reference/` (read-only, and do not scan it recursively)
- `.env`, `runner.env`, any secret or credential file
- `server/**` (no Go changes)
- `velocity/**` (no Java changes)
- `launcher/**` (no C++ changes)
- `.agents/**`, `skills/**`
- `docs/DECISIONS.md` entries numbered below 010 (do not rewrite history)
- Any file belonging to another branch or another worker

## Acceptance criteria

- `DECISION-010` exists with the full format and a Status line that reflects reality
  (an owner decision recorded here; implementation is a separate task).
- The measured evidence appears, and is labelled as measured rather than assumed.
- The rejected alternative is rejected for the stated security reason, not for
  convenience.
- The chosen path's security requirements are concrete enough to implement and test.
- The timing risk is stated as an open item unless you verified it.
- `docs/TOKEN_TRANSPORT.md` names exactly which files the implementation task will
  change, and which are out of scope.
- `AI_CONTEXT.md` no longer claims the GameProfile property is the working transport.
- No product code changed.

## Checks to run

```powershell
git status --short
git diff master...HEAD --stat
git diff --name-only master...HEAD          # must be docs/ only
Select-String -Path docs/DECISIONS.md -Pattern 'DECISION-010'
Select-String -Path docs/TOKEN_TRANSPORT.md -Pattern 'UUID'
git log --oneline -3
```

Go checks are **not** required because no Go file changes. Say so explicitly in your
report instead of implying you ran them. If you do touch a Go file, that is a brief
violation.

Note for the record: `gofmt -l` reports every Go file on this Windows checkout because
`core.autocrlf=true` gives the files CRLF endings. That is not a formatting defect.
Do not "fix" it and do not reformat product code.

## Required report format

```
STATUS:
BRANCH:
COMMIT:
FILES:
TESTS:
SECURITY NOTES:
DOCUMENTATION:
MANUAL USER ACTIONS:
NEXT TASK:
```

`NEXT TASK` must be a one-line proposal for the implementation task, with the
regression test named.

## Git obligations

Create the commit on `docs/decision-010-token-transport` and push it to `origin`.
Never force-push. Never commit to `master`. If the push fails, report the exact
error as a blocker; do not claim success.
