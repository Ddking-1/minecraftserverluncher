package net.minecraftserverlauncher.client;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Locale;
import java.util.Optional;
import java.util.regex.Pattern;

/**
 * The launcher's handoff file: a single-use join ticket, the account name it
 * was issued for, and when it stops being worth anything.
 *
 * <p>Plain Java on purpose. The file format is decided here and in the
 * launcher's {@code JoinTicketHandoff} writer, and both sides are tested
 * without Minecraft. The mod only reads this and forwards the ticket; it never
 * decides whether the ticket is valid. The proxy spends it and the backend
 * answers.
 *
 * <p>The format is line based so neither side needs a JSON dependency:
 *
 * <pre>
 * MCSERVER-JOIN-TICKET 1
 * ticket=&lt;base64url&gt;
 * username=&lt;player name&gt;
 * expires=&lt;epoch millis&gt;
 * </pre>
 */
public final class TicketHandoff {

    /** Header that identifies the file and its format version. */
    public static final String HEADER = "MCSERVER-JOIN-TICKET 1";

    private static final Pattern TICKET = Pattern.compile("[A-Za-z0-9_-]{20,128}");
    private static final Pattern USERNAME = Pattern.compile("[A-Za-z0-9_]{1,32}");

    private final String ticket;
    private final String username;
    private final long expiresAtMillis;

    private TicketHandoff(String ticket, String username, long expiresAtMillis) {
        this.ticket = ticket;
        this.username = username;
        this.expiresAtMillis = expiresAtMillis;
    }

    public String ticket() {
        return ticket;
    }

    public String username() {
        return username;
    }

    public long expiresAtMillis() {
        return expiresAtMillis;
    }

    /**
     * Parses a handoff document. Returns empty for anything that does not match
     * the documented shape exactly: a truncated file, an unknown version, a
     * ticket with characters outside the backend's alphabet, or a missing name.
     */
    public static Optional<TicketHandoff> parse(String text) {
        if (text == null) {
            return Optional.empty();
        }
        String[] lines = text.split("\\R", -1);
        if (lines.length < 4 || !HEADER.equals(lines[0].strip())) {
            return Optional.empty();
        }
        String ticket = value(lines, "ticket=");
        String username = value(lines, "username=");
        String expires = value(lines, "expires=");
        if (ticket == null || username == null || expires == null) {
            return Optional.empty();
        }
        if (!TICKET.matcher(ticket).matches() || !USERNAME.matcher(username).matches()) {
            return Optional.empty();
        }
        long expiresAt;
        try {
            expiresAt = Long.parseLong(expires);
        } catch (NumberFormatException e) {
            return Optional.empty();
        }
        return Optional.of(new TicketHandoff(ticket, username, expiresAt));
    }

    /**
     * Loads and deletes the handoff file. A ticket that is left on disk is a
     * second copy of a credential, so the file is removed in a finally block
     * whether or not parsing succeeded.
     */
    public static Optional<TicketHandoff> readAndDelete(Path path) {
        if (path == null) {
            return Optional.empty();
        }
        try {
            String text = Files.readString(path, StandardCharsets.UTF_8);
            return parse(text);
        } catch (IOException e) {
            return Optional.empty();
        } finally {
            try {
                Files.deleteIfExists(path);
            } catch (IOException ignored) {
                // The ticket still expires; a leftover file is not a reason to
                // break the login attempt.
            }
        }
    }

    /** True when the ticket's expiry has already passed. */
    public boolean isExpired(long nowMillis) {
        return nowMillis >= expiresAtMillis;
    }

    /**
     * True when this handoff belongs to the player the game is logging in as.
     * Minecraft names are case-insensitive, so this compares the same way.
     */
    public boolean matchesUsername(String playerName) {
        if (playerName == null) {
            return false;
        }
        return username.toLowerCase(Locale.ROOT).equals(playerName.toLowerCase(Locale.ROOT));
    }

    private static String value(String[] lines, String prefix) {
        for (int i = 1; i < lines.length; i++) {
            String line = lines[i].strip();
            if (line.startsWith(prefix)) {
                String v = line.substring(prefix.length()).strip();
                return v.isEmpty() ? null : v;
            }
        }
        return null;
    }
}
