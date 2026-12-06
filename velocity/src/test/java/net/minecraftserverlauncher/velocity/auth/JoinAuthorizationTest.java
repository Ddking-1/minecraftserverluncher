package net.minecraftserverlauncher.velocity.auth;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertThrows;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.util.UUID;
import org.junit.jupiter.api.Test;

/**
 * Unit tests for the session-bound authorization state machine. These run
 * without a proxy: the "connection" is an opaque object, matching how the
 * plugin passes the live {@code Player} instance.
 */
class JoinAuthorizationTest {

    private static final UUID ALICE = UUID.fromString("00000000-0000-0000-0000-00000000000a");
    private static final UUID BOB = UUID.fromString("00000000-0000-0000-0000-00000000000b");

    @Test
    void grantedConnectionIsAuthorized() {
        JoinAuthorization auth = new JoinAuthorization();
        Object connection = new Object();

        assertEquals(JoinAuthorization.GrantResult.GRANTED, auth.grant(ALICE, connection));

        assertTrue(auth.isAuthorized(ALICE, connection));
        assertEquals(1, auth.size());
    }

    @Test
    void unknownPlayerIsNotAuthorized() {
        JoinAuthorization auth = new JoinAuthorization();
        assertFalse(auth.isAuthorized(BOB, new Object()));
    }

    @Test
    void nullInputsAreNeverAuthorized() {
        JoinAuthorization auth = new JoinAuthorization();
        Object connection = new Object();
        auth.grant(ALICE, connection);

        assertFalse(auth.isAuthorized(null, connection));
        assertFalse(auth.isAuthorized(ALICE, null));
        assertEquals(JoinAuthorization.GrantResult.INVALID, auth.grant(null, connection));
        assertEquals(JoinAuthorization.GrantResult.INVALID, auth.grant(ALICE, null));
        assertEquals(1, auth.size());
    }

    @Test
    void disconnectRevokesAuthorization() {
        JoinAuthorization auth = new JoinAuthorization();
        Object connection = new Object();
        auth.grant(ALICE, connection);

        assertTrue(auth.revoke(ALICE, connection));
        assertFalse(auth.isAuthorized(ALICE, connection));
        assertEquals(0, auth.size());
    }

    @Test
    void sameUuidOnADifferentConnectionIsNotInherited() {
        JoinAuthorization auth = new JoinAuthorization();
        Object oldConnection = new Object();
        Object newConnection = new Object();
        auth.grant(ALICE, oldConnection);
        // The old connection drops without a disconnect event being processed.
        // A new connection arrives under the same UUID/name.
        assertFalse(auth.isAuthorized(ALICE, newConnection));

        assertEquals(JoinAuthorization.GrantResult.GRANTED, auth.grant(ALICE, newConnection));
        assertTrue(auth.isAuthorized(ALICE, newConnection));
        assertFalse(auth.isAuthorized(ALICE, oldConnection));
        assertEquals(1, auth.size());
    }

    @Test
    void lateDisconnectForOldConnectionKeepsNewAuthorization() {
        JoinAuthorization auth = new JoinAuthorization();
        Object oldConnection = new Object();
        Object newConnection = new Object();
        auth.grant(ALICE, oldConnection);
        auth.grant(ALICE, newConnection);

        // A delayed disconnect from the previous session must not revoke the
        // live one.
        assertFalse(auth.revoke(ALICE, oldConnection));
        assertTrue(auth.isAuthorized(ALICE, newConnection));
    }

    @Test
    void revokeForUnknownOrNullIsNoOp() {
        JoinAuthorization auth = new JoinAuthorization();
        assertFalse(auth.revoke(ALICE, new Object()));
        assertFalse(auth.revoke(null, null));
        assertEquals(0, auth.size());
    }

    @Test
    void capacityIsEnforcedForNewPlayers() {
        JoinAuthorization auth = new JoinAuthorization(2);
        assertEquals(JoinAuthorization.GrantResult.GRANTED, auth.grant(ALICE, new Object()));
        assertEquals(JoinAuthorization.GrantResult.GRANTED, auth.grant(BOB, new Object()));

        JoinAuthorization.GrantResult overflow = auth.grant(
                UUID.fromString("00000000-0000-0000-0000-00000000000c"), new Object());

        assertEquals(JoinAuthorization.GrantResult.CAPACITY_EXCEEDED, overflow);
        assertEquals(2, auth.size());
    }

    @Test
    void reconnectAtCapacityReplacesInsteadOfGrowing() {
        JoinAuthorization auth = new JoinAuthorization(1);
        auth.grant(ALICE, new Object());

        JoinAuthorization.GrantResult reconnect = auth.grant(ALICE, new Object());

        assertEquals(JoinAuthorization.GrantResult.GRANTED, reconnect);
        assertEquals(1, auth.size());
    }

    @Test
    void clearRemovesEverything() {
        JoinAuthorization auth = new JoinAuthorization();
        auth.grant(ALICE, new Object());
        auth.grant(BOB, new Object());

        auth.clear();

        assertEquals(0, auth.size());
    }

    @Test
    void nonPositiveCapacityIsRejected() {
        assertThrows(IllegalArgumentException.class, () -> new JoinAuthorization(0));
        assertThrows(IllegalArgumentException.class, () -> new JoinAuthorization(-1));
    }
}
