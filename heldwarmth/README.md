# Held Light Warmth (`heldwarmth`)

Server-side Fabric mod for 1.20.1 (vanilla clients need no mod). It makes a
light-emitting item held in the main hand or off-hand warm the player as if
the light source were placed in the adjacent block.

## Why

Frostiful 1.0.11 with Thermoo 2.3.3 warms entities only from the block light
level at their position (`AmbientTemperatureController#getHeatAtLocation`):

```
warmth = warmthPerLightLevel * (lightLevel - minLightForWarmth)   (when lightLevel >= minLightForWarmth)
```

with defaults `warmthPerLightLevel = 2` and `minLightForWarmth = 5` in
`config/frostiful.json`. Frostiful only applies this heat while the entity is
cold (`applyAwareHeat`). Holding a torch does not raise the block light level,
so players still freeze while carrying one.

## What it does

Every server tick, for each non-spectator living player that is cold
(`thermoo$isCold()`):

1. Take the luminance of the item in the main hand and off-hand (the larger
   one). Luminance comes from the item's block default state
   (`BlockItem#getBlock().getDefaultState().getLuminance()`), so torches (14),
   lanterns and glowstone (15), soul torches/lanterns (10), redstone torches
   (7) and modded light blocks all work automatically; lava buckets count as
   15.
2. Treat it as a placed light source in the neighbouring block:
   `lightLevel = luminance - 1`.
3. If `lightLevel >= 5`, add
   `2 * (lightLevel - 5)` passive temperature via
   `temperatureAware.thermoo$addTemperature(warmth, HeatingModes.PASSIVE)`.

This is the same formula and heating mode Frostiful uses for placed light,
and it stops as soon as the player is no longer cold, so it cannot overheat.

## Build

```
gradlew build
```

`libs/thermoo-2.3.3.jar` (Modrinth, SHA-512
`169866f20bb0a664137e1407d6b1b5702eda1b5539d128f27683cfef202e9ea5ad1eb9f43d027276d78ecc42ff4c24a9e6cf3889e1aa0e02136d8f850104554b`)
is only used for compilation; Thermoo and Fabric API are not bundled. The
output is `build/libs/held-light-warmth-1.0.0.jar` (deployed to
`mods/held-light-warmth-1.0.0.jar` on the server; activates on next restart).
