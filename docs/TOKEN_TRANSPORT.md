# Token transport: launcher to server join gate

Companion to DECISION-010. This note says what is built and deployed, which
files carry it, what was observed live, and what is still open. It does not
restate the decision's reasoning.

See `docs/NETWORK_BINDING.md` (DECISION-021) for what the ticket is bound to:
the requesting network, the account and the username. The access token is not
handed to the game at all; the handoff file path is the only credential-shaped
value the child process sees.

Status 2026-12-21: **implemented, deployed and verified end to end** against
the live backend and the live Minecraft server, with the real launcher and a
real Minecraft 1.20.1 Fabric client. There is **no Velocity proxy**: the
Minecraft server keeps `online-mode=false` and its existing port (10203 →
`192.168.1.5:5009`), and a **server-side Fabric mod** (`server-gate/`,
`launcher-join-gate`) asks every logging-in client for the ticket during the
login phase and lets the **backend** decide.

The earlier Velocity-based design (`velocity/` plugin + 1.21.11 `client-mod/`)
is still in the repository for reference but is **not deployed** and not used
by the live flow; see "Superseded: Velocity path" at the end.

## Flow

1. The launcher logs in to the backend (`https://szetfagyunksmp.hopto.org`).
2. Right before starting Minecraft, the launcher asks for a ticket
   (`POST /api/v1/join-ticket`, bearer access token) and writes the handoff
   file (`%APPDATA%\MinecraftServerLauncher\MinecraftLauncher\launch\join-ticket.txt`,
   owner-only, atomic rename). Without a ticket the game is not started.
3. The launcher passes the handoff file **path** as the environment variable
   `MCSERVER_JOIN_TICKET_FILE` (only when the file exists).
4. When Minecraft connects to the server, the server mod sends a login query
   on channel `minecraftserverlauncher:join-ticket`.
5. The client mod (`launcher-skin-0.1.0.jar`, shipped through the instance
   manifest) reads the ticket from the handoff file, deletes the file, and
   answers the query with the ticket. It decides nothing.
6. The server mod sends the answer to the backend
   (`POST /api/v1/gate/join`, header `X-Gate-Token`) together with the
   username and the address it observed for the joining connection.
7. The backend spends the ticket and answers `{"status":"ok"}` or
   `{"status":"denied","code":"..."}`. The server mod lets the player in only
   on `ok`, otherwise disconnects with the message for the code (Hungarian by
   default).

Everything fails closed: a missing mod, a missing/expired/mismatched handoff,
a malformed answer, an unreachable or slow backend, a missing or broken server
mod config, or an unset backend gate token all refuse the join. The server
mod never falls back to "let them in".

## Protocol

Channel: `minecraftserverlauncher:join-ticket` (login phase only).

Request, server to client: one byte, the protocol version (`1`).

Response, client to server:

| Bytes | Content |
|---|---|
| 0 | protocol version (`1`) |
| 1..n | the ticket, **raw UTF-8 bytes** (`Netty writeCharSequence` / `readCharSequence`, no length prefix) |

The server reads exactly `buf.readableBytes()` bytes with a hard cap of
`MAX_TICKET_BYTES = 512`, and accepts only the regex
`[A-Za-z0-9_-]{20,128}`. Anything else is `malformed ticket answer` and the
join is refused with `invalid_ticket`.

A client without the mod, or one that does not answer (handoff file or
`MCSERVER_JOIN_TICKET_FILE` missing, expired ticket, ticket issued for a
different username than the game is logging in as, wrong protocol version)
answers "not understood" (`CompletableFuture.completedFuture(null)`). The
server treats that as `client_missing` and refuses the join.

The handoff file is deleted by the mod on read, whether or not parsing
succeeded. It is also removed by the launcher on launch failure and on game
exit.

Handoff format (shared with the launcher, `launcher/core/JoinTicketHandoff`):

```
MCSERVER-JOIN-TICKET 1
ticket=<A-Za-z0-9_- , 20-128 chars>
username=<player name>
expires=<epoch millis>
```

## Client mod (`client-skin-mod/`, `launcher-skin-0.1.0.jar`)

One Fabric 1.20.1 client mod carries both client-side pieces:

- `net.minecraftserverlauncher.client.LauncherJoinTicketClient` - registers
  the `ClientLoginNetworking` receiver for the channel and answers with the
  ticket from the handoff file. `register()` is called from
  `LauncherSkinClient.onInitializeClient()`.
- `net.minecraftserverlauncher.client.TicketHandoff` - parses, validates and
  consumes the handoff file (`readAndDelete`). Test: `TicketHandoffTest`
  (4/4).
- `net.minecraftserverlauncher.skin.LauncherSkinClient` - existing skin
  texture mixin plus auto-close: leaving a multiplayer server closes Minecraft
  right away (`-Dlauncherskin.closeOnDisconnect=false` disables; singleplayer
  unaffected).
- `net.minecraftserverlauncher.skin.mixin.ClientConnectionReadFixMixin` -
  re-arms the Netty read at the end of `ClientConnection.setState` to fix the
  intermittent login stall (root cause and evidence below).

Jar: `launcher-skin-0.1.0.jar`, 12837 bytes, SHA-256
`7ec9eb9724cff950cc8d4a0d9ad24718244dcc1dd3a9461d430262a7761eee2a`. The
same file name is overwritten in place on the backend
(`/opt/mc-launcher-lite/instance/mods/launcher-skin-0.1.0.jar`); the instance
manifest is computed from disk on every request (hash + revision), so launchers
pick up the new jar on their next start. See `docs/SKIN_SYSTEM.md`.

Note for refused logins: the refusal arrives during login, so the vanilla
`DisconnectedScreen` is shown and the auto-close (which listens to the
play-phase disconnect) does not fire - intended, so the message stays
readable.

## Backend (`lite-server/`)

- `POST /api/v1/join-ticket` (bearer access token) issues a **real**
  single-use ticket for the account:
  - stored in `state.json` under `join_tickets`, keyed by the hex SHA-256 of
    the ticket (the clear ticket is never stored), fields `user`, `username`,
    `network`, `expires` (unix seconds);
  - TTL 900 s (15 min); one live ticket per account (a reissue deletes the
    earlier one); expired tickets are pruned on the next issue. The launcher
    requests the ticket before it starts the game, and the manifest sync /
    asset verification can take longer than two minutes (observed: issued
    20:47:14, gate query 20:49:28, `client did not answer the ticket query`),
    so the ticket must outlive the launch preparation;
  - bound to the coarse network of the launcher's address (`/24` for IPv4,
    `/64` for IPv6): the **last** `X-Forwarded-For` hop (the entry appended by
    the TLS reverse proxy) or the TCP peer when the header is absent.
    Loopback, unspecified, multicast and link-local addresses yield an empty
    network, which makes the ticket unspendable;
  - response `{ticket, username, expires_in}` with `Cache-Control: no-store`;
  - log: `join-ticket: issued for <user> from <net> (valid 15m0s)`.
- `POST /api/v1/gate/join` (called only by the server mod):
  - header `X-Gate-Token`, compared in constant time with `gate.token` in
    `config.json`; missing/wrong token → `401 unauthorized`; empty
    `gate.token` → `503 {"status":"denied","code":"gate_unconfigured"}` (a
    deployed server mod must never be bypassable by an unset secret);
  - body `{"ticket","username","address","connection_id"}` (`address` is the
    joining player's address as the Minecraft server saw it; `connection_id`
    is reserved for presence tracking and unused);
  - response `200 {"status":"ok"}` or `200 {"status":"denied","code":"..."}`
    with codes `invalid_ticket`, `network_unverified`, `network_changed`,
    `gate_unconfigured`; `Cache-Control: no-store`;
  - the ticket is burned as soon as it matches the username and is
    unexpired, **before** the network is compared; a wrong username does not
    burn it (the owner's own attempt must not be destroyed by a guessed
    name). Unknown, expired, spent and wrongly named tickets all answer
    `invalid_ticket`;
  - network policy: same `/24` (IPv4) / `/64` (IPv6), or the same `/16` (IPv4)
    / `/48` (IPv6) carrier region (ordinary "my IP changed after reconnect");
    anything else is `network_changed`; an undeterminable address or stored
    network is `network_unverified`;
  - logs: `gate: denied: request without ticket or username (ticket empty: <bool>)`,
    `gate: allowed <user> from <net>`, `gate: denied <user> from <net> (<code>)`,
    `gate: denied: gate token is not configured`.
- Config: new `gate` section in `/opt/mc-launcher-lite/config.json`
  (`root:mclauncher 640`): `"gate": {"token": "<shared secret>"}`. The same
  secret is in the server mod's `config/launcher-join-gate.json` as
  `gate_token`. Never commit or echo either file.

Code: `lite-server/gate.go`, `lite-server/gate_test.go`, wiring in
`lite-server/main.go` (`POST /api/v1/gate/join` route, `join_tickets` state,
real `handleJoinTicket`). `go vet ./...` clean; `go test -count=1 ./...`
passes (including `gate_test.go`).

## Server mod (`server-gate/`, `launcher-join-gate-0.1.0.jar`)

Fabric 1.20.1 server-side mod (mod id `launcher-join-gate`, environment
`server`, entrypoint `LauncherJoinGate`, package
`net.minecraftserverlauncher.gate`). It does not depend on Velocity. Build:
`cd server-gate && ./gradlew build` → `build/libs/launcher-join-gate-0.1.0.jar`
(19898 bytes, SHA-256
`b8748c1f232b2cc848108bb736581e7861adeec1806da7e27fae74daadbfccee`).

- `LauncherJoinGate` registers a `ServerLoginConnectionEvents.QUERY_START`
  handler that sends the one-byte query and a `ServerLoginNetworking` global
  receiver that reads the answer, builds the `JoinRequest` (username and
  connection address via `mixin/ServerLoginNetworkHandlerAccessor`) and asks
  `BackendGateClient`. The backend call runs off the netty thread; the
  synchronizer holds the login open until the decision arrives.
- `GateProtocol` - version byte, ticket regex, request JSON (escaped values),
  strict response parsing (anything that is not an explicit `ok` is a denial
  or error). `BackendGateClient` - HTTP client with the `X-Gate-Token`
  header, connect/request timeouts, every transport/HTTP/garbage failure is a
  refusal. `GateConfig` - reads `config/launcher-join-gate.json`.
- Tests: `GateProtocolTest`, `GateConfigTest`, `BackendGateClientTest` -
  15/15 pass.
- Config `config/launcher-join-gate.json` on the server (deployed at
  `mods/launcher-join-gate-0.1.0.jar` and `config/launcher-join-gate.json`,
  `pterodactyl` owned, config 640):

  ```json
  {
    "backend_url": "https://szetfagyunksmp.hopto.org",
    "gate_token": "<same secret as backend gate.token>",
    "connect_timeout_seconds": 3,
    "request_timeout_seconds": 5,
    "messages": { "client_missing": "...", "invalid_ticket": "..." }
  }
  ```

  Timeouts are clamped to 1..30 s. The `messages` map may override only the
  keys the mod knows (`client_missing`, `invalid_ticket`, `network_changed`,
  `network_unverified`, `backend_unreachable`, `backend_error`,
  `gate_unconfigured`, `default`); blank or unknown values fall back to the
  built-in Hungarian defaults. A missing or malformed file, blank URL/token
  makes `usable() == false` and **every** join is refused.
- Server log lines (permanent):
  - startup: `launcher join gate ready on channel minecraftserverlauncher:join-ticket (backend https://szetfagyunksmp.hopto.org)`
  - per login: `join gate: asked <user> for a join ticket`
  - no answer: `join gate: client did not answer the ticket query`
  - bad payload: `join gate: malformed ticket answer`
  - backend denial: `join gate: refused a join (<code>)`

  The disconnect reason is the message for the code, e.g.
  `A belépési jegy érvénytelen vagy lejárt. Indítsd újra a Minecraftot a launcheren keresztül!`
  or `Csak a MinecraftServerLauncherból indított klienssel lehet csatlakozni.`

### Deploy

- Server mod: build, copy `launcher-join-gate-0.1.0.jar` into the MC server
  volume's `mods/` (`pterodactyl` 644), keep
  `config/launcher-join-gate.json` in place, restart the server container
  (Wings power API, `POST /api/servers/<uuid>/power {"action":"restart"}` with
  `Authorization: Bearer <Wings token secret from config.yml>`). The Wings
  `/commands` endpoint returned 204 but never reached the server console, so
  the container restart is the reliable way to reload the mod.
- Backend: standard `lite-server` deploy; `gate.token` must be in
  `config.json` before the new binary starts.
- Client mod: standard `launcher-skin` deploy (see `docs/ALLAPOT_ES_DEPLOY.md`).

## Verified live end to end (2026-12-21/22)

Real launcher (0.2.7/0.2.8 instance `koppany`), real 1.20.1 Fabric client with
the shipped `launcher-skin-0.1.0.jar`, live backend and live server; 7
launches:

- **Positive**: backend `join-ticket: issued for Ddking from 192.168.1.0/24` →
  server `join gate: asked ddking for a join ticket` → backend
  `gate: allowed ddking from 192.168.1.0/24` → `ddking joined the game`. The
  handoff file appeared and was consumed/deleted by the mod.
- **Auto-close on leaving**: death screen → "Főmenü" → confirm; client log
  `Left a multiplayer server; closing Minecraft.`, server
  `ddking lost connection: Disconnected` / `ddking left the game`; the game
  exited, the launcher came back to the front and closed after the launch.
- **Negative - handoff deleted** right after it appeared:
  `join gate: client did not answer the ticket query` → disconnect
  `Csak a MinecraftServerLauncherból indított klienssel lehet csatlakozni.`;
  the client showed the vanilla DisconnectedScreen with that message; no
  backend gate call was made.
- **Negative - bogus ticket** (handoff `ticket=` rewritten to 64×`B`):
  backend `gate: denied ddking from 192.168.1.0/24 (invalid_ticket)` → server
  `join gate: refused a join (invalid_ticket)` → disconnect
  `A belépési jegy érvénytelen vagy lejárt. Indítsd újra a Minecraftot a launcheren keresztül!`.
- **Negative - wrong username** (`username=ValakiMas` in the handoff): the mod
  refuses to answer → server `client did not answer the ticket query` → same
  `client_missing` message; no backend gate call.

Cleanup after the runs: all game/launcher processes stopped, handoff file
absent, client `options.txt` unchanged, backend `state.json` users identical
to the pre-test backup (only `join_tickets` key added, with one expired
leftover ticket pruned on the next issue).

### Intermittent login stall: root cause and fix (2026-12-22)

Symptom (seen in 2 of the first 7 launches, and in 1 of 2 instrumented direct
launches): the server logged `join gate: asked ddking for a join ticket` and
owo-lib's `[Handshake] Sending channel query`, the client never logged
`[Handshake] Sending client channels`, stayed on "Csatlakozás a szerverhez..."
and after 30 s showed `Időtúllépés`; the server logged `lost connection:
Disconnected`.

The cause is a race in vanilla 1.20.1 with Netty 4.1.82, not in the gate or the
mod logic. `ConnectScreen$1.run` unblocks from
`connect().syncUninterruptibly()` as soon as Netty fulfils the connect
promise, and `AbstractNioChannel` fulfils it (`promise.trySuccess()`) before it
fires `channelActive`. The connector thread can therefore send
`HandshakeC2S` and `LoginHelloC2S` while `ClientConnection.channelActive` has
already stored the `channel` field but has not yet stored the protocol-state
attribute (`setState(HANDSHAKING)`):

1. Handshake send: `getState()` is `null` != HANDSHAKING, so
   `sendImmediately` calls `setAutoRead(false)` (true -> false). Netty's
   `NioSocketChannelConfig.autoReadCleared()` then queues `clearReadPending`
   (C1) on the event loop; `sendInternal` is queued as R1 with `curState=null`.
2. Login send: `getState()` is now HANDSHAKING != LOGIN, so auto-read is
   disabled again (queues C2), and R2 is queued with `curState=HANDSHAKING`.
3. The event loop runs them FIFO: C1 clears `readPending`/OP_READ; R1's
   `setState(HANDSHAKING)` calls `setAutoRead(true)` (false -> true, so Netty
   calls `channel.read()` and arms the read); C2 wipes `readPending`/OP_READ
   again; R2's `setState(LOGIN)` calls `setAutoRead(true)` but auto-read is
   already on, and `DefaultChannelConfig.setAutoRead` only calls
   `channel.read()` on a false -> true transition, so nothing re-arms the read.
4. End state: auto-read on, no read pending, OP_READ never set again. The
   client never reads the server's compression packet + 3 login queries
   (390 bytes, visible in successful runs as `rawIn n=390`), and
   `ReadTimeoutHandler(30)` fires.

Instrumented trace of the failure (`d2`, 02:17:17 local; server 01:17:20 UTC):

```
IO   channelActive
IO   setState HANDSHAKING autoRead=true      (channelActive's own call)
Conn send HandshakeC2S  autoRead=true
Conn send LoginHelloC2S autoRead=true
IO   setState HANDSHAKING autoRead=false     (R1; re-arms the read)
IO   setState LOGIN       autoRead=true      (R2; setAutoRead(true) is a no-op)
IO   ReadTimeoutException 30 s later
```

A successful run differs in exactly one line: it has a single
`setState HANDSHAKING` and `setState LOGIN autoRead=false` (there R2 is the
call that flips auto-read on and arms the read).

Fix: `ClientConnectionReadFixMixin` (`client-skin-mod`) injects at the end of
`ClientConnection.setState`: if `channel != null`, the call is on the channel's
event loop, the channel is active and auto-read is on, it calls
`channel.read()`. In the race R2's `setState(LOGIN)` is the last of those
queued runnables, so the read issued here survives. In the normal path Netty
has just armed the read itself, and `AbstractNioChannel.doBeginRead` only sets
`readPending = true` and ORs OP_READ into the interest set again, so the extra
call is a no-op. The mixin only touches the client mod; the server mod,
backend and launcher are unchanged.

Verification:

- Debug mixin (temporary, removed before shipping) + fix, direct java launch:
  2/2 runs hit the race trace (2x `setState HANDSHAKING`, `setState LOGIN
  autoRead=true`) and both completed the handshake (`rawIn n=390`,
  compression threshold 256, 3 queries answered).
- Fix only, no instrumentation, direct java launch: 24/24 runs reached the
  handshake (p1-p12, q1-q12). One further run (p13) was excluded: the JVM
  crashed natively in `opengl32.dll` during `GL.createCapabilities` before it
  ever connected (hs_err log removed).
- Live: jar deployed to LXC 141 (12837 bytes, SHA-256
  `7ec9eb9724cff950cc8d4a0d9ad24718244dcc1dd3a9461d430262a7761eee2a`), dynamic
  manifest now 195 files, revision `5bfbd6c568aef530`, served file hash
  matches; 3/3 real launcher launches (`launch_live` harness, instance
  `koppany`, content sync on the new manifest) answered the handshake and the
  server logged `join gate: asked ddking` -> `ddking joined the game`.

## Superseded: Velocity path (not deployed)

The 2026-12-09/16 work on the `server/` backend, the `velocity/` proxy plugin
(1.21.11 client with `client-mod/`) and its `POST /api/v1/proxy/join` endpoint
is unchanged in the repository but is **not** part of the live system: no
Velocity proxy is installed or configured, and the live `lite-server` does not
serve the proxy endpoints. The server-side Fabric gate above replaced it so
that the Minecraft server stays directly reachable on its existing port.
