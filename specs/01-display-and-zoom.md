# Spec 01: Display and zoom

Status: implemented. 16:9 and 4:3 were checked at 1920×1080 and 1600×1200 on 2026-12-25, full screen with a real mouse and Alt+Tab on 2026-12-26. It is based on decisions E4 to E6 in [specs/README.md](README.md#decisions). Terms are defined in [docs/README.md](../docs/README.md#terms).

## Goal

The game runs in the full resolution of the monitor and still shows the same part of the world as the original.
Players who want to be closer or further away set the zoom in the menu: 0.5 to 2.0, default 1.0.

## Calculation

```text
view height = reference height / zoom
view width  = view height × monitor width / monitor height
scale       = monitor height / view height      (output pixels per world pixel)
```

With the reference height 768:

| Monitor | Zoom | View in world pixels | Scale |
|---|---:|---|---:|
| 1920×1080 | 1.0 | 1365×768 | 1.41 |
| 3840×2160 | 1.0 | 1365×768 | 2.81 |
| 3840×2400 | 1.0 | 1229×768 | 3.13 |
| 3840×2160 | 0.5 | 2731×1536 | 1.41 |
| 3840×2160 | 1.5 | 910×512 | 4.22 |
| 3840×2160 | 2.0 | 683×384 | 5.63 |

Textures with factor 4 are sufficient up to about zoom 1.4 at 3840×2160 and up to 1.28 at 3840×2400. Above that they are enlarged.

## Requirements

- **A1** Changing the resolution at the same aspect ratio does not change the view.
- **A2** The zoom can be set in the menu, takes effect immediately and is saved.
- **A3** Mouse clicks hit the object under the mouse pointer at every zoom and every resolution.
- **A4** The user interface scales independently of the zoom. Text remains legible at 4K.
- **A5** Borderless full screen without changing the monitor mode; 16:9, 16:10 and 4:3 are supported.
- **A6** The game logic keeps its own ticks, 40 per second or as set with ["Game speed"](../renderer/README.md#game-speed). The original lost some of them ([cause](../docs/original-engine.md#frame-rate-and-resolution)). More frames per second do not change the game speed.
- **A7** Sprites do not jitter while scrolling, and no seams appear between floor tiles
  (method in [Spec 02](02-hd-textures.md#floor)).

## Acceptance

- Reference images of the same place in 1080p and 2160p show the same objects at the image edge (A1).
- Change the zoom, restart the game: the value is kept (A2).
- Click test at the four corners and in the centre at the smallest and largest zoom (A3).
- A game hour takes the same time whatever the frame rate (A6). Measured on 2026-12-30: 40 ticks per second with 60 and with 170 to 250 pictures, which gives 72 seconds. A monitor with 120 Hz
  was not at hand.

## Unresolved

- ~~Whether the game can handle more than 1600×1200 internally.~~ Answered on 2026-12-23: the world image runs at 2472×1540, which is zoom 0.5 at
  16:10, and at 2744×1540 at 16:9 and 2056×1540 at 4:3 (2026-12-25). Earlier state: up to that size it fills the whole view with floor and sprites. This
  corresponds to zoom 0.64 at 4:3, 0.77 at 16:10 and 0.85 at 16:9. For 0.5 at 16:9, 2731×1536 would be needed.
- Whether enemies outside the original view react differently because they can be seen and clicked earlier
- ~~Whether the zoom can be added to the existing options menu or needs its own menu~~ Decided on 2026-12-23:
  its own window (E10)
- ~~Whether the game accepts widths such as 1365 or requires fixed steps~~ Answered on 2026-12-23: 1232×768 runs in the menu and
  in the game world, fixed steps are not necessary. The renderer rounds to multiples of 8.
