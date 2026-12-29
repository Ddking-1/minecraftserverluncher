package net.minecraftserverlauncher.offhand;

import java.nio.file.Path;

/** Holds the active config instance shared by the UI and the mixin. */
public final class OffhandNoPlaceState {
    private static volatile OffhandNoPlaceConfig config =
        new OffhandNoPlaceConfig(Path.of("config", "offhand-no-place.properties"), true);

    private OffhandNoPlaceState() {
    }

    public static void setConfig(OffhandNoPlaceConfig newConfig) {
        config = newConfig;
    }

    public static boolean isBlocking() {
        return config.isBlockingOffhandPlacement();
    }

    public static boolean toggle() {
        return config.toggle();
    }
}
