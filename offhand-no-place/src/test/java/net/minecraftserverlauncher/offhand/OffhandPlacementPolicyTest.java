package net.minecraftserverlauncher.offhand;

import net.minecraft.util.Hand;
import org.junit.jupiter.api.Test;

import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertTrue;

class OffhandPlacementPolicyTest {

    @Test
    void blocksBlockItemFromOffhandWhenEnabled() {
        assertTrue(OffhandPlacementPolicy.shouldBlock(true, Hand.OFF_HAND, true));
    }

    @Test
    void mainHandPlacementIsNeverBlocked() {
        assertFalse(OffhandPlacementPolicy.shouldBlock(true, Hand.MAIN_HAND, true));
    }

    @Test
    void toggleOffAllowsOffhandPlacement() {
        assertFalse(OffhandPlacementPolicy.shouldBlock(false, Hand.OFF_HAND, true));
    }

    @Test
    void nonBlockItemInOffhandIsNotBlocked() {
        assertFalse(OffhandPlacementPolicy.shouldBlock(true, Hand.OFF_HAND, false));
        assertFalse(OffhandPlacementPolicy.shouldBlock(true, Hand.MAIN_HAND, false));
        assertFalse(OffhandPlacementPolicy.shouldBlock(false, Hand.OFF_HAND, false));
    }
}
