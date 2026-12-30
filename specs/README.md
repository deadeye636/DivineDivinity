# Specifications

| Spec | Topic | Status |
|---|---|---|
| [01](01-display-and-zoom.md) | Resolution, view, zoom | built |
| [02](02-hd-textures.md) | Unpacking, upscaling, HD pack | built |
| [03](03-effects.md) | Light and effects | built |
| [04](04-cheats.md) | Cheat window | built |

## Roadmap

- [x] **M0** Groundwork: documentation and specs
- [x] **M1** Feasibility: record the game version, check the formats, trace the renderer calls. Result:
  the way works, [ADR 0001](../docs/adr/0001-technical-approach.md) is accepted.
  - [x] Game version recorded, image banks measured (2026-12-22)
  - [x] Sprite, tile and roof formats checked by unpacking; `flags = 9` in bank 7 explained on 2026-12-24 (glow masks)
  - [x] Code analysis: floor and sprites reach the renderer one by one, but only as pointers
  - [x] Trace of the running game at 1600×1200: 100 % of the floor and 82 % of the world sprites identified, the rest almost only roofs.
    Higher resolutions were not tested
- [x] **M2** Texture sample: up to 20 images each from banks 0, 1 and 2 upscaled, models
  [compared](02-hd-textures.md#texture-probe-of-2026-12-22). Model chosen (E8), cellar
  tested. Fibres and lines in the floor fixed, wall seams and slanted walls much better.
  Animation runs smoothly. Full run started on 2026-12-22. [Packs](02-hd-textures.md#packs) for all banks except the
  animations built on 2026-12-23, animations and figures on 2026-12-24
- [x] **M3** Display: original graphics in 4K with a fixed view and zoom, and a simple menu for the zoom
  - [x] Our own output with Direct3D 11, fixed view, mouse converted ([renderer](../renderer/README.md), 2026-12-23).
    Tested in a window of 1280×800 at first, in full screen on 2026-12-26
  - [x] World drawn apart from the interface; zoom from 0.5 to 2.0 with Ctrl and the mouse wheel, the interface keeps its size (2026-12-23)
  - [x] Menu for the zoom: a window of its own in the game with Ctrl+Z (E10, 2026-12-23)
  - [x] Test in full screen with a real mouse: combat, spells, dropping items, scrolling at the edge, Alt+Tab (2026-12-26)
- [x] **M4** HD textures in the game, loading on demand, switch and detail slider
  - [x] Floor, objects and roofs in HD, light taken from the original picture, loading, switch and slider in the window with Ctrl+Z
    ([renderer](../renderer/README.md#hd-textures), 2026-12-24)
  - [x] Pack for the animations (bank 1) and the 199 missing roof tiles built and checked (2026-12-24)
  - [x] Figures from `static\heroes` in HD (A7)
    - [x] Layers read, pack format, sample with two walking animations (2026-12-24)
    - [x] All six figures calculated and built as packs, 0 gaps (2026-12-24)
    - [x] Layers put together in the renderer, viewed with the warrior standing, walking and fighting (2026-12-24)
    - [x] All six figures viewed with changing equipment, every layer comes from the HD pack (2026-12-25)
  - [x] Melee viewed in HD, 60 frames per second at 1920×1200 (2026-12-24)
  - [x] Spells, caves, catacombs and castle viewed in HD and compared with the original (2026-12-25)
  - [x] Speed up the light at 3840×2400 (2026-12-25): light of the floor from 2.6 to 0.9 ms. ([measurement](../renderer/README.md#hd-textures))
- [x] **M5** Effects ([Spec 03](03-effects.md))
  - [x] F1 Glow of fire and magic, can be switched off and adjusted in the window with Ctrl+Z (2026-12-25)
  - [x] F8 Speed of flames adjustable, 50 % by default (2026-12-25)
  - [x] F4 Soft shadows, softer with the height of what throws them, 50 % by default (2026-12-25)
  - [x] F9 Faint flicker of the light around lamps, with its own switch (2026-12-25)
  - [x] F6 Fog and rain drawn by us, each with its own switch; place, time and amount come from the game (2026-12-25)
  - [x] Dusk and dawn over three hours of the game instead of one, with a switch; storms no longer stop the light in the evening, and no session is without a dusk ([renderer](../renderer/README.md#effects), 2026-12-30)
  - [x] F2 Colours of the day, F3 Smooth motion, F5 Moving water, F7 Relief in the light, F10 Sparks (2026-12-26)
- [x] **Cheats** for playing and testing, off by default (E11, [Spec 04](04-cheats.md))
  - [x] Freeze health, mana and stamina, change attributes, level +1 ([renderer](../renderer/README.md#cheats), 2026-12-24)
  - [x] Turn off wear, teleport to named places (2026-12-25)
  - [x] Items and gold (2026-12-25)
  - [x] Weather, skills and spells, points, revealing the map (2026-12-26)
  - [x] Turn off the weight limit (2026-12-29)
- [x] **M6** Interface, fonts, complete settings menu, installation
  - [x] Bar, icons, window parts and menu pictures in HD ([renderer](../renderer/README.md#interface), 2026-12-25)
  - [x] Texts enlarged smoothly, without a model ([renderer](../renderer/README.md#interface), 2026-12-25)
  - [x] Remaining window frames, buttons and the bar of the map in HD (2026-12-25)
  - [x] Size of the interface from 60 to 125 % ([renderer](../renderer/README.md#size-of-the-interface), 2026-12-25)
  - [x] Map in the journal: two more zoom levels, up to 1/2 of the world ([renderer](../renderer/README.md#map-in-the-journal), 2026-12-25)
  - [x] Settings in one window with three pages (2026-12-26)
  - [x] [Setup program](../installer/README.md) that installs into the game or a copy of it, and removes the renderer again (2026-12-26). It also adds the [quest fixes](../docs/quest-fixes.md) GOG does not have, and [repairs of our own](../docs/quest-fixes.md#our-own-repairs). The HD textures are [created by the player](../docs/create-hd-textures.md)
  - [x] Main menu and loading screen fill wide screens, soft sides instead of black ones on all other pages, version of the renderer in the main menu (E16, E17, [renderer](../renderer/README.md#wide-screens), 2026-12-26)
  - [x] Larger trade window with adjustable height and up to three columns (E19, E20, [renderer](../renderer/README.md#trade-window), 2026-12-28)
  - [x] Journal and bar of the map on new stone that fills wide screens (E18, [renderer](../renderer/README.md#wide-screens), 2026-12-28)
  - [x] Videos scaled to the monitor, also larger ones from a mod ([renderer](../renderer/README.md#videos), 2026-12-27)
  - [x] Our own windows in the look of the game ([renderer](../renderer/README.md#our-own-windows), 2026-12-25)
  - [x] Sign with the time of day in the game, off by default ([renderer](../renderer/README.md#zoom), 2026-12-29)
  - [x] Play in a window with a frame, 50 to 85 % of the monitor ([renderer](../renderer/README.md#window), 2026-12-30)
  - [x] Even speed of the game, 30 to 50 ticks per second ([renderer](../renderer/README.md#game-speed), 2026-12-30)
  - [x] Autosave into three places of its own, off by default ([renderer](../renderer/README.md#autosave), 2026-12-30)
  - [x] (2026-12-25) ESC closes the topmost open window with each press; if none is open, the menu appears as before. Conversations and trade
    stay unchanged
  - [x] (2026-12-25) An adjustable key takes everything out of the topmost open container. The default is the space bar, which otherwise still
    pauses. Books are taken instead of opened. What is too heavy stays in the container

  Both are built by us, the model is the [quality-of-life mod](../docs/sources.md#checked-mods).

M2 and M3 do not depend on each other.

## Decisions

E1 to E7 were decided on 2026-12-19, E2 and E7 extended on 2026-12-22. New points get the next free ID.

- [x] **E1** Technical way: keep the original engine, our own renderer as a plugin. Confirmed by M1 on 2026-12-22.
- [x] **E2** Game version: GOG, English in `game/original/` and since 2026-12-29 German in `game/original_de/`. The CD version in `game/original_cd/` was added later
  (all three CDs since 2026-12-23). Git ignores both.
  German ran from 2026-12-25 on as the GOG version with the texts of the CD, since 2026-12-29 as the German version of GOG ([setup](../renderer/README.md#german-version)).
  Since 2026-12-29 only the GOG version counts, nothing is built for the CD version. GOG offers the game in English, German, French and Russian; the German one works with the setup and the renderer ([comparison](../docs/original-engine.md#german-gog-version-verified-on-2026-12-29)).
- [x] **E3** No GPL code, so that the project can be published. MIT license since 2026-12-25.
- [x] **E4** Reference size of the view: 768 world pixels high.
- [x] **E5** Widescreen: fixed height, width follows the monitor, so more world at the sides than with 4:3.
- [x] **E6** Zoom closer up to 2.0 and also further away. The lower limit is set to 0.5; proven so far are
  0.64 at 4:3, 0.77 at 16:10 and 0.85 at 16:9 (trace at 1600×1200).
- [x] **E7** Git repository, with a remote on GitHub since 2026-12-22.
- [x] **E8** Upscaling model: average of Remacri and NMKD Superscale for everything, blurred before by 0.5 original pixels
  (2026-12-22).
- [x] **E9** Adjustable in the menu: original or HD and the detail; the model only when a pack is built
  (2026-12-22).
- [x] **E10** Zoom menu: a window of the renderer instead of an entry in the options menu of the game. HD switch and
  detail can go in there later (2026-12-23).
- [x] **E11** Cheats: a window of its own with Ctrl+H, only with `cheats=1` in `dd_renderer.ini` (2026-12-24).
- [x] **E12** The repository is in English. Our windows speak English and German (2026-12-25).
- [x] **E13** Our windows get the look of the game together with the HD interface, not before. Otherwise their graphics would have to be done twice (2026-12-25).
- [x] **E16** The renderer appends its version to that of the game in the main menu. It does not replace it, so the version of the game stays visible (2026-12-26).
- [x] **E17** Pages on wide screens: the picture of the main menu and the loading screen is enlarged until it fills the screen, the logo keeps its size. Only the background behind the logo is delivered. Drawing new sides was tried
  and dropped, because it looked pieced together. All other pages get soft sides. The pages themselves are not made wider, because the game only knows layouts for 640, 800 and 1024 pixels (2026-12-26). E14 and E15 are not in use.
- [x] **E18** Journal on wide screens: all of its stone is replaced by new one, instead of going on with the old one or soft sides. Only stone and masks are delivered, parchment and buttons stay those of the game (2026-12-28).
- [x] **E19** The trade window becomes taller, up to the height of the picture, and the player sets how much. Its frame is made longer from the images of the game while it runs, so no image is delivered (2026-12-28).
- [x] **E20** Things side by side in the trade window: one to three, set by the player, two by default. Only the lists of player and merchant get them, as those in the middle stay nearly empty. The default height goes down to 40 %, width is preferred over height (2026-12-28).
