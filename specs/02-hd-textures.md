# Spec 02: HD textures

Status: implemented. Formats are described in [original-engine.md](../docs/original-engine.md#graphics-data).

## Goal

The user's own game installation is turned into an HD pack with four times the edge length that looks like the original,
only sharper. Every user creates it themselves; the images are not distributed.

## Process

1. Unpack a bank: one PNG with alpha per image, plus a manifest with bank, index, dimensions, flags and hash.
2. Separate color and mask. The color is continued beyond the edge of the sprite, otherwise the model pulls
   the background color in as a fringe.
3. Place many images with spacing on one sheet, so that one pass in ComfyUI handles several images.
4. Blur the color by 0.5 original pixels, upscale fourfold with Remacri and NMKD, average both results. The mask is enlarged and smoothed without a model.
5. Cut up, check dimensions, assemble.
6. Write to a pack as GPU textures (proposal: BC7), addressed by bank and index, floor pieces
   by the pair of base tile and overlay. Their additions are signed and are stored shifted by 128
   (measured −54 to +72).

## Requirements

- **A1** Every result measures exactly width × 4 and height × 4, floor pieces plus overhang. Anchors and collision stay unchanged.
- **A2** Floor tiles meet without a visible seam. Method: see [Floor](#floor).
- **A3** Animations do not flicker. All images of a figure run with the same model and the same settings;
  generative methods with randomness are ruled out for this.
- **A4** If an HD image is missing, the original appears.
- **A5** The run can be aborted and resumed. Unchanged images are recognized by their hash and skipped.
- **A6** The pack records model, settings and hash of the source.
- **A7** Figures from `static\heroes` are upscaled per layer and assembled in the renderer, so that equipment stays
  visible.
- **A8** The menu allows switching between original graphics and HD. It takes effect immediately and is saved.
- **A9** A slider in the menu sets the detail from 0 to 100%, default 100%. It mixes between the softly
  enlarged original (0%) and HD (100%), for the floor through the additions, for sprites through both versions. Outlines
  stay unchanged. For sprites, 0% is implemented as the smallest mip level of the HD image; it has the resolution of the
  original, but not its pixel noise.

Model and blending cannot be set in the game. The model is chosen when the pack is created.

## Models

Remacri, UltraSharp and NMKD Superscale are available locally, all with factor 4. The existing
workflow `Texture_Preserve_4K.json` scales to a fixed 4096×4096 and is not suitable unchanged: non-square
sprites would be distorted, and there is no mask handling.

### Texture probe of 2026-12-22

The comparison covered 18 floor pieces, 19 objects and one walking animation with 12 images (`tools/textures/probe.py`).

| Variant | Color deviation floor / objects / figure | Impression |
|---|---|---|
| Remacri | 2.9 / 3.4 / 4.6 | sharpest; invents scale patterns in posts and cloth, soil becomes stringy, brightens slightly |
| UltraSharp | 4.3 / 4.5 / 6.2 | smooth; invents grid patterns in wood, darkens slightly |
| NMKD Superscale | 3.0 / 2.9 / 3.9 | soil and grass natural; wood and skin grainy |
| Mean of Remacri and NMKD | 2.3 / 2.4 / 3.2 | slightly softer, invented patterns much weaker |
| Mean, blurred beforehand (chosen) | 2.9 / 3.3 / 4.6 | invented patterns weakest; the pixel noise of the original is missing |

The color deviation is the mean difference per color channel (0 to 255) after the result has been scaled down to original
size; for the floor already with the method from [Floor](#floor). Invented details differ from model to
model and weaken when averaged. **The mean was chosen for everything** (E8), since the [cellar scene](#cellar-scene)
with blurring before the model. Its color deviation is higher because the noise of the original is no longer
reproduced. It needs two passes, so twice the time. The table describes the house scene.

- If the mask is enlarged with one of the models, the pixel steps at the edges remain. Blurring
  (0.7 pixels), bicubic enlargement and raising the contrast gives clean outlines and saves GPU time.
- The walking animation looks steady on the comparison page (A3, 2026-12-22).

The RTX 3050 Ti manages around 0.05 megapixels of sheet area per second. With a margin of 16 pixels per image and fully packed sheets
this gives per model: floor 0.2 hours, objects 0.8, roofs 1.0 (without overlap), bank 7 0.5, animations 8.6. For the
mean, double these values. Less well filled sheets take longer; the remaining banks and `static\heroes` are not included in the
calculation.

### Floor

The model sees each tile only next to the neighbors of one occurrence. Next to other neighbors the edge does not match, and
seams appear. They are avoided as follows:

1. Base tile and overlay are upscaled **together** as one floor piece, with 16 pixels of surroundings from the place in the
   game world where it has as little black next to it as possible and where the
   neighbors are the most frequent ones for this piece. The black tile 274 stays as it is. The
   world has 2,879 different pairs, 196 of them with an overlay (`scripts/analysis/count_floor_pairs.py`).
2. Only what the model **adds** compared with simple bicubic enlargement is stored, with 2 original pixels
   of overhang per side.
3. The renderer draws the original floor, enlarges it bicubically and adds the additions. Only these are blended at the
   boundaries. The base brightness therefore always matches the actual neighbor.

| Measurement at tile boundaries | House | Cellar |
|---|---:|---:|
| Brightness jump compared with the other pixel boundaries (vertical / horizontal) | 0.92 / 0.87 | 1.03 / 0.72 |
| largest deviation of the brightness from the original, of 255 levels | 3.7 | 3.6 |
| brightest invented line, in levels | 1.8 | 1.2 |

Without blurring the largest deviation was 2.2 (house) and 2.1 (cellar). Blurring probably brightens dark joints
slightly; this is not noticeable in the image.

An earlier
attempt to blend finished tiles let covered soil show through next to floorboards. The cellar revealed
another weakness, see [Cellar scene](#cellar-scene).

### Cellar scene

Tested on 2026-12-22: 9 floor pieces, 16 objects.

- Good: archway, torches, ladder and the stones of walls seen straight on. The threads of the cobwebs become thicker than in the
  original.
- **Invented fibers** in the stone floor and on walls seen at an angle appeared because the model takes the pixel noise of the
  original for structure. Now every image is blurred by 0.5 original pixels before the model. The fibers
  are greatly reduced in the floor. Wood, fern, soil and face also look calmer in the
  house scene, while joints and edges stay sharp. With 0.8 pixels it becomes blurry.
- **Bright lines at horizontal tile boundaries** appeared where a floor piece was upscaled with the black area outside the
  room as its surroundings. Now the surroundings come from the most typical place in the whole game world
  (`tools/textures/world.py`), and black does not count. The brightest line at a tile boundary dropped from 16.1 to 1.2
  levels; away from the boundaries, for example at joints, the value in the cellar is 7.5. The measurement `bright_lines` in `probe.py`
  shows narrow lines of this kind; wider stripes still have to be spotted by eye.

### Walls

- **Neighbors:** In the game world, wall parts stand next to each other in the same way again and again. If an image has a neighbor that
  stands at the same offset in at least 15% of its places, it counts as a wall part. It is then upscaled with the usual neighbors in
  the margin. The seams in the back wall and the slanted wall are hardly visible as a result.
- **Slanted surfaces** are sheared by exactly 45 degrees, and the model does not recognize bricks in them. Such surfaces are revealed
  by their lower edge, which rises by one pixel per column. Each column is shifted by its own number of pixels, which makes
  the bricks rectangular. Then the image is upscaled and shifted back. An image can have several
  separate slants; each one from 12 columns wide is straightened individually and inserted with a soft transition.
- **Straight cut edges:** If an image is cut off straight over at least 8 pixels, the mask stays hard there. Otherwise
  the background shimmers through at the joint.

Implemented in `tools/textures/walls.py` and `probe.py`, viewed in both scenes. A faint line is still
visible at the archway. The color deviation of the objects rises slightly: house from 3.2 to 3.3, cellar from 3.0 to 3.3.

Bank 0 was measured completely on 2026-12-29 (#28) and viewed in samples and nine assembled scenes. Straightened walls do not look worse than
straight ones: color deviation 2.2 against 2.2, and the joints to neighbors differ no more from the original. Rough straight walls
show more invented fibers than slanted ones. 1,040 images with 1,156 surfaces are straightened; a search in banks 3 to 8, 10 and 12 found no
slanted walls, bank 1 and the roofs were not checked. What remains:

- **Rare walls are not straightened.** An image that stands fewer than three times in the world never counts as a wall part. This affects 55
  images with a slanted wall, 77 places. At zoom 2, twelve of them have wavy or fibrous joints, for example `CPacked.0/2453`, `1249` and `612`.
- **Surfaces under 12 columns** (327 images) are mostly the narrow ends of straight walls. In 14 viewed, the bricks are uneven but hardly noticeable.
- **Level patterns with a slanted edge**, such as paving (`CPacked.0/1610`), are straightened by mistake. It changes almost nothing.

### The full run

`tools/textures/full_run.py` sends all images through ComfyUI, including the averaging of both models. It can be aborted at any
time and continues at the next start. The results are stored as whole sheets in `assets/hd/sheets/`. Cutting,
masks and packing for the game run as a separate step without a GPU, see [Packs](#packs); changes there need
no new run.

- Sheets measure at most 992×992 pixels; only eight larger single images exceed that. Since
  2026-12-23 the script splits each sheet into pieces of 384 pixels with at least 64 pixels of overlap and joins the results
  with soft transitions. ComfyUI's own 512 tiles need 3 to 5.4 GB; on the 4 GB card, memory was
  swapped out as soon as other programs shared the card, and a sheet no longer finished within 15 minutes. With the pieces it is
  1.9 GB.
- The sheets from both methods match: recomputed sheets deviate on average by 0.01 (bank 1, sheets 1000 and 1050) to
  0.06 of 255 (floor 5; objects 50: 0.04), at most by 9, and no more at the transitions than elsewhere (`full_run.py compare`).
- Order: floor, objects, slanted surfaces, remaining banks and roofs, and finally the animations (bank 1).
- Not included: 420 glow masks from bank 7 (`flags = 9`) and fonts. HD versions of the masks were dropped on 2026-12-29 (#37): lightning and magic fire
  are lines that our renderer draws itself, and the one mask seen in use is cut to the shape of a figure at that moment. The figure layers run separately, see
  [Figures](#figures).
- The last 45 sheets from bank 1 and two roof sheets were computed on a second computer on 2026-12-24.

### Interface and fonts

Probe on 2026-12-25. The images are in the [renderer](../renderer/README.md#interface) since then, and so are the texts. What the interface consists of is described in
[original-engine.md](../docs/original-engine.md#interface-images).

- **Images:** the bar at the bottom and the title picture were assembled from the existing packs (banks 8 and 12). They are clean and need no new run.
- **Small letters:** the upscaling models make them lumpy. Enlarging without a model gives even, readable letters: the core of the
  letter and its outline are enlarged separately as smooth masks and then colored. Tried on six fonts.
- **Large gold letters** (menu, headings) keep their shading if the color of the core comes from the surroundings of each pixel instead of one
  color per font.

### Figures

The layers from `static\heroes` are 1,015,280 small images, with margins around 5,000 megapixels on 5,646 sheets. Each layer is upscaled
individually, with the same method as the sprites (A7). Probe on 2026-12-24: one walking movement each of `warm` with all five layers and
`wizf` with three. Three images from each were viewed. The layers join without gaps; armor, hair and hems are clean. The outlines have
a narrow dark fringe.

On the RTX 3050 Ti the run would have taken around 115 hours. It was therefore run on an RX 6950 XT on 2026-12-24
([process](../tools/textures/README.md#figures-on-a-second-computer)). `pack.py` builds packs for it, and the
[renderer](../renderer/README.md#hd-textures) assembles the layers.

The 30 packs take up 31.6 GB, and no image is missing. One sheet (`surfD/00048.png`) was corrupted on disk, cause unknown. It
was recomputed; all other sheets could be read. Compression changes the color at full size by 0.8 to 1.7 of
255 levels on average. On the smallest mip level it is 4.0 to 4.6 for nine packs. They are not damaged: 200 textures from each, compressed again,
matched the pack byte for byte. `check_packs.py` therefore allows 5 instead of 4 for figures; with that, all 30 packs pass.

### Packs

`tools/textures/pack.py` turns the sheets into one pack per bank with BC7 textures in three mip levels
([format](../docs/hd-pack-format.md)). As of 2026-12-25:

| Pack | Textures | Size |
|---|---:|---:|
| Floor | 2,877 | 0.28 GB |
| 0 objects | 7,208 | 1.89 GB |
| Roofs | 28,890 | 2.33 GB |
| 1 animations | 78,853 | 12.18 GB |
| 7 mixed | 4,418 | 0.88 GB |
| remaining eight banks together | 4,368 | 0.97 GB |
| Figure layers, 30 packs | 1,015,280 | 31.60 GB |

- Bank 0 was rebuilt on 2026-12-25. For wall parts the model had the usual neighbors in the image, and their color got into the soft outline. This left a fine bright line
  at the archway in the cellar. Now transparent pixels take the color of the nearest visible pixel.
- All entries have valid dimensions and positions. Compression changes the color at full size by 0.6 to 1.2
  of 255 levels on average.
- The 420 glow masks (`flags = 9`) are missing from bank 7; otherwise every pack is complete.
- Viewed were samples from twelve of the thirteen packs (not from bank 9, the loading images), the house and cellar scenes built from the packs, and two roofs at the
  joint of their parts. No seams or color errors were visible. Rough, noisy surfaces still get some
  invented structure, most of all soil, rock faces and dark wooden roofs.

## Memory requirements

Measured on the GOG version with `scripts/analysis/measure_banks.py`, BC7 with 1 byte per pixel, full rectangle without
mipmaps:

| Bank | Factor 2 | Factor 4 |
|---|---:|---:|
| 0 objects | 0.4 GB | 1.4 GB |
| 1 animations | 3.7 GB | 14.8 GB |
| 2 floor, per tile | 0.1 GB | 0.2 GB |
| 7 mixed | 0.2 GB | 0.8 GB |
| 11 roofs | 0.7 GB | 3.0 GB |
| remaining together | 0.2 GB | 0.8 GB |

In addition there are the figure layers from `static\heroes`: 1,490 megapixels at the dimensions of the original, so around 24 GB at factor 4. Transparent margins are included; cropping
lowers the requirement. With 4 GB of VRAM the game has to load on demand in any case. For bank 1, factor 2 is to be examined; A1
would then have to be adapted for this bank.

What is needed at the same time is much less: in a few minutes of play, 1,800 different images occurred, around
0.2 GB at fourfold size, plus roof tiles. Loading on demand is therefore expected to be sufficient. In bank 1 only 24% of the area is
visible, so cropping is especially worthwhile there.

The largest roof measures 5400×2922. The game draws roofs in tiles of up to 64×64, so the HD textures stay
tiled as well. The assembled roof is upscaled in overlapping parts and then split up again.

## Acceptance

- Comparison of original and HD side by side, plus a walking animation as a loop and a 3×3 area per floor type
- Switching and slider in the running game at the same spot: original, 0%, 50%, 100% (A8, A9)
- Automatic check of all dimensions (A1) and of completeness against the index
