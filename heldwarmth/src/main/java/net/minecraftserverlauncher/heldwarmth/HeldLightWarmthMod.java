package net.minecraftserverlauncher.heldwarmth;

import com.github.thedeathlycow.thermoo.api.temperature.HeatingModes;
import com.github.thedeathlycow.thermoo.api.temperature.TemperatureAware;
import net.fabricmc.api.ModInitializer;
import net.fabricmc.fabric.api.event.lifecycle.v1.ServerTickEvents;
import net.minecraft.block.Block;
import net.minecraft.item.BlockItem;
import net.minecraft.item.ItemStack;
import net.minecraft.item.Items;
import net.minecraft.server.MinecraftServer;
import net.minecraft.server.network.ServerPlayerEntity;

/**
 * Server-side held light source warmth for Frostiful/Thermoo.
 *
 * <p>Frostiful's passive warming from light sources only looks at the block light
 * level at the entity's position ({@code AmbientTemperatureController#getHeatAtLocation}):
 * {@code warmth = warmthPerLightLevel * (lightLevel - minLightForWarmth)} for every
 * tick the entity is cold. A light source held in the hand does not raise the block
 * light level, so a player holding a torch still freezes.
 *
 * <p>This mod takes the luminance of the item held in the main hand or off-hand,
 * treats it as a light source placed in the block next to the player
 * ({@code lightLevel = luminance - 1}) and, while the player is cold, adds the same
 * passive warmth with {@link HeatingModes#PASSIVE}. Once the player is no longer
 * cold no more warmth is added, exactly like the block-light warmth applied by
 * Frostiful's {@code applyAwareHeat}.
 */
public final class HeldLightWarmthMod implements ModInitializer {
    /** Matches Frostiful's default {@code environmentConfig.warmthPerLightLevel}. */
    private static final int WARMTH_PER_LIGHT_LEVEL = 2;
    /** Matches Frostiful's default {@code environmentConfig.minLightForWarmth}. */
    private static final int MIN_LIGHT_FOR_WARMTH = 5;

    @Override
    public void onInitialize() {
        ServerTickEvents.END_SERVER_TICK.register(this::onServerTick);
    }

    private void onServerTick(MinecraftServer server) {
        for (ServerPlayerEntity player : server.getPlayerManager().getPlayerList()) {
            if (player.isSpectator() || !player.isAlive()) {
                continue;
            }
            TemperatureAware temperatureAware = (TemperatureAware) (Object) player;
            if (!temperatureAware.thermoo$isCold()) {
                continue;
            }
            int warmth = heldWarmth(player);
            if (warmth > 0) {
                temperatureAware.thermoo$addTemperature(warmth, HeatingModes.PASSIVE);
            }
        }
    }

    private static int heldWarmth(ServerPlayerEntity player) {
        int luminance = Math.max(
                luminance(player.getMainHandStack()),
                luminance(player.getOffHandStack())
        );
        // A light source placed in the adjacent block gives lightLevel = luminance - 1
        // at the player's block position.
        int lightLevel = luminance - 1;
        if (lightLevel < MIN_LIGHT_FOR_WARMTH) {
            return 0;
        }
        return WARMTH_PER_LIGHT_LEVEL * (lightLevel - MIN_LIGHT_FOR_WARMTH);
    }

    private static int luminance(ItemStack stack) {
        if (stack.isEmpty()) {
            return 0;
        }
        if (stack.getItem() instanceof BlockItem blockItem) {
            Block block = blockItem.getBlock();
            return block.getDefaultState().getLuminance();
        }
        // Lava is a light source in the world (luminance 15) even though a lava bucket
        // is not a block item.
        if (stack.isOf(Items.LAVA_BUCKET)) {
            return 15;
        }
        return 0;
    }
}
