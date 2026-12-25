# Format of the HD packs

`tools/textures/pack.py` writes one file `assets/hd/packs/<name>.ddhd` per image bank. At startup the renderer reads only
the header and the table, and fetches individual textures through their offset when needed. The files must not be loaded completely into the memory
of the game, because `div.exe` is a 32-bit program. All numbers are little endian.

## Header, 64 bytes

| Offset | Type | Content |
|---:|---|---|
| 0 | 4 bytes | `DDHD` |
| 4 | u32 | Version, currently 1 |
| 8 | u32 | Kind: 0 sprites, 1 floor residuals, 2 roof tiles, 3 figure layers |
| 12 | u32 | Image bank. Figure layers: 5 × figure + layer, both from 0 in the order of `heroes.py` |
| 16 | u32 | Asset factor, currently 4 |
| 20 | u32 | Number of mip levels, currently 3 |
| 24 | u32 | Number of entries |
| 28 | u32 | unused |
| 32 | u64 | Offset of the table |
| 40 | u64 | Offset of the metadata (JSON) |
| 48 | u64 | Length of the metadata |

The table is authoritative: if a key is not in it, the renderer draws the original. The metadata lists
models, blur, mask settings and, as a check, the missing keys. Floor pieces with the black tile
274 never get residuals and are not in this list.

## Table, 40 bytes per entry

Sorted by the two keys, so it can be searched with a binary search.

| Offset | Type | Content |
|---:|---|---|
| 0 | i32 | Sprites: index. Figure layers: number of the image in the `.idc`. Floor: base tile. Roofs: number of the roof |
| 4 | i32 | Sprites and figure layers: 0. Floor: overlay or −1. Roofs: number of the tile, in the order of `roofs.000` |
| 8 | u16, u16 | Width and height of the original image |
| 12 | i16, i16 | Position of the texture relative to the original image, in world pixels |
| 16 | u16, u16 | Width and height of the texture in texels, always multiples of 4 |
| 20 | u32 | Length of the data |
| 24 | u64 | Offset of the data |
| 32 | 8 bytes | Identifier of the original pixels, BLAKE2b as in `cut.py`, `digest` |

Sprites are cropped by their transparent borders, always by whole world pixels. If an image is completely transparent,
texture size, length and offset are 0. Floor pieces carry a margin of two world pixels on all sides for blending, roof tiles one for
the filtering at the edge. Their position is −2 or −1 respectively. A roof tile without a visible edge is cropped as well.

Figure layers have one pack per figure and layer (`surfA` to `wizmE`). The position of the layer within the figure is not in the pack but
in the `.idc` of the game. Because all six figures together have around 1 million entries, the renderer keeps only
identifier, pack and number per entry (16 bytes) and reads the rest when needed.

## Texture data

BC7, alpha not premultiplied, levels one after another with the largest first: fourfold, twofold, single. Levels
whose size is not divisible by 4 are padded to whole blocks. Where nothing is visible in the surrounding area, there is
a fixed block for transparent black.

For floor pieces the color is a signed residual: `residual = value − 128`. The renderer enlarges the original floor
bicubically and adds the residuals, see [Spec 02](../specs/02-hd-textures.md#floor).

## Measured

The mean color loss through BC7 is around 1 of 255 in the largest level and up to just under 3 in the smaller ones. The encoder
runs without partitions: on two images this was four to five times as fast and cost around 0.1 levels. `etcpak.decompress_bc7` (0.9.15) crashes, so
`texture2ddecoder` is used for reading; it returns blue first.
