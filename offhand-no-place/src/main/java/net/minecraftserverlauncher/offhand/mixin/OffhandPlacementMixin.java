package net.minecraftserverlauncher.offhand.mixin;

import net.minecraft.client.network.ClientPlayerEntity;
import net.minecraft.client.network.ClientPlayerInteractionManager;
import net.minecraft.entity.player.PlayerEntity;
import net.minecraft.util.ActionResult;
import net.minecraft.util.Hand;
import net.minecraft.util.hit.BlockHitResult;
import net.minecraftserverlauncher.offhand.OffhandNoPlaceState;
import net.minecraftserverlauncher.offhand.OffhandPlacementPolicy;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfoReturnable;

/**
 * MinecraftClient.doItemUse() tries Hand.MAIN_HAND first and then Hand.OFF_HAND.
 * Block placement and block-item use from the offhand happen in these two
 * interaction-manager calls; returning PASS before any packet is sent stops
 * the offhand placement without affecting the main hand.
 */
@Mixin(ClientPlayerInteractionManager.class)
public abstract class OffhandPlacementMixin {

    @Inject(method = "interactBlock", at = @At("HEAD"), cancellable = true)
    private void offhandNoPlace$blockOffhandBlockUse(
        ClientPlayerEntity player, Hand hand, BlockHitResult hitResult, CallbackInfoReturnable<ActionResult> cir) {
        if (OffhandPlacementPolicy.shouldBlock(
            OffhandNoPlaceState.isBlocking(), hand, player.getStackInHand(hand))) {
            cir.setReturnValue(ActionResult.PASS);
        }
    }

    @Inject(method = "interactItem", at = @At("HEAD"), cancellable = true)
    private void offhandNoPlace$blockOffhandItemUse(
        PlayerEntity player, Hand hand, CallbackInfoReturnable<ActionResult> cir) {
        if (OffhandPlacementPolicy.shouldBlock(
            OffhandNoPlaceState.isBlocking(), hand, player.getStackInHand(hand))) {
            cir.setReturnValue(ActionResult.PASS);
        }
    }
}
