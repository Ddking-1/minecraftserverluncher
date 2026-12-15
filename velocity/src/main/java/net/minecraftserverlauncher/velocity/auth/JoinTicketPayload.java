package net.minecraftserverlauncher.velocity.auth;

import java.nio.charset.StandardCharsets;
import java.util.Optional;
import java.util.regex.Pattern;

/**
 * Wire format of the login-phase query between the proxy and the client mod.
 *
 * <p>The request is one byte: the protocol version. The response is the same
 * version byte followed by the ticket in UTF-8. Everything here is untrusted:
 * the mod is a credential carrier, so the parser only decides whether the
 * bytes have the expected shape. Whether the ticket is real and unspent is the
 * backend's decision, never this class's.
 *
 * <p>The ticket alphabet is the backend's {@code RawURLEncoding} output
 * (`A-Z a-z 0-9 _ -`). Anything else is rejected before it reaches the HTTP
 * client or the log.
 */
public final class JoinTicketPayload {

    /** Version of this query. A newer proxy must use a new channel name. */
    public static final int PROTOCOL_VERSION = 1;

    /** A ticket is 43 bytes today; the bound leaves room without being generous. */
    public static final int MAX_RESPONSE_BYTES = 256;

    private static final Pattern TICKET = Pattern.compile("[A-Za-z0-9_-]{20,128}");

    private JoinTicketPayload() {
    }

    /** The request body sent to the client mod: only the protocol version. */
    public static byte[] request() {
        return new byte[] {(byte) PROTOCOL_VERSION};
    }

    /**
     * Parses a client response. Returns an empty optional for a missing,
     * oversized, wrongly versioned or malformed body, so the caller can fail
     * closed without inspecting the bytes again.
     */
    public static Optional<String> parseResponse(byte[] response) {
        if (response == null || response.length < 2 || response.length > MAX_RESPONSE_BYTES) {
            return Optional.empty();
        }
        if (response[0] != (byte) PROTOCOL_VERSION) {
            return Optional.empty();
        }
        String ticket = new String(response, 1, response.length - 1, StandardCharsets.UTF_8);
        if (!TICKET.matcher(ticket).matches()) {
            return Optional.empty();
        }
        return Optional.of(ticket);
    }
}
