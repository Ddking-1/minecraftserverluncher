package net.minecraftserverlauncher.offhand;

import net.minecraft.item.BlockItem;
import net.minecraft.item.ItemStack;
import net.minecraft.util.Hand;

/**
 * Pure decision logic for blocking offhand block placement, kept separate so
 * it can be unit tested without a running client.
 */
public final class OffhandPlacementPolicy {
    private OffhandPlacementPolicy() {
    }

    /** Core rule, free of Minecraft registries: enabled + offhand + a placeable item. */
    public static boolean shouldBlock(boolean blockingEnabled, Hand hand, boolean blockItem) {
        return blockingEnabled && hand == Hand.OFF_HAND && blockItem;
    }

    /**
     * True when the use of the held stack must be cancelled: the toggle is on,
     * the interaction comes from the offhand, and the item is a placeable
     * block (a {@link BlockItem}, which covers every vanilla and modded block
     * item, including slabs, signs, doors and lily pads).
     */
    public static boolean shouldBlock(boolean blockingEnabled, Hand hand, ItemStack stack) {
        if (stack == null || stack.isEmpty()) {
            return false;
        }
        return shouldBlock(blockingEnabled, hand, stack.getItem() instanceof BlockItem);
    }
}
