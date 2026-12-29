# Offhand No Place

Client-side Fabric mod for Minecraft 1.20.1 (requires Fabric API, already in
the launcher instance).

- Blocks placing blocks from the offhand (any `BlockItem`, vanilla or modded);
  the main hand is unaffected.
- Adds a toggle button in the pause menu (Esc), in the survival inventory (E)
  and in the creative inventory (E in creative mode):
  - Pause menu and creative inventory: bottom-left corner.
  - Survival inventory: directly below the 176 px wide inventory panel.
  Both show and toggle the same setting:
  - `Offhand lerakás: TILTVA` / "Offhand placing: BLOCKED" (default)
  - `Offhand lerakás: ENGEDVE` / "Offhand placing: ALLOWED"
- The setting is saved to `config/offhand-no-place.properties`.

## How it works

`MinecraftClient.doItemUse()` tries the main hand and then the offhand.
`OffhandPlacementMixin` cancels `ClientPlayerInteractionManager.interactBlock`
and `interactItem` at HEAD (returning `ActionResult.PASS`) when the hand is
`OFF_HAND` and the held item is a `BlockItem`, so no placement packet is sent.

## Build / test

```bat
gradlew.bat build
```

Output: `build/libs/offhand-no-place-0.1.0.jar`.

The build pins the Java toolchain to 17 because Minecraft 1.20.1 and Fabric
Loader 0.16.x need Java 17 at runtime, while this Gradle/Loom version runs on
Java 25. If Gradle does not find a local JDK 17, it can download one or you can
point it at one with `org.gradle.java.installations.paths`.
