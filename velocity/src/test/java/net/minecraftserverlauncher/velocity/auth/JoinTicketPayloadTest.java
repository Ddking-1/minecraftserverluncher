package net.minecraftserverlauncher.velocity.auth;

import static org.junit.jupiter.api.Assertions.assertArrayEquals;
import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.nio.charset.StandardCharsets;
import org.junit.jupiter.api.Test;

/**
 * Wire-format tests for the login query. The parser is the boundary between an
 * untrusted client mod and the backend call, so every malformed shape must be
 * rejected here rather than forwarded.
 */
class JoinTicketPayloadTest {

    private static final String VALID_TICKET = "A".repeat(43);

    private static byte[] response(String ticket) {
        byte[] body = ticket.getBytes(StandardCharsets.UTF_8);
        byte[] out = new byte[body.length + 1];
        out[0] = (byte) JoinTicketPayload.PROTOCOL_VERSION;
        System.arraycopy(body, 0, out, 1, body.length);
        return out;
    }

    @Test
    void requestCarriesOnlyTheVersion() {
        assertArrayEquals(new byte[] {(byte) JoinTicketPayload.PROTOCOL_VERSION},
                JoinTicketPayload.request());
    }

    @Test
    void validResponseIsAccepted() {
        assertEquals(VALID_TICKET, JoinTicketPayload.parseResponse(response(VALID_TICKET)).orElseThrow());
    }

    @Test
    void ticketAlphabetIsEnforced() {
        assertTrue(JoinTicketPayload.parseResponse(response("A".repeat(43) + "\n")).isEmpty());
        assertTrue(JoinTicketPayload.parseResponse(response("../".repeat(10))).isEmpty());
        assertTrue(JoinTicketPayload.parseResponse(response("é".repeat(30))).isEmpty());
    }

    @Test
    void malformedOrOversizedBodiesAreRejected() {
        assertTrue(JoinTicketPayload.parseResponse(null).isEmpty());
        assertTrue(JoinTicketPayload.parseResponse(new byte[0]).isEmpty());
        assertTrue(JoinTicketPayload.parseResponse(new byte[] {1}).isEmpty());
        assertTrue(JoinTicketPayload.parseResponse(response("short")).isEmpty());
        assertTrue(JoinTicketPayload.parseResponse(response("A".repeat(200))).isEmpty());
        byte[] tooLong = new byte[JoinTicketPayload.MAX_RESPONSE_BYTES + 1];
        tooLong[0] = (byte) JoinTicketPayload.PROTOCOL_VERSION;
        assertTrue(JoinTicketPayload.parseResponse(tooLong).isEmpty());
    }

    @Test
    void wrongVersionIsRejected() {
        byte[] body = response(VALID_TICKET);
        body[0] = (byte) (JoinTicketPayload.PROTOCOL_VERSION + 1);
        assertTrue(JoinTicketPayload.parseResponse(body).isEmpty());
    }
}
