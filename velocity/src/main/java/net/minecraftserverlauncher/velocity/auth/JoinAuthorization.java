package net.minecraftserverlauncher.velocity.auth;

import java.util.HashMap;
import java.util.Map;
import java.util.UUID;

/**
 * Tracks which live player connections have passed backend authorization.
 *
 * <p>Plain Java on purpose: no Velocity types, so the state machine can be
 * unit tested without a proxy.
 *
 * <p>An entry is bound to the exact connection object that was authorized,
 * not just to the player's UUID. A UUID can be reused by a later connection
 * (the account reconnects), so a bare UUID lookup would let a stale entry
 * authorize a connection that never passed the check. Comparing the
 * connection object identity makes "authorized" mean "this live connection
 * passed backend authorization".
 *
 * <p>The map is bounded: {@link #grant} refuses to add a new entry once the
 * capacity is reached, so a missed disconnect cannot grow it without limit.
 * The caller fails closed on a refusal.
 */
public final class JoinAuthorization {

    /** Enough for any realistic proxy population, small enough to stay bounded. */
    public static final int DEFAULT_CAPACITY = 4096;

    /** Outcome of {@link #grant}. */
    public enum GrantResult {
        GRANTED,
        /** A null player id or connection: nothing was stored. */
        INVALID,
        /** The map is full; the player must not be admitted. */
        CAPACITY_EXCEEDED
    }

    private final int capacity;
    private final Map<UUID, Object> sessions = new HashMap<>();

    public JoinAuthorization() {
        this(DEFAULT_CAPACITY);
    }

    public JoinAuthorization(int capacity) {
        if (capacity <= 0) {
            throw new IllegalArgumentException("capacity must be positive");
        }
        this.capacity = capacity;
    }

    /**
     * Records that this connection passed backend authorization.
     *
     * <p>Replaces any earlier entry for the same player, because the new
     * connection is the proven one and the old entry is dead. Refuses with
     * {@link GrantResult#CAPACITY_EXCEEDED} when a new entry would exceed the
     * bound; the caller must disconnect the player in that case.
     */
    public synchronized GrantResult grant(UUID playerId, Object connection) {
        if (playerId == null || connection == null) {
            return GrantResult.INVALID;
        }
        if (!sessions.containsKey(playerId) && sessions.size() >= capacity) {
            return GrantResult.CAPACITY_EXCEEDED;
        }
        sessions.put(playerId, connection);
        return GrantResult.GRANTED;
    }

    /**
     * True only when this exact connection is the one that was authorized.
     * A different connection under the same UUID is not authorized.
     */
    public synchronized boolean isAuthorized(UUID playerId, Object connection) {
        if (playerId == null || connection == null) {
            return false;
        }
        return sessions.get(playerId) == connection;
    }

    /**
     * Removes the entry for a disconnecting connection.
     *
     * <p>Only removes when the stored connection is the same object, so a late
     * or duplicate disconnect for an old connection cannot revoke the
     * authorization of the connection that replaced it. Returns whether an
     * entry was removed.
     */
    public synchronized boolean revoke(UUID playerId, Object connection) {
        if (playerId == null || connection == null) {
            return false;
        }
        if (sessions.get(playerId) != connection) {
            return false;
        }
        sessions.remove(playerId);
        return true;
    }

    /** Removes every entry. Used when the plugin is torn down or reloaded. */
    public synchronized void clear() {
        sessions.clear();
    }

    /** Current entry count, for logging and tests. */
    public synchronized int size() {
        return sessions.size();
    }
}
