# Token transport: launcher to proxy

Companion to DECISION-010. This note says what the implementation task builds and
which files it touches. It does not restate the decision's reasoning.

## What exists today

The proxy checks a joining player in `PostLoginEvent`
(`velocity/src/main/java/net/minecraftserverlauncher/velocity/LauncherVelocityPlugin.java:80`).
The token comes from a `minecraftserverlauncher-token` GameProfile property, which
the launcher cannot write. The backend check is now bound to the player's name
(`server/api/proxy.go`, commit `cdf10cb`), so a stolen token cannot be used under
another name.

Two facts about the proxy decide the shape of the work.
`GameProfileRequestEvent` fires after Mojang auth and before the `ConnectedPlayer`
is created; a plugin may replace the whole profile there. `LoginEvent` is the last
point where a connection can be refused, and it fires after the profile and
permissions are ready. `PostLoginEvent` fires after the proxy has already sent
`ServerLoginSuccessPacket`.

The proxy can write profile properties itself. A property the proxy can write is
useless as proof of client identity. The token has to arrive over the client
connection, and the backend has to be the authority that says whether it is real.

## What the implementation task builds

A client mod sends the launcher's access token during authentication. The plugin
answers in `LoginEvent` rather than `PostLoginEvent`, so a refused player never gets
past that point.

The backend gains a join ticket. The launcher asks for one after authentication;
the ticket binds account id, username and an expiry, and is single use. The plugin
presents it with the joining username, and the backend consumes it. A replayed
ticket fails because it is already spent. A ticket used under another name fails on
the binding check that already exists.

Minecraft has no stable per-account UUID in this system yet: `accounts` stores a
username and nothing a client can send. The ticket binds the account id and the
username. A Minecraft UUID column is a separate decision, not part of this work.

The mod is untrusted. Anyone can patch a mod or fake a plugin message. The mod only
transports the credential; the signature, the expiry and the single-use rule live
on the server.

## Files the implementation task changes

Backend:

- `server/database/` gains a join-ticket table and the two helpers that issue and
  consume a ticket. The row holds account id, a token hash, an expiry and a used
  marker. Nothing sensitive is stored in clear.
- `server/api/proxy.go` gains the ticket check beside the existing token check.
- `server/api/router.go` gains the issue endpoint, behind the authenticated account
  route group.
- `server/api/proxy_test.go` gains the replay test and the wrong-name test.

Plugin:

- `velocity/src/main/java/net/minecraftserverlauncher/velocity/auth/BackendAuthClient.java`
  gains the ticket call.
- `velocity/src/main/java/net/minecraftserverlauncher/velocity/LauncherVelocityPlugin.java`
  moves the check to `LoginEvent` and registers the plugin message channel used
  during authentication.- A new class under `velocity/src/main/java/net/minecraftserverlauncher/velocity/auth/`
  parses the mod payload.

Client mod, new:

- A Fabric project under `client-mod/`. That mod reads the token from the launcher's
  handoff file and answers the proxy's query; it decides nothing.

Launcher:

- `launcher/game/MinecraftLauncher.cpp` puts the mod on the classpath and passes the
  handoff path. The launch path itself is not built yet, so this change goes in with
  that work, not before it.

## Out of scope

This work does not add a Yggdrasil or authlib-injector server, does not change the
`accounts` schema, does not add a username-plus-IP fallback, and does not change
ban semantics.

## Open risk, to measure before building

Whether the mod's answer reaches the proxy before `LoginEvent` for every supported
Minecraft version is not settled by reading the API. The first step of the
implementation task is a spike that logs the event order on a real client. If the
answer arrives later, `LoginEvent` is the wrong hook, and the fallback is to hold
the connection until the payload arrives or the timeout fires. That fallback needs
its own measurement before anyone designs it.

`reference/limboauth-clientmod` is the working example for this message pattern.
Read only the files the spike needs.
