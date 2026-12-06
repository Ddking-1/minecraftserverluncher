# TASK: Make the backend enforce the permissions the admin UI displays

Branch: `fix/admin-permission-enforcement`
Status: brief only, not started. Start after `fix/account-identity-collation`
is merged, because both touch `server/api/`.

## The gap, measured

The admin UI ships a permission model in
`server/web/static/assets/js/core/permissions.js`: ten permissions
(`admin.access`, `accounts.view`, `accounts.delete`, `players.ban`,
`players.kick`, `players.mute`, `skins.approve`, `roles.assign`,
`server.manage`, `audit.view`) and five roles (owner, admin, moderator,
support, plus one more). The file says plainly that it is a presentation model
and the backend must re-check. It does not.

Backend reality:
- `server/database/accounts.go:399` seeds exactly one permission, named
  `admin`, and one role, also `admin`.
- `server/api/rbac.go` has `RequirePermission`, and **no route uses it**. Grep
  for `RequirePermission` returns the definition and nothing else.
- `server/api/router.go:220` mounts every admin route behind
  `adminAuthMiddleware`, which calls `adminAuthorized`
  (`server/api/admin.go`). That function answers a binary question: does this
  caller hold the shared admin token, or an account with the `admin` role or
  the `admin` permission.

Consequence: any account that can open the admin panel can do everything in
it, on the server, regardless of what the UI shows. The UI will hide the delete
button from a moderator; the endpoint is still there and still answers. A role
that only grants "read accounts" cannot be expressed server-side at all, so the
UI's finer model is decoration. This is privilege escalation by UI illusion: it
does not hand an attacker anything extra, but it makes the product's stated
permission model false.

## What to build

This is a real feature, not a rename. Keep it small and honest.

1. **Seed the real permission names.** Replace the single `admin` seed with the
   ten names from `permissions.js`, and make the `admin` role hold all of them.
   Add a `moderator` role holding the moderation subset the UI already defines,
   and a `support` role holding the read-only subset. Seed idempotently
   (`INSERT OR IGNORE`), so an existing database upgrades in place.
2. **Map every admin route to a permission.** Each route in `router.go` gets
   the permission its action needs, taken from the list the UI already uses:
   `GET /api/admin/users` needs `accounts.view`, `DELETE /api/admin/users/{id}`
   needs `accounts.delete`, `POST /api/admin/users/{id}/kick` needs
   `players.kick`, skin approval needs `skins.approve`, audit needs
   `audit.view`, role changes need `roles.assign`, `POST /api/server/start`
   needs `server.manage`, and so on.
3. **Enforce it without breaking the shared-token path.** The shared
   `X-Admin-Token` is the deployment escape hatch and must keep working: it is
   a server-to-server credential, not a user. So `adminAuthorized` stays as the
   outer gate, and the per-route permission check applies only when the caller
   is a user account. Implement that as a `RequirePermission` variant that
   short-circuits for the shared token, or set the account id on the request
   context for the bearer path and let `RequirePermission` recognise the token
   case. Choose one, write down why in the commit message.
4. **Return 403 with a stable body** when a user lacks the permission, so the UI
   can tell "not allowed" from "not signed in".

## Tests first

`server/api/` already has helpers (`newAdminTestServer`, `register`,
`newJSONRequest`). Add:

1. A user with a role that grants `accounts.view` but not `accounts.delete`
   can `GET /api/admin/users` and gets 403 on
   `DELETE /api/admin/users/{id}`. This must fail before the change.
2. A user with no admin permission gets 403 on every admin route it tries,
   while the shared-token caller gets 200. This must fail before the change.
3. The shared `X-Admin-Token` still reaches every admin route it needs.
4. An existing database with only the old `admin` permission upgrades: after
   seeding again, the admin role holds all ten permissions and no duplicate
   rows exist.

Test 4 belongs in `server/database/`.

## Verify

```
$env:PATH = "C:\Qt\Tools\Go\bin;" + $env:PATH
cd D:\projektek\ai\minecraftserverluncher\server
go build -buildvcs=false ./...
go vet ./...
go test -count=1 ./...
```

## Rules

- Branch only.
- Docs in the same commit: CHANGELOG, PROGRESS, WORK_STATE, and `docs/SECURITY.md`
  where it describes the permission model.
- Never remove an existing security check to make a test pass.
- Commit and push.

## Out of scope

- Changing the UI permission list.
- Per-account permission grants beyond what the existing tables support.
