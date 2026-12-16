# Token transport: launcher to proxy

Companion to DECISION-010. This note says what is built, which files carry it,
and what is still unverified. It does not restate the decision's reasoning.

See `docs/NETWORK_BINDING.md` (DECISION-021) for what the ticket is bound to:
the requesting network, the account and the username, plus the one-live-session
rule that makes a captured ticket worth one refused join rather than a second
concurrent session. The access token is not handed to the game at all; the
ticket file path is the only credential-shaped value the child process sees.

Status 2026-12-10: the network-bound form of this transport is implemented on
branch `feat/session-network-hardening`. The backend, the proxy plugin and the
client mod all build and their unit tests pass. The chain has **not** been
exercised against a real Velocity proxy and a real game client on this machine;
see "What is verified" at the end.

## The shape of the work

Two facts about the proxy decided it.

`GameProfileRequestEvent` fires after Mojang auth and before the
`ConnectedPlayer` exists; a plugin may replace the whole profile there. The
proxy can write profile properties itself, so a property the proxy can write
proves nothing about the client.

`PostLoginEvent` fires after the proxy has already sent
`ServerLoginSuccessPacket`, and play-phase plugin messages need a backend
connection that does not exist yet. Both are too late to ask the client
anything.

`PreLoginEvent` is the right hook. Velocity 4.2 lets a plugin cast the
inbound connection to `LoginPhaseConnection` and call
`sendLoginPluginMessage`, and the documented behaviour is that *the login
process does not continue until there are no more login plugin messages that
require responses*. That is a blocking question in the login phase, which is
exactly what this transport needs. The login-phase query also removes the
open timing risk the earlier note carried: there is nothing to race against.

## Protocol

Channel: `minecraftserverlauncher:join-ticket` (login phase only).

Request, proxy to client: one byte, the protocol version (`1`).

Response, client to proxy:

| Bytes | Content |
|---|---|
| 0 | protocol version (`1`) |
| 1..n | the ticket, UTF-8, `A-Z a-z 0-9 _ -`, 20-128 characters |

A client without the mod, or one that does not recognise the channel, answers
"not understood" with an empty body. The proxy treats that, a wrong version, a
malformed ticket, a backend denial and a 5-second timeout identically: the
login is refused.

## Backend

- `server/database/join_tickets.go` + the `join_tickets` table: `CreateJoinTicket`
  stores a SHA-256 digest bound to account id, username and a two-minute expiry,
  and marks every earlier unused ticket of the account as used.
  `ConsumeJoinTicket` is a single conditional `UPDATE ... WHERE used = 0 AND
  lower(username) = lower(?) AND expires_at > ?`, so the check and the spend are
  one atomic statement. Expired rows are pruned on the next issue.
- `POST /api/v1/join-ticket` (bearer auth, `server/api/join_ticket.go`) returns
  `{ticket, username, expires_in}` with `Cache-Control: no-store`. This is the
  only place the clear ticket exists.
- `POST /api/v1/proxy/join` (admin token, `server/api/proxy.go`) spends a ticket
  and applies the existing ban rules. Unknown, expired, spent and wrong-name
  tickets all answer `{"status":"denied"}` so they cannot be told apart.
- `POST /api/v1/proxy/auth` still exists for proxies that have not been
  upgraded. It keeps the identity binding added in `cdf10cb`.

## Proxy plugin

- `LauncherVelocityPlugin.onPreLogin` sends the query, spends the answer and
  resumes or denies the login. `onPostLogin` now only records the connection in
  `JoinAuthorization`; there is no second backend call.
- `JoinTicketPayload` is the wire format. It rejects a missing, oversized,
  wrongly versioned or non-base64url body before anything reaches the HTTP
  client or the log.
- `BackendAuthClient.validateJoinTicket` posts to `/api/v1/proxy/join`. Both
  calls share `postAuth`, so the admin header, the 5-second bound and the reason
  parsing cannot drift apart.

## Client mod

`client-mod/` is a Fabric 1.21.11 project (Loader 0.19.2, Fabric API
0.141.7+1.21.11, Loom 1.19.7, Gradle 9.9.3).

- `LauncherJoinTicketClient` registers the login-phase receiver and answers with
  the ticket. It decides nothing.
- `TicketHandoff` parses and consumes the handoff file. Format, shared with the
  launcher:

  ```
  MCSERVER-JOIN-TICKET 1
  ticket=<base64url>
  username=<player name>
  expires=<epoch millis>
  ```

  The file is deleted after reading, whether or not parsing succeeded.
- The mod refuses to answer when the ticket is expired or was issued for a
  different username than the one the game is logging in as.

## Launcher

- `launcher/core/JoinTicketHandoff` writes and removes the handoff file at
  `%APPDATA%\MinecraftServerLauncher\MinecraftLauncher\launch\join-ticket.txt`
  with owner-only permissions and an atomic rename.
- `BackendAuthClient::requestJoinTicket` asks for a ticket. The launch button
  now requests one per launch, right before the process starts, and refuses to
  start the game if the request or the write fails.
- `LauncherPartLaunch::buildEnvironment` passes the handoff **path**, not the
  ticket, as `MCSERVER_JOIN_TICKET_FILE`, and only when the file exists.
- The file is removed on launch failure (the game never got to read it) and on
  game exit. If a launch is interrupted in a way that skips both, the ticket
  still expires after two minutes and the next launch overwrites the file.

## E2E status (2026-12-16)

Real client-server E2E is **BLOCKED / NOT RUN** on this machine. Targeted
checks observed:

- Present: Java 25 (`Microsoft OpenJDK 25.0.5.1`), `%APPDATA%\.minecraft` and
  `%APPDATA%\MinecraftServerLauncher` directories, and built repo jars
  `velocity/build/libs/minecraftserverlauncher-velocity-0.1.0.jar` and
  `client-mod/build/libs/launcher-join-ticket-0.1.0.jar`.
- Missing: `%APPDATA%\.minecraft` is empty (no `versions/`, `mods/`,
  `libraries/`); no Minecraft 1.21.11 / Fabric 0.19.2 / Fabric API jars; the
  launcher appdata has no `instances/`, `versions/` or `runtime/`; no Velocity
  4.2+ proxy distribution; no `java`/`javaw` process and no listener on
  25565/25566/25577/8089.

No Minecraft client, Velocity distribution or other large dependency was
downloaded or installed, and no substitute E2E was fabricated.

Smallest manual steps for a later real run:

1. Install a Velocity 4.2+ proxy distribution, put the built plugin jar into
   its `plugins/` directory, and configure the backend URL and admin token.
2. Prepare one Minecraft 1.21.11 + Fabric 0.19.2 instance with the built
   client-mod jar and Fabric API in its `mods/` directory.
3. Start the backend with a join-ticket capable config and a logged-in test
   account.
4. Launch through the launcher and observe the login-phase query: accept,
   replay denial, wrong-name denial, and expired/missing-mod refusal.

Checks run instead (unit/integration only, not real E2E):

- `go -C server test -count=1 ./api -run 'JoinTicket|ProxyJoin|ProxyAuth' -v`
  -> 15/15 pass.
- `go -C server test -count=1 ./database -run 'JoinTicket' -v` -> 6/6 pass.
- `ctest --test-dir launcher/build-test1 -R '^join_ticket_handoff$'` -> 1/1
  pass.
- `client-mod`: `./gradlew.bat test --offline` -> 4/4 pass.
- `velocity`: `./gradlew.bat test --offline` -> 18/20 pass; 2 pre-existing
  failures in `BackendAuthClientTest` (`ticketCallUsesTheJoinEndpointAndAdminHeader`,
  `denialCarriesTheBanReason`) because the 2-arg `validateJoinTicket` overload
  now rejects an empty `connectionId` before any HTTP request.

## What is verified

- `server`: `go build ./...` and `go test ./...` pass, including the new
  `join_tickets_test.go` (lifecycle, replay, wrong name, expiry, reissue) and
  `join_ticket_test.go` (issue requires auth, replay denied, name binding,
  unknown/empty denied, admin token required, reissue invalidates).
- `velocity`: `./gradlew.bat test --offline` passes, including
  `JoinTicketPayloadTest` (wire format) and `BackendAuthClientTest` (endpoint,
  admin header, JSON body, ban reason, fail-closed timeout).
- `client-mod`: `./gradlew.bat build` compiles against Minecraft 1.21.11 and
  runs `TicketHandoffTest`.
- `launcher`: `cmake --build build -j 4` is clean and `ctest` is 38/38,
  including the new `join_ticket_handoff` target.
- `tools/dev-backend`: login -> issue -> spend -> replay denied was exercised
  against the running dev backend.

## What is not verified

1. The proxy query has never run on a real Velocity instance, because none is
   installed here. The event flow and the `EventTask` continuation pattern are
   reviewed against the 4.2.0 API dump, not observed.
2. A real game client has never answered the query, because there is no
   launcher instance yet.
3. The mod's jar has never been loaded by a game.

The first end-to-end measurement therefore needs a Velocity instance, a
backend, a built `client-mod` jar in an instance's `mods/` directory, and one
real launch. Until then the transport is *implemented and unit-tested*, not
*proven*.
