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
import java.util.Optional;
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
                            authClient.validateJoinTicket(ticket.get(), username)
                                    .whenComplete((result, error) -> {
                                        if (result == null || !result.valid()) {
                                            String reason = result == null ? null : result.reason();
                                            event.setResult(PreLoginEvent.PreLoginComponentResult.denied(
                                                    Component.text(reason != null && !reason.isBlank()
                                                            ? "Banned: " + reason
                                                            : "Session not authorized")));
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
        if (!player.isActive()) {
            // The connection ended while the login was completing; do not
            // leave an entry behind for a connection that is already gone.
            authorized.revoke(player.getUniqueId(), player);
            logger.debug("Player {} disconnected during authorization", player.getUsername());
            return;
        }
        logger.debug("Player {} authorized", player.getUsername());
    }

    /**
     * Drops the authorization record when the connection ends, so a later
     * connection under the same identity starts unauthorized and the record
     * stays bounded.
     */
    @Subscribe
    public void onDisconnect(DisconnectEvent event) {
        Player player = event.getPlayer();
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