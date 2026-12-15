package net.minecraftserverlauncher.client;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;

/**
 * Tests for the handoff format. The launcher's C++ writer and this reader agree
 * on this shape, so a change here is a protocol change, not a refactor.
 */
class TicketHandoffTest {

    private static final String TICKET = "A".repeat(43);

    private static String document(String ticket, String username, long expires) {
        return TicketHandoff.HEADER + "\n"
                + "ticket=" + ticket + "\n"
                + "username=" + username + "\n"
                + "expires=" + expires + "\n";
    }

    @Test
    void parsesTheDocumentedShape() {
        TicketHandoff handoff = TicketHandoff.parse(document(TICKET, "Teszt", 1_800_000_000_000L))
                .orElseThrow();

        assertEquals(TICKET, handoff.ticket());
        assertEquals("Teszt", handoff.username());
        assertEquals(1_800_000_000_000L, handoff.expiresAtMillis());
    }

    @Test
    void rejectsAnythingOutsideTheDocumentedShape() {
        assertTrue(TicketHandoff.parse(null).isEmpty());
        assertTrue(TicketHandoff.parse("").isEmpty());
        assertTrue(TicketHandoff.parse(TICKET).isEmpty());
        assertTrue(TicketHandoff.parse(document(TICKET, "Teszt", 1L)
                .replace(TicketHandoff.HEADER, "MCSERVER-JOIN-TICKET 2")).isEmpty());
        assertTrue(TicketHandoff.parse(document("short", "Teszt", 1L)).isEmpty());
        assertTrue(TicketHandoff.parse(document(TICKET, "bad name", 1L)).isEmpty());
        assertTrue(TicketHandoff.parse(document(TICKET, "Teszt", 1L)
                .replaceAll("expires=1\\R", "expires=soon\n")).isEmpty());
        assertTrue(TicketHandoff.parse(document(TICKET, "Teszt", 1L)
                .replace("username=Teszt\n", "")).isEmpty());
    }

    @Test
    void expiryAndNameAreCheckedByTheModToo() {
        TicketHandoff handoff = TicketHandoff.parse(document(TICKET, "Teszt", 1_000_000L))
                .orElseThrow();

        assertTrue(handoff.isExpired(1_000_000L));
        assertFalse(handoff.isExpired(999_999L));
        assertTrue(handoff.matchesUsername("teszt"));
        assertFalse(handoff.matchesUsername("Masik"));
        assertFalse(handoff.matchesUsername(null));
    }

    @Test
    void readingTheHandoffConsumesTheFile(@TempDir Path dir) throws IOException {
        Path file = dir.resolve("ticket.txt");
        Files.writeString(file, document(TICKET, "Teszt", 9_999_999L), StandardCharsets.UTF_8);

        assertTrue(TicketHandoff.readAndDelete(file).isPresent());
        assertFalse(Files.exists(file));
        assertTrue(TicketHandoff.readAndDelete(file).isEmpty());
    }
}
