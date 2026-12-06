# TASK: Account identity is case-sensitive, the proxy check is not

Branch: `fix/account-identity-collation`
Status: brief only, not started. Starts after `fix/launch-command-reconstruction`
lands, because both touch `docs/` in the same commit series.

## The gap, measured

SQLite's `TEXT NOT NULL UNIQUE` compares bytes, not case. A throwaway program
against `modernc.org/sqlite` inserted `Alice` and then `alice` into a table
declared exactly like `accounts` (`server/database/accounts.go:198-200`). Both
inserts succeeded and the table held two rows.

The proxy check uses a case-insensitive comparison
(`server/api/proxy.go:54`):

```go
acc, err := s.db.AccountByID(accountID)
if err != nil || !strings.EqualFold(acc.Username, username) {
```

Minecraft player names are case-insensitive. So `Alice` and `alice` are the same
player to every Minecraft server, but two different accounts in this database,
and the proxy treats them as interchangeable.

Concrete abuse: register `ALICE` while the real player is `Alice`. Sign in to
`ALICE`. The proxy compares `EqualFold("ALICE", "ALICE")` and admits the
connection. Every backend Minecraft server sees the name `ALICE`, which is the
same player as `Alice`. The attacker plays under the victim's name.

This is a smaller hole than the one closed in `cdf10cb` because it needs a
registration race rather than a stolen token, but it is the same class of
defect: the identity the proxy checked is not the identity the game used.

## Which fix, and why

Two candidate fixes.

**A. Normalize at registration.** Reject a username whose lowercase form already
exists. New accounts cannot collide. Existing rows may already collide, so this
also needs a migration or an admin-visible report. Touches registration and the
database layer.

**B. Compare exactly in the proxy.** `acc.Username != username` instead of
`EqualFold`. Cheap and local, but it breaks legitimate logins when the client
sends a different case than the account was registered with, because Minecraft
names are case-insensitive and the client may normalize. It converts a security
bug into a usability bug.

Decision: do both. **B alone is rejected** because it breaks real players.
**A alone is not enough** because the proxy would still be the place that
decides identity, and a future refactor could reintroduce a loose comparison.

The chosen shape:
1. Registration rejects a case-insensitive duplicate with a clear message.
   This is the primary fix; it makes collisions impossible.
2. The proxy compares exactly and falls back to a case-insensitive lookup only
   when it resolves to exactly one account, denying when two accounts share a
   case-insensitive name. This keeps existing single-account users working and
   fails closed where the data is ambiguous.
3. A one-time check at startup logs a warning when ambiguous names exist, so an
   existing installation sees the problem instead of silently carrying it.

## Tests to write first

Backend, `server/api/proxy_test.go` and a registry test:

1. Register `Alice`, then registering `alice` fails with a conflict. Must fail
   before the fix.
2. With a pre-seeded ambiguous pair (insert directly through the DB layer, as a
   legacy database would have), a proxy auth for either name is denied rather
   than resolved.
3. A normal single-account login still authorizes when the client sends a
   differently-cased name, because that is how Minecraft behaves.

Test 1 and 2 must fail before the change. Test 3 must pass both before and
after: it is the guard against an over-tight fix.

## Files

- `server/database/accounts.go`: case-insensitive lookup helper, the ambiguity
  check.
- `server/api/handlers.go`: registration duplicate check before `CreateAccount`.
- `server/api/proxy.go`: exact comparison plus the fail-closed ambiguity path.
- `server/api/proxy_test.go`, plus a database test for the lookup.

## Verify

```
$env:PATH = "C:\Qt\Tools\Go\bin;" + $env:PATH
cd D:\projektek\ai\minecraftserverluncher\server
go build -buildvcs=false ./...
go vet ./...
go test -count=1 ./...
```

All packages must pass. Quote the real summary.

## Out of scope

- No schema change to `accounts`.
- No UUID column (that is DECISION-010 territory).
- No launcher change.
