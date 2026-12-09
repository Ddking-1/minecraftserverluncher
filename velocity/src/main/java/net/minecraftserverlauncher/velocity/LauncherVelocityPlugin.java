package net.minecraftserverlauncher.velocity;

import com.google.inject.Inject;
import com.velocitypowered.api.event.EventTask;
import com.velocitypowered.api.event.Subscribe;
import com.velocitypowered.api.event.connection.DisconnectEvent;
import com.velocitypowered.api.event.connection.PostLoginEvent;
import com.velocitypowered.api.event.connection.PreLoginEvent;
import com.velocitypowered.api.event.proxy.ProxyInitializeEvent;
import com.velocitypowered.api.event.player.PlayerChooseInitialServerEvent;
import com.velocitypowered.api.event.player.ServerPreConnectEvent;
import com.velocitypowered.api.plugin.Plugin;
import com.velocitypowered.api.plugin.annotation.DataDirectory;
import com.velocitypowered.api.proxy.InboundConnection;
import com.velocitypowered.api.proxy.LoginPhaseConnection;
import com.velocitypowered.api.proxy.ProxyServer;
import com.velocitypowered.api.proxy.Player;
import com.velocitypowered.api.proxy.messages.MinecraftChannelIdentifier;
import com.velocitypowered.api.scheduler.ScheduledTask;
import net.kyori.adventure.text.Component;
import net.minecraftserverlauncher.velocity.auth.BackendAuthClient;
import net.minecraftserverlauncher.velocity.auth.JoinAuthorization;
import net.minecraftserverlauncher.velocity.auth.JoinTicketPayload;
import net.minecraftserverlauncher.velocity.config.PluginConfig;
import java.nio.file.Path;
import java.util.Locale;
import java.util.Map;
import java.util.Optional;
import java.util.UUID;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicBoolean;
import org.slf4j.Logger;

/**
 * Velocity plugin main class.
 *
 * <p>Authorization model: the proxy is an enforcement point, not the source of
 * truth. During login it asks the client mod for a single-use join ticket, and
 * asks the Go backend to spend it. If the backend denies it, the login never
 * completes. A join to any backend server is additionally gated on the player
 * having passed that check, so a player can never reach a backend before
 * authorization. The admin token and backend URL come from the local
 * velocity.toml config.
 *
 * <p>The authorization record is bound to the live connection that passed the
 * check and is removed when that connection disconnects. Authorization is
 * therefore never inherited by a later connection that reuses the account
 * name or UUID, and the record does not grow for the process lifetime.
 */
@Plugin(
        id = "minecraftserverlauncher",
        name = "MinecraftServerLauncher Auth",
        version = "0.1.0",
        description = "Authorizes backend-authenticated players on the proxy.",
        authors = {"Ddking-1"})
public final class LauncherVelocityPlugin {

    /**
     * Login-phase channel. The client mod answers the proxy's query on it with
     * a single-use join ticket. It is not a play-phase plugin message: the
     * query is sent before Mojang authentication finishes, and Velocity does
     * not continue the login until the response (or our timeout) arrives.
     */
    private static final MinecraftChannelIdentifier JOIN_TICKET_CHANNEL =
            MinecraftChannelIdentifier.create("minecraftserverlauncher", "join-ticket");

    /** Upper bound on the client's answer; the mod runs locally and is fast. */
    private static final long JOIN_QUERY_TIMEOUT_SECONDS = 5;

    private final ProxyServer server;
    private final Logger logger;
    private final Path dataDirectory;
    private BackendAuthClient authClient;

    // Live connections that have passed backend authorization. The state
    // machine is plain Java so it can be unit tested; it is internally
    // synchronized so the login thread and the connection thread never race.
    private final JoinAuthorization authorized = new JoinAuthorization();

    // Presence bookkeeping. connectionId identifies one proxy connection and is
    // what the backend uses to enforce a single live game session. It is created
    // at login, handed to the backend with the ticket, and released on
    // disconnect.
    private final Map<UUID, String> connectionIds = new ConcurrentHashMap<>();
    private final Map<UUID, ScheduledTask> heartbeats = new ConcurrentHashMap<>();
    // Lower-cased username -> connection id, held only between PreLogin and
    // PostLogin because PreLogin has no UUID yet.
    private final Map<String, String> pendingConnections = new ConcurrentHashMap<>();

    // Guards against a second ProxyInitializeEvent configuring the plugin
    // twice and re-subscribing the same instance over stale state.
    private boolean initialized;

    @Inject
    public LauncherVelocityPlugin(ProxyServer server, Logger logger,
            @DataDirectory Path dataDirectory) {
        this.server = server;
        this.logger = logger;
        this.dataDirectory = dataDirectory;
    }

    @Subscribe
    public void onProxyInitialization(ProxyInitializeEvent event) {
        synchronized (this) {
            if (initialized) {
                logger.debug("LauncherVelocityPlugin: duplicate initialization ignored");
                return;
            }
            initialized = true;
            // Defensive: no authorization may survive into a fresh init.
            authorized.clear();
        }
        PluginConfig cfg = PluginConfig.load(dataDirectory.resolve("velocity.toml"));
        if (cfg == null) {
            logger.error("LauncherVelocityPlugin: missing/invalid velocity.toml; refusing to authorize players");
            return;
        }
        this.authClient = new BackendAuthClient(cfg.backendUrl(), cfg.adminToken());
        logger.info("LauncherVelocityPlugin initialized; backend={}", cfg.backendUrl());
    }

    /**
     * The login-phase query. Before Mojang authentication completes, the proxy
     * asks the client mod for the ticket the launcher obtained. The response
     * is spent at the backend; only then is the login allowed to continue.
     *
     * <p>Doing this in {@code PreLoginEvent} is what makes the transport
     * possible at all: play-phase plugin messages cannot be delivered before
     * the player is connected to a backend server, and {@code LoginEvent} is
     * too late to ask. A missing mod, a malformed answer, a backend denial or
     * a timeout all fail closed.
     */
    @Subscribe
    public EventTask onPreLogin(PreLoginEvent event) {
        if (authClient == null) {
            event.setResult(PreLoginEvent.PreLoginComponentResult.denied(
                    Component.text("Not authorized")));
            return null;
        }
        InboundConnection inbound = event.getConnection();
        if (!(inbound instanceof LoginPhaseConnection connection)) {
            // A connection that cannot answer a login query cannot prove it
            // came through the launcher. Refuse it rather than fall back to
            // trusting the username.
            event.setResult(PreLoginEvent.PreLoginComponentResult.denied(
                    Component.text("Not authorized")));
            return null;
        }
        final String username = event.getUsername();
        return EventTask.withContinuation(continuation -> {
            AtomicBoolean settled = new AtomicBoolean(false);
            ScheduledTask timeout = server.getScheduler()
                    .buildTask(this, () -> {
                        if (settled.compareAndSet(false, true)) {
                            logger.debug("Player {} did not answer the join query", username);
                            event.setResult(PreLoginEvent.PreLoginComponentResult.denied(
                                    Component.text("Authorization timed out")));
                            continuation.resume();
                        }
                    })
                    .delay(JOIN_QUERY_TIMEOUT_SECONDS, TimeUnit.SECONDS)
                    .schedule();
            try {
                connection.sendLoginPluginMessage(JOIN_TICKET_CHANNEL, JoinTicketPayload.request(),
                        response -> {
                            if (!settled.compareAndSet(false, true)) {
                                return;
                            }
                            timeout.cancel();
                            Optional<String> ticket = JoinTicketPayload.parseResponse(response);
                            if (ticket.isEmpty()) {
                                // Vanilla clients answer "not understood" with an
                                // empty body; that is a denial, not a fallback.
                                event.setResult(PreLoginEvent.PreLoginComponentResult.denied(
                                        Component.text("Not authorized")));
                                continuation.resume();
                                return;
                            }
                            // One connection id per attempt. It is created here,
                            // before any backend state exists, so a replayed
                            // ticket cannot inherit or revive another
                            // connection's presence claim.
                            String connectionId = UUID.randomUUID().toString();
                            authClient.validateJoinTicket(ticket.get(), username,
                                            remoteAddress(inbound), connectionId, "")
                                    .whenComplete((result, error) -> {
                                        if (result == null || !result.valid()) {
                                            pendingConnections.remove(username.toLowerCase(Locale.ROOT));
                                            event.setResult(PreLoginEvent.PreLoginComponentResult.denied(
                                                    Component.text(denialMessage(result))));
                                        } else {
                                            // Held for PostLogin, which knows the
                                            // player UUID the heartbeat and the
                                            // release are keyed by.
                                            pendingConnections.put(username.toLowerCase(Locale.ROOT), connectionId);
                                        }
                                        continuation.resume();
                                    });
                        });
            } catch (RuntimeException e) {
                if (settled.compareAndSet(false, true)) {
                    timeout.cancel();
                    logger.warn("Player {} join query failed: {}", username, e.toString());
                    event.setResult(PreLoginEvent.PreLoginComponentResult.denied(
                            Component.text("Not authorized")));
                    continuation.resume();
                }
            }
        });
    }

    /**
     * Records that this connection passed the login-phase check. A player only
     * reaches this point after {@link #onPreLogin} accepted a spent join
     * ticket, so there is no second backend call here.
     */
    @Subscribe
    public void onPostLogin(PostLoginEvent event) {
        if (authClient == null) {
            event.getPlayer().disconnect(Component.text("Not authorized"));
            return;
        }
        Player player = event.getPlayer();
        JoinAuthorization.GrantResult grant = authorized.grant(player.getUniqueId(), player);
        if (grant != JoinAuthorization.GrantResult.GRANTED) {
            // Fail closed: an unrecordable authorization must not admit a player.
            logger.warn("Player {} not authorized: unable to record authorization ({})",
                    player.getUsername(), grant);
            player.disconnect(Component.text("Session not authorized"));
            return;
        }
        String connectionId = pendingConnections.remove(player.getUsername().toLowerCase(Locale.ROOT));
        if (connectionId == null) {
            // The backend claim exists but this plugin process did not create
            // the id (for example after a plugin reload). The lease expires on
            // its own, but admitting the player without a heartbeat would let a
            // second session coexist, so fail closed.
            authorized.revoke(player.getUniqueId(), player);
            player.disconnect(Component.text("Session not authorized"));
            return;
        }
        if (!player.isActive()) {
            // The connection ended while the login was completing; do not
            // leave an entry behind for a connection that is already gone. The
            // presence lease expires on its own.
            authorized.revoke(player.getUniqueId(), player);
            logger.debug("Player {} disconnected during authorization", player.getUsername());
            return;
        }
        connectionIds.put(player.getUniqueId(), connectionId);
        ScheduledTask beat = server.getScheduler()
                .buildTask(this, () -> sendHeartbeat(player, connectionId))
                .repeat(5, TimeUnit.SECONDS)
                .schedule();
        heartbeats.put(player.getUniqueId(), beat);
        logger.debug("Player {} authorized", player.getUsername());
    }

    /**
     * Asks the backend whether this connection still owns the account. A false
     * answer means another connection took the account over; the older session
     * is disconnected here, which is what makes "one live game connection per
     * account" true even when the first connection is still healthy.
     */
    private void sendHeartbeat(Player player, String connectionId) {
        if (!player.isActive()) {
            return;
        }
        String serverName = player.getCurrentServer()
                .map(server -> server.getServerInfo().getName())
                .orElse("");
        authClient.heartbeat(connectionId, serverName).thenAccept(owned -> {
            if (!owned && player.isActive()) {
                server.getScheduler().buildTask(this, () -> {
                    if (player.isActive()) {
                        player.disconnect(Component.text(
                                "Another session signed in with this account"));
                    }
                }).schedule();
            }
        });
    }

    /** The player's own address as the proxy sees it, for network binding. */
    private static String remoteAddress(InboundConnection inbound) {
        try {
            var address = inbound.getRemoteAddress();
            if (address != null && address.getAddress() != null) {
                return address.getAddress().getHostAddress();
            }
        } catch (RuntimeException ignored) {
            // An unreadable address fails closed at the backend: the ticket
            // cannot be bound without one.
        }
        return "";
    }

    /** Maps a backend denial code to the message the player sees. */
    private static String denialMessage(BackendAuthClient.AuthResult result) {
        if (result == null) {
            return "Session not authorized";
        }
        String code = result.code();
        if ("session_active".equals(code)) {
            return "This account is already in game. Close the other session and try again.";
        }
        if ("network_changed".equals(code)) {
            return "Your network changed during launch. Please try again.";
        }
        if ("switch_limit".equals(code)) {
            return "Too many session switches. Please try again later.";
        }
        String reason = result.reason();
        if (reason != null && !reason.isBlank()) {
            return "Banned: " + reason;
        }
        return "Session not authorized";
    }

    /**
     * Drops the authorization record when the connection ends, so a later
     * connection under the same identity starts unauthorized and the record
     * stays bounded.
     */
    @Subscribe
    public void onDisconnect(DisconnectEvent event) {
        Player player = event.getPlayer();
        pendingConnections.remove(player.getUsername().toLowerCase(Locale.ROOT));
        ScheduledTask beat = heartbeats.remove(player.getUniqueId());
        if (beat != null) {
            beat.cancel();
        }
        String connectionId = connectionIds.remove(player.getUniqueId());
        if (connectionId != null) {
            // Drops the presence claim immediately instead of waiting for the
            // lease to expire, so the player can rejoin at once.
            authClient.release(connectionId);
        }
        if (authorized.revoke(player.getUniqueId(), player)) {
            logger.debug("Player {} authorization removed on disconnect", player.getUsername());
        }
    }

    @Subscribe
    public void onServerPreConnect(ServerPreConnectEvent event) {
        // Reject any join attempt by a player that has not passed backend
        // authorization on this exact connection, regardless of how the
        // connection was initiated.
        Player player = event.getPlayer();
        if (authClient == null || !authorized.isAuthorized(player.getUniqueId(), player)) {
            event.setResult(ServerPreConnectEvent.ServerResult.denied());
        }
    }

    @Subscribe
    public void onPlayerChooseInitialServer(PlayerChooseInitialServerEvent event) {
        // Server selection is deferred: backend authorization is the gate.
    }
}