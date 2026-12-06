# VELOCITY PROTOCOL

## Purpose

Velocity is the central network gateway.

The custom integration must enforce the distinction between:

1. Bedrock/Floodgate
2. trusted custom-launcher Java
3. normal/untrusted Java

## Trusted launcher

The launcher must obtain a server-verifiable launch authorization.

Conceptual flow:

Launcher
→ Auth backend
→ device/session verification
→ short-lived launch authorization
→ Minecraft
→ Velocity verification
→ allow

## Untrusted Java

If no valid trusted authorization exists:

Java
→ Velocity
→ normal authentication path
→ LimboFilter
→ CAPTCHA
→ LimboAuth

## Bedrock

Bedrock/Floodgate should use the Bedrock path and must not be routed into Java `/login`.

## Trust rules

Never trust:
- username alone
- client brand
- arbitrary client metadata
- local config
- launcher UI state

## Authorization properties

Trusted authorization should be:
- short-lived
- server/profile bound
- associated with a valid session
- associated with device proof where appropriate
- replay resistant
- revocable where practical

## Direct connection

A player must not be able to bypass trusted-launcher requirements merely by connecting directly to Velocity with a normal client.

## Failure behavior

If verification fails:
- reject trusted path
- fall back to normal Java authentication only where safe and intended
- never silently grant trusted privileges

## Logging

Record security-relevant outcomes without logging raw credentials/tokens.

## Current plugin enforcement (as implemented, 2026-12-06)

The `velocity/` plugin currently enforces a property-based flow:

1. `PostLoginEvent`: read the `minecraftserverlauncher-token` GameProfile
   property, ask the backend (`POST /api/v1/proxy/auth`) to validate it for the
   joining username, disconnect on denial.
2. On success, record the authorization in `auth/JoinAuthorization`, keyed by
   player UUID but compared by the exact `Player` connection object.
3. `DisconnectEvent`: remove that entry. A later connection under the same
   account starts unauthorized; a late disconnect from an older connection
   cannot revoke the live one.
4. `ServerPreConnectEvent`: deny unless this exact connection is authorized and
   the plugin has a configured backend client.

The record is capped (4096). When the cap is reached a new grant is refused and
the player is disconnected, so a missed disconnect cannot grow the map without
limit. This does not yet re-check a mid-session ban; that, and the
single-timeout cleanup, remain open in
`docs/tasks/TASK-velocity-plugin-hardening.md`. DECISION-010 moves the check to
`LoginEvent` with a client-mod join ticket.
