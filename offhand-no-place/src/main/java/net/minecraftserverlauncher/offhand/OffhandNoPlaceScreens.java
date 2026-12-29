package net.minecraftserverlauncher.offhand;

import net.fabricmc.fabric.api.client.screen.v1.ScreenEvents;
import net.minecraft.client.gui.screen.GameMenuScreen;
import net.minecraft.client.gui.screen.Screen;
import net.minecraft.client.gui.screen.ingame.CreativeInventoryScreen;
import net.minecraft.client.gui.screen.ingame.InventoryScreen;
import net.minecraft.client.gui.widget.ButtonWidget;
import net.minecraft.text.Text;
import net.minecraftserverlauncher.offhand.mixin.ScreenAccessor;

/** Adds the same toggle button to the pause menu (Esc) and the inventory (E). */
public final class OffhandNoPlaceScreens {
    private static final int BUTTON_WIDTH = 176;
    private static final int BUTTON_HEIGHT = 20;

    private OffhandNoPlaceScreens() {
    }

    public static void register() {
        ScreenEvents.AFTER_INIT.register((client, screen, scaledWidth, scaledHeight) -> {
            if (!supports(screen)) {
                return;
            }
            ButtonWidget button = ButtonWidget.builder(label(), b -> {
                OffhandNoPlaceState.toggle();
                b.setMessage(label());
            }).dimensions(x(screen, scaledWidth), y(screen, scaledHeight), BUTTON_WIDTH, BUTTON_HEIGHT).build();
            ((ScreenAccessor) screen).offhandNoPlace$addDrawableChild(button);
        });
    }

    static boolean supports(Screen screen) {
        return screen instanceof GameMenuScreen
            || screen instanceof InventoryScreen
            || screen instanceof CreativeInventoryScreen;
    }

    static int x(Screen screen, int scaledWidth) {
        // Survival inventory: align with the 176 px wide player inventory panel.
        // Pause menu and creative inventory: bottom-left corner.
        return screen instanceof InventoryScreen ? scaledWidth / 2 - 88 : 8;
    }

    static int y(Screen screen, int scaledHeight) {
        if (screen instanceof InventoryScreen) {
            // Just below the 166 px tall inventory panel, clamped to the screen.
            return Math.min(scaledHeight / 2 - 83 + 166 + 6, Math.max(0, scaledHeight - BUTTON_HEIGHT - 4));
        }
        // Pause menu and creative inventory: bottom-left corner, clear of the
        // centered pause button column (and of Mod Menu, which inserts its
        // button into that column) and of the creative tabs.
        return Math.max(0, scaledHeight - BUTTON_HEIGHT - 8);
    }

    private static Text label() {
        return Text.translatable(OffhandNoPlaceState.isBlocking()
            ? "offhand-no-place.button.blocked"
            : "offhand-no-place.button.allowed");
    }
}
