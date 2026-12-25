---
name: texture-upscale
description: Upscale original graphics of Divine Divinity (sprites, floor tiles/Bodenkacheln, animations/Animationen, user interface/Oberfläche) fourfold, locally with ComfyUI. Use for "upscale sprite" („Sprite hochskalieren“), "HD textures" („HD-Texturen“), "compare models" („Modelle vergleichen“), "upscale bank" („Bank upscalen“) in this project. Adds the rules for masks, tiles and animations to the global skill comfyui.
---

# Upscaling textures

Start, stop, upload and execution are covered by the global skill `comfyui`; load it first. Requirements are in
`specs/02-hd-textures.md`. Unpacking and assembling is done by `tools/textures/`. The border and
mask values below come from the texture test of 2026-12-22; the floor is assembled by `scene.render_floor`.

## Workflow

Do not use `Texture_Preserve_4K.json`: it stretches every image to 4096×4096. Use only these nodes in
API format instead, without `ImageScale`:

`LoadImage` → `ImageUpscaleWithModel` (model from `UpscaleModelLoader`) → `SaveImage`

All three installed models produce factor 4. `LoadImage` outputs the mask separately and **inverted**
(1 − alpha); the image output contains no transparency.

Model choice (E8): blur every image by 0.5 original pixels, upscale it with Remacri and NMKD Superscale,
and average both results. `probe.py prepare` creates sheets and workflows for this.

Whole banks run through `tools/textures/full_run.py`, not one by one. To start and resume: `resume.ps1` there. Sheets at most 992×992. The script
splits them into pieces of 384 pixels, because 512 tiles spill out of memory on a card with 4 GB VRAM and are then many times slower.

## Preparation per image type

| Image type | Procedure |
|---|---|
| Sprite (bank 0, 3, 5, 8, 12) | Extend the color beyond the mask edge, 16 pixels. Do not send the mask through the model, smooth it by calculation instead (`smooth_mask` in `probe.py`). |
| Wall part (bank 0) | Draw the usual neighbours from the game world into the border, straighten slanted surfaces first (`walls.py`). |
| Floor (bank 2) | Upscale base tile and overlay together, with 16 pixels of surroundings from the most typical place in the game world (`world.py`), if possible without black next to it. Store only the residual relative to bicubic enlargement, with a margin of 2 original pixels. Method: `specs/02-hd-textures.md`, section "Floor"; implementation `scene.render_floor`. |
| Animation (bank 1) | All images of an animation with the same model and the same border. No SD 1.5, it flickers. |
| Roof (bank 11, data in `roofs.000`) | Like a sprite, but individually instead of on a sheet. First assemble it from the 64×64 tiles, upscale in overlapping parts (up to 5400 pixels wide), then split into tiles again. |
| User interface (bank 4) | Look at edges and text separately. Do not upscale font files, a separate solution is planned for them (M6). |

For banks not listed, look at them first and add them here.

Collect small images on sheets up to 992×992 with a 16 pixel border on each side. Store position, bank and index per image in
a JSON file next to the sheet.

## Procedure

1. Choose a sample of at most 20 images per bank, including difficult cases (thin branches, faces, dark areas).
2. Upscale, cut apart, check sizes: exactly width × 4 and height × 4, floor pieces
   with margin 272×272.
3. Build a comparison image: the original enlarged to the same size with nearest neighbour, the result next to it, on a light and
   a dark background.
4. Measure the time per sheet, extrapolate to the bank and present it to the maintainer. Process the whole bank only after the go-ahead.
5. Results go to `assets/hd/<bank>/<index>.png`, floor pieces to `assets/hd/floor/<base_tile>_<overlay>.png`
   (residual + 128). Model, settings and source hash go into the manifest.

## Common errors

- Dark or light fringe: the color was not extended beyond the mask.
- Stair steps at the outlines: the mask went through the model.
- Seams in the floor: tile upscaled without surroundings, overlay treated separately, or finished tiles blended instead of the residuals.
- Fibres, scales, grids: the model takes pixel noise for structure. Was the blur forgotten?
- Light lines in the floor: the floor piece was upscaled with untypical surroundings.
