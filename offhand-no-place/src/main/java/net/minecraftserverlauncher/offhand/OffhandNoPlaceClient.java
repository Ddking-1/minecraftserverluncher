package net.minecraftserverlauncher.offhand;

import net.fabricmc.api.ClientModInitializer;
import net.fabricmc.loader.api.FabricLoader;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

/**
 * Client-side mod: blocks placing blocks from the offhand and provides a
 * toggle button in the pause menu (Esc) and the inventory (E). The setting is
 * persistent; blocking is the default.
 */
public final class OffhandNoPlaceClient implements ClientModInitializer {
    public static final String MOD_ID = "offhand-no-place";
    private static final Logger LOGGER = LoggerFactory.getLogger(MOD_ID);

    @Override
    public void onInitializeClient() {
        OffhandNoPlaceState.setConfig(OffhandNoPlaceConfig.load(
            FabricLoader.getInstance().getConfigDir().resolve(MOD_ID + ".properties")));
        OffhandNoPlaceScreens.register();
        LOGGER.info("Offhand block placement is {}; toggle it in the pause menu or inventory.",
            OffhandNoPlaceState.isBlocking() ? "blocked" : "allowed");
    }
}
