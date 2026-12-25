"""Rebuild a recorded frame (tools/renderer-trace) from bank images, at original or upscaled size.

The trace does not hold the scroll offset of the floor, so floor and sprites can be shifted against each other by up to
63 pixels. Images without bank and index (roofs, the player) are missing."""
import csv

import numpy as np
from PIL import Image

TILE = 64
BLEND = 2          # half width of the cross-fade between floor tiles, in original pixels


def load(path, screen_width):
    """Return floor as rows of (base, overlay) and sprites as (bank, index, x, y) in drawing order."""
    with open(path, newline='') as f:
        rows = list(csv.DictReader(f, delimiter=';'))
    ref = lambda r: (int(r['bank']), int(r['index'])) if r['kind'] in ('bank', 'composed') else None
    tiles = [ref(r) for r in rows if r['slot'] == '1c']
    pairs = list(zip(tiles[::2], tiles[1::2]))
    # One column more than fits, unless the view happens to be aligned with the tiles.
    fitting = -(-screen_width // TILE)
    columns = next(n for n in (fitting + 1, fitting) if len(pairs) % n == 0)
    floor = [pairs[i:i + columns] for i in range(0, len(pairs), columns)]
    sprites = [(*ref(r), int(r['a2']), int(r['a3'])) for r in rows if r['slot'] == '20' and ref(r) and ref(r)[0] < 14]
    return floor, sprites


def blend(target, image, x, y):
    """Alpha-blend an RGBA image onto an RGB target, clipped."""
    h, w = image.shape[:2]
    x0, y0, x1, y1 = max(x, 0), max(y, 0), min(x + w, target.shape[1]), min(y + h, target.shape[0])
    if x0 >= x1 or y0 >= y1:
        return
    part = image[y0 - y:y1 - y, x0 - x:x1 - x].astype(np.float32)
    alpha = part[..., 3:] / 255
    area = target[y0:y1, x0:x1]
    area[:] = np.round(area * (1 - alpha) + part[..., :3] * alpha)


def floor_tile(pair, get):
    """What the player sees in a floor cell: the base tile with its overlay, as RGB."""
    base, overlay = pair
    out = get(*base)[..., :3].copy() if base else np.zeros((TILE, TILE, 3), np.uint8)
    if overlay:
        blend(out, get(*overlay), 0, 0)
    return out


def smooth(picture, scale):
    """Plain enlargement without invented detail. Independent of the position, so it can be split into tiles."""
    size = (picture.shape[1] * scale, picture.shape[0] * scale)
    return np.asarray(Image.fromarray(picture).resize(size, Image.Resampling.BICUBIC), np.float32)


def cells(floor, region, reach):
    """Floor cells that touch the region: (pair, x, y) with x, y in world pixels relative to the region."""
    left, top, width, height = region
    for r, row in enumerate(floor):
        for c, pair in enumerate(row):
            x, y = c * TILE - left, r * TILE - top
            if -TILE - reach < x < width + reach and -TILE - reach < y < height + reach:
                yield pair, x, y


def render_floor(floor, region, get, scale=1, detail=None):
    """Floor of the region. Without detail it is the original, enlarged pixel by pixel.

    detail(pair) returns what a model added to smooth(tile) as signed RGB, reaching BLEND original pixels beyond the
    tile. The base brightness comes from the original floor, so it always fits the actual neighbours; only the added
    detail is cross-faded at the borders."""
    _, _, width, height = region
    pad = TILE + 2 * BLEND  # room for tiles cut by the region
    ground = np.zeros((height + 2 * pad, width + 2 * pad, 3), np.uint8)
    for pair, x, y in cells(floor, region, BLEND):
        blend(ground, np.dstack([floor_tile(pair, get), np.full((TILE, TILE), 255, np.uint8)]), x + pad, y + pad)
    inside = np.s_[pad * scale:(pad + height) * scale, pad * scale:(pad + width) * scale]
    if detail is None:
        return ground.repeat(scale, 0).repeat(scale, 1)[inside]
    side = (TILE + 2 * BLEND) * scale
    distance = (np.arange(side) + 0.5) / (2 * BLEND * scale)
    ramp = np.minimum(1, np.minimum(distance, distance[::-1]))
    weight = np.outer(ramp, ramp)[..., None].astype(np.float32)  # weights of neighbours add up to 1
    out = smooth(ground, scale)
    for pair, x, y in cells(floor, region, BLEND):
        added = detail(pair)
        if added is not None:
            x0, y0 = (x - BLEND + pad) * scale, (y - BLEND + pad) * scale
            out[y0:y0 + side, x0:x0 + side] += added * weight
    return np.clip(np.round(out[inside]), 0, 255).astype(np.uint8)


def add_sprites(picture, sprites, region, get, scale=1):
    """Draw sprites onto a floor picture. get(bank, index) returns RGBA at the given scale."""
    left, top, width, height = region
    for bank, index, x, y in sprites:
        if x - left < width and y - top < height:
            blend(picture, get(bank, index), (x - left) * scale, (y - top) * scale)
    return picture
