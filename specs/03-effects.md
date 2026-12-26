# Spec 03: Modern effects

Status: F1, F4, F6, F8 and F9 implemented on 2026-12-25 ([renderer](../renderer/README.md#effects)), the rest is a draft.

## Goal

The game keeps its mood and gets softer light, smoother motion and more atmosphere. Each effect
can be switched off individually; with everything switched off the result is the original image.

## Candidates in proposed order

| ID | Effect | Needs |
|---|---|---|
| F1 | Soft light from torches, candles and spells with bloom, **implemented** | the lights marked by the game, and bright, colored areas for spells; the `GlowDraw` calls were not needed |
| F2 | Day and night mood with a finer color gradient | ambient light of the game |
| F3 | Smoother motion beyond 40 frames per second | matching of the sprites between two ticks |
| F4 | Soft shadows, **implemented** | the shadow entries of the original renderer |
| F5 | Moving water | list of the water tiles |
| F6 | Fog and rain, **implemented**. Further particles are open | fog values per floor tile and the weather of the game |
| F7 | Light with a spatial effect on sprites | generated normal maps, increases memory use considerably |
| F8 | Calmer flames, speed adjustable, **implemented** | the place where the game moves animations on |
| F9 | Faint flicker of the light around lamps, adjustable and with its own switch, **implemented**. Shadows stay still; swaying ones were tried and rejected (2026-12-25) | the lights marked by the game, as F1 |

## Requirements

- **A1** Effects do not hide anything important to the game: enemies, items and text remain as recognisable as in the original.
- **A2** Light and bloom affect the world, not the user interface and text.
- **A3** The menu offers "Original" and "Modern" as presets, plus individual switches. Current state: one On/Off switch for all effects, and a slider for each;
  "Original" corresponds to Off.
- **A4** Target on a desktop graphics card: 60 frames per second at 3840×2400 with F1 and F2. The laptop with the RTX 3050 Ti is not the measure (2026-12-25). F1 alone has no measurable cost at 1920×1200 and takes 1.1 ms at 3840×2400.
  On the laptop the target is out of reach because of its [output](../renderer/README.md#hd-textures), not because of the effects.

## Acceptance

- With "Original" the image matches the display without effects.
- Comparison images "Original" and "Modern" at three places: village by day, village at night, cave.
- Frame rate measured at the same places and entered here (A4).
