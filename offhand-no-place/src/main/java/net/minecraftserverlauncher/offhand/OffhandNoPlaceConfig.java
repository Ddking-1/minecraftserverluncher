package net.minecraftserverlauncher.offhand;

import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

import java.io.IOException;
import java.io.Reader;
import java.io.Writer;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Properties;

/**
 * Tiny key=value file at config/offhand-no-place.properties. Missing or
 * unreadable files keep the safe default (blocking on).
 */
public final class OffhandNoPlaceConfig {
    private static final Logger LOGGER = LoggerFactory.getLogger("offhand-no-place");
    private static final String KEY_BLOCK_OFFHAND = "block_offhand_placement";

    private final Path file;
    private volatile boolean blockOffhandPlacement;

    public OffhandNoPlaceConfig(Path file, boolean blockOffhandPlacement) {
        this.file = file;
        this.blockOffhandPlacement = blockOffhandPlacement;
    }

    public static OffhandNoPlaceConfig load(Path file) {
        boolean blocked = true;
        if (Files.isRegularFile(file)) {
            Properties properties = new Properties();
            try (Reader reader = Files.newBufferedReader(file, StandardCharsets.UTF_8)) {
                properties.load(reader);
                blocked = Boolean.parseBoolean(properties.getProperty(KEY_BLOCK_OFFHAND, "true").trim());
            } catch (IOException | RuntimeException e) {
                LOGGER.warn("Could not read {}; keeping offhand placement blocked", file, e);
            }
        }
        return new OffhandNoPlaceConfig(file, blocked);
    }

    public boolean isBlockingOffhandPlacement() {
        return blockOffhandPlacement;
    }

    public boolean toggle() {
        blockOffhandPlacement = !blockOffhandPlacement;
        save();
        return blockOffhandPlacement;
    }

    public void save() {
        Properties properties = new Properties();
        properties.setProperty(KEY_BLOCK_OFFHAND, Boolean.toString(blockOffhandPlacement));
        try {
            if (file.getParent() != null) {
                Files.createDirectories(file.getParent());
            }
            try (Writer writer = Files.newBufferedWriter(file, StandardCharsets.UTF_8)) {
                properties.store(writer, "offhand-no-place");
            }
        } catch (IOException e) {
            LOGGER.warn("Could not write {}", file, e);
        }
    }
}
