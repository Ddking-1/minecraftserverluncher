package net.minecraftserverlauncher.client;

import io.netty.buffer.Unpooled;
import java.nio.charset.StandardCharsets;
import java.nio.file.Path;
import java.util.Optional;
import java.util.concurrent.CompletableFuture;
import net.fabricmc.api.ClientModInitializer;
import net.fabricmc.fabric.api.client.networking.v1.ClientLoginNetworking;
import net.minecraft.network.PacketByteBuf;
import net.minecraft.util.Identifier;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

/**
 * Answers the proxy's login-phase query with the launcher's join ticket.
 *
 * <p>This is the client half of DECISION-010 and it is deliberately dumb. It
 * holds no decision: the proxy asks, this replies with whatever the launcher
 * handed over, and the backend decides. Every failure (no handoff file,
 * expired ticket, different account, malformed request) answers "not
 * understood", which the proxy treats as a denial.
 *
 * <p>The query is sent during login, before the player exists on the proxy, so
 * the answer cannot be a play-phase plugin message. That is why
 * {@code ClientLoginNetworking} is used instead of {@code ClientPlayNetworking}.
 */
public final class LauncherJoinTicketClient implements ClientModInitializer {

    /** Must match MinecraftChannelIdentifier in the Velocity plugin. */
    public static final Identifier CHANNEL =
            Identifier.of("minecraftserverlauncher", "join-ticket");

    /** Must match JoinTicketPayload.PROTOCOL_VERSION in the Velocity plugin. */
    public static final int PROTOCOL_VERSION = 1;

    /**
     * Environment variable naming the handoff file. The launcher writes one
     * per launch and the mod deletes it after reading, so the ticket exists on
     * disk for as short a time as possible.
     */
    public static final String HANDOFF_ENV = "MCSERVER_JOIN_TICKET_FILE";

    private static final Logger LOGGER = LoggerFactory.getLogger("launcher-join-ticket");

    @Override
    public void onInitializeClient() {
        ClientLoginNetworking.registerGlobalReceiver(CHANNEL,
                (client, handler, buf, listenerConsumer) -> {
                    // Read the version the proxy sent. A newer proxy must not be
                    // answered half-understood.
                    if (buf.readableBytes() < 1 || buf.readByte() != (byte) PROTOCOL_VERSION) {
                        return CompletableFuture.completedFuture(null);
                    }
                    String playerName = client.getSession().getUsername();
                    Optional<TicketHandoff> handoff = load();
                    if (handoff.isEmpty()
                            || handoff.get().isExpired(System.currentTimeMillis())
                            || !handoff.get().matchesUsername(playerName)) {
                        return CompletableFuture.completedFuture(null);
                    }
                    PacketByteBuf response = new PacketByteBuf(Unpooled.buffer());
                    response.writeByte(PROTOCOL_VERSION);
                    response.writeCharSequence(handoff.get().ticket(), StandardCharsets.UTF_8);
                    return CompletableFuture.completedFuture(response);
                });
        LOGGER.info("launcher join-ticket transport registered on {}", CHANNEL);
    }

    private static Optional<TicketHandoff> load() {
        String path = System.getenv(HANDOFF_ENV);
        if (path == null || path.isBlank()) {
            // A normal launch without the launcher: nothing to send.
            return Optional.empty();
        }
        return TicketHandoff.readAndDelete(Path.of(path));
    }
}
