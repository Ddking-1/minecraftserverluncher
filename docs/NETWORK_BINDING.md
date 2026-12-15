# NETWORK BINDING AND SINGLE-SESSION ENFORCEMENT

This document describes the server-side network binding of join credentials and
the one-live-game-session rule. Both exist to make a stolen credential and a
second simultaneous session useless, without breaking an honest client whose IP
changes between two launches.

Related: `docs/TOKEN_TRANSPORT.md` (DECISION-010) explains why the launcher
hands the game a single-use ticket instead of an access token.

## 1. What is bound, and to what

A join ticket is minted by the launcher (`POST /api/v1/join-ticket`) and spent by
the proxy during login (`POST /api/v1/proxy/join`). At issue time the backend
records:

- `network`: a **coarse prefix** of the client address, `/24` for IPv4 and
  `/64` for IPv6. The exact address is never stored; the prefix is enough to
  recognise the same connection and does not turn the database into a location
  log.
- `country`: the ISO country from the optional geo database, or empty.
- `takeover`: the player's explicit consent to displace a live session.

At spend time the proxy sends the **player's** address (not the proxy's) and the
connection id. The backend compares the two observations with a fixed ladder:

| Level | Meaning | Join allowed |
|---|---|---|
| `Exact` | same address | yes |
| `SamePrefix` | same `/24` (IPv4) or `/64` (IPv6) | yes |
| `SameRegion` | same `/16` (IPv4) or `/48` (IPv6) | yes |
| `SameCountry` | different network, same country | yes |
| `Different` | different network and country | no |

The policy lives in `server/netloc` and is a pure function, fully unit tested.
`Different` yields a denial at the proxy, surfaced to the player as "Your network
changed during launch. Please try again." The spend is atomic with the ticket
lookup, so a refused presentation burns the ticket rather than leaving it live;
the next Play press mints a fresh ticket from wherever the player is now.

An unknown country never equals another unknown country. Without a geo database
the backend runs prefix-only: `SameCountry` simply cannot be proven, which is a
supported configuration, not an error.

### Honest IP changes

- A carrier reassignment inside one ISP block lands in `SameRegion` or
  `SamePrefix` and is allowed.
- Moving between blocks of the same country is `SameCountry` and is allowed.
  That is also what a captured ticket used nearby would look like, so it is the
  deliberate usability/security trade-off. The ticket still lives two minutes,
  is single-use, and the presence rule below still limits the damage.
- A different country is refused with a clear message. The launch ends, and the
  next Play press mints a ticket from the current network, so the cost is one
  retry rather than a permanently broken launcher. The retry is not automatic:
  the launcher has no channel back from the running game process.

## 2. The optional geo database

The country half uses **DB-IP IP to City Lite**, distributed under
**CC BY 4.0**. It is:

- free, with no account or registration,
- downloadable directly (MMDB), monthly:
  `https://download.db-ip.com/free/dbip-city-lite-YYYY-MM.mmdb.gz`
  (the current month's file is published at the start of the month),
- city level, but the backend only reads the country code. City-level matching
  is never a security decision: the free data is approximate and mobile
  carriers routinely report the wrong city.

Configuration:

```text
AUTH_GEOIP_DB=/path/to/dbip-city-lite-2026-12.mmdb
```

Empty means prefix-only. A path that is set but unreadable is a **fatal startup
error**, so a deployment never believes it has geo data that silently is not
there. The file is ~120 MB and must not be committed; `.gitignore` covers
`*.mmdb` and `*.mmdb.gz`.

**Attribution is a licence condition.** Any deployment that uses the database
must display "IP Geolocation by DB-IP" with a link to <https://db-ip.com> in a
place users can see (launcher About/credits, website footer, or the deployment
documentation shipped with the service). Removing the attribution is a licence
violation, not a cosmetic choice.

Rotate the file monthly. The backend keeps the file mapped in memory; replacing
it requires a restart.

## 3. One live game session per account

`player_presence` holds one row per account: the connection that currently owns
the game session.

- The proxy creates a random `connection_id` per connection, sends it with the
  ticket, and repeats it in every heartbeat.
- The row is a **lease**, not a flag: the proxy beats every 5 seconds and the
  claim expires after `PresenceLease` (20 seconds). A crashed or partitioned
  proxy frees its own account; it can never lock the player out permanently.
- A claim for a stale lease is replaced without asking (`ClaimReplacedStale`).
- A claim for a **live** lease is only replaced when the ticket carries
  `takeover=true`, which the launcher sets only after the player confirms the
  red "close the other session" dialog (`ClaimTookOver`). Without consent the
  join is denied with `code=session_active`.
- Takeovers are budgeted: at most 5 per 10 minutes per account. Without a
  budget two clients could take turns kicking each other, which is a denial of
  service rather than a duplication exploit. Beyond the budget the join is
  denied with `code=switch_limit`.
- When another connection takes over, the displaced connection's next heartbeat
  answers `displaced` and the proxy disconnects it. That is what closes the
  older of two simultaneous sessions instead of letting both run.

Check-and-act happens in one SQL transaction; both DSNs use
`_txlock=immediate` and the pool is a single connection, so two claims for the
same account cannot interleave.

### Why this is not gimmick-able

- A client cannot keep a second session alive by not beating: the lease is
  consumed by the backend, not by the client's cooperation.
- A client cannot reset its own takeover budget by letting its lease expire.
  Replacing a stale claim keeps the counters, so the kick loop cannot restart
  every 20 seconds.
- A client cannot keep a claim alive after being displaced: `HeartbeatPresence`
  and `ReleasePresence` match the `connection_id`, so a stale connection cannot
  refresh or delete its replacement.
- A ticket is single-use and bound to one account and username; replaying it
  does not create a second claim.
- Reusing a rotated-away refresh token revokes the whole session (see below), so
  keeping a second copy of a credential does not keep a second live session.

## 4. Refresh-token reuse detection

Refresh rotates the stored digest and remembers the digest it rotated away
from. Presenting a rotated-away token again is treated as theft: the session is
revoked, so neither the replayed token nor the newest one keeps working. The
rotation update is conditional on the presented digest, so two concurrent
refreshes cannot both succeed; the loser is treated as reuse. A client that
loses the response of a refresh must sign in again rather than silently
continuing on a token that may have been captured.

## 5. Endpoints

All proxy endpoints are gated by `X-Admin-Token`; they are called by the
Velocity plugin, never by the launcher or the game.

| Method | Path | Caller | Purpose |
|---|---|---|---|
| `POST` | `/api/v1/join-ticket` | launcher (bearer) | mint a ticket; body `{"takeover":bool}` |
| `POST` | `/api/v1/proxy/join` | proxy | spend a ticket with `ticket`, `username`, `address`, `connection_id`, `server_name` |
| `GET` | `/api/v1/presence` | launcher (bearer) | `in_game`, `server_name`, `switches_remaining` |
| `POST` | `/api/v1/proxy/presence/heartbeat` | proxy | extend the lease; `status` is `ok` or `displaced` |
| `POST` | `/api/v1/proxy/presence/release` | proxy | drop the claim on disconnect |

## 6. Limitations

- The binding is only as good as the address the proxy reports. If the proxy is
  behind a NAT that rewrites it, or a plugin lies about it, the check sees the
  rewritten address. The proxy is trusted infrastructure here, as it already is
  for ticket validation.
- Shared NAT (a school, an office, a carrier CGNAT) can put unrelated players in
  one prefix. That weakens the "somewhere else" signal; it does not weaken the
  single-session rule.
- A VPN or a mobile handover can legitimately move a player to a different
  country within the two-minute ticket life. The player sees a clear message and
  pressing Play again works; there is no automatic retry.
- GeoIP data is approximate and optional. Treat the country level as a
  usability improvement, not as a hard boundary.
- Expiry checks compare the stored RFC3339 text. Go writes fractional seconds
  only when they are nonzero, so two values inside the same second can order by
  their text rather than by time. The worst case is a one-second early or late
  decision on a credential that is single-use and lives two minutes; it is not a
  security boundary.
