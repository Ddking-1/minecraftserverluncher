package net.minecraftserverlauncher.offhand;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;

import java.nio.file.Files;
import java.nio.file.Path;

import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertTrue;

class OffhandNoPlaceConfigTest {

    @TempDir
    Path dir;

    @Test
    void defaultsToBlockingWhenTheFileIsMissing() {
        OffhandNoPlaceConfig config = OffhandNoPlaceConfig.load(dir.resolve("missing.properties"));
        assertTrue(config.isBlockingOffhandPlacement());
    }

    @Test
    void togglePersistsAcrossReload() {
        Path file = dir.resolve("config").resolve("offhand-no-place.properties");
        OffhandNoPlaceConfig config = OffhandNoPlaceConfig.load(file);
        assertFalse(config.toggle(), "first toggle turns blocking off");
        assertTrue(Files.isRegularFile(file));

        OffhandNoPlaceConfig reloaded = OffhandNoPlaceConfig.load(file);
        assertFalse(reloaded.isBlockingOffhandPlacement());
        assertTrue(reloaded.toggle(), "second toggle turns blocking back on");

        OffhandNoPlaceConfig reloadedAgain = OffhandNoPlaceConfig.load(file);
        assertTrue(reloadedAgain.isBlockingOffhandPlacement());
    }

    @Test
    void explicitNonTrueValueMeansAllowed() throws Exception {
        Path file = dir.resolve("custom.properties");
        Files.writeString(file, "block_offhand_placement=false\n");
        OffhandNoPlaceConfig config = OffhandNoPlaceConfig.load(file);
        assertFalse(config.isBlockingOffhandPlacement());
    }
}
