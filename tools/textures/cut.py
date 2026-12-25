"""Cut the finished sheets of the full run into textures with outlines, four times as large as the originals.

Works sheet by sheet (roofs: roof by roof), so that several processes can share the work. Every task yields Cut items;
pack.py writes them to disk. Images without a finished sheet are left out, the game then shows the original."""
import collections
import dataclasses
import functools
import hashlib
import json

import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter, uniform_filter

import images
import roofs
import scene
import world
from full_run import SHEET, SHEETS, open_sheets
from images import GAME, MARGIN, SCALE

SPRITES, FLOOR, ROOFS, HEROES = 0, 1, 2, 3
ROOF_BANK = 11
ROOF_BORDER = 1        # original pixels of the neighbouring tiles around a roof tile, for filtering at its edge
FLOOR_OFFSET = 128     # floor additions are signed
EMPTY = np.zeros((0, 0, 4), np.uint8)


@dataclasses.dataclass
class Cut:
    key: tuple          # (index, 0), floor (base, overlay or -1), roofs (roof, tile)
    size: tuple         # width and height of the original image
    left: int           # position of the texture relative to the original image, in original pixels
    top: int
    picture: np.ndarray  # RGBA, empty if the original is fully transparent
    source: bytes       # hash of the original pixels
    error: float        # mean colour difference to the original, 0 to 255
    worst: float        # the same for the worst area of 8 x 8 original pixels


def digest(*arrays):
    out = hashlib.blake2b(digest_size=8)
    for array in arrays:
        out.update(repr(array.shape).encode() + array.tobytes())
    return out.digest()


@functools.lru_cache(maxsize=4)
def sheet(path):
    return np.asarray(Image.open(path).convert('RGB'))


def crop(path, place):
    x, y, w, h = (v * SCALE for v in place)
    return sheet(path)[y:y + h, x:x + w]


def finished(group):
    """(result, layout) of all sheets of a group that have a result."""
    for path in sorted((SHEETS / group).glob('?????.json')):
        if path.with_suffix('.png').exists():
            yield path.with_suffix('.png'), json.loads(path.read_text())['images']


def difference(large, source, visible):
    """Mean and worst local colour difference between the result scaled down and the blurred original."""
    if not visible.any():
        return 0.0, 0.0
    h, w = visible.shape
    small = large.reshape(h, SCALE, w, SCALE, 3).mean((1, 3))
    off = np.abs(small - source).mean(2) * visible
    area = uniform_filter(visible.astype(np.float32), 8, mode='constant')
    local = uniform_filter(off.astype(np.float32), 8, mode='constant') / np.maximum(area, 0.25)
    return float(off.sum() / visible.sum()), float(local.max())


def blurred(image):
    return gaussian_filter(images.fill(image).astype(np.float32), (images.BLUR, images.BLUR, 0))


def trimmed(key, size, left, top, colour, alpha, source, errors):
    """Cut off transparent borders in steps of whole original pixels."""
    rows, columns = np.flatnonzero(alpha.any(1)), np.flatnonzero(alpha.any(0))
    if not len(rows):
        return Cut(key, size, 0, 0, EMPTY, source, *errors)
    x0, x1 = columns[0] // SCALE, columns[-1] // SCALE + 1
    y0, y1 = rows[0] // SCALE, rows[-1] // SCALE + 1
    part = np.s_[y0 * SCALE:y1 * SCALE, x0 * SCALE:x1 * SCALE]
    return Cut(key, size, left + int(x0), top + int(y0), np.dstack([colour[part], alpha[part]]), source, *errors)


def cut_sprites(path, layout, slanted, unfinished):
    """unfinished: objects with a diagonal face whose sheet is still open. They are left out."""
    inner = slice(MARGIN * SCALE, -MARGIN * SCALE)
    for item in layout:
        number, index = item['image']
        if number == 0 and index in unfinished:
            continue
        image = images.original(number, index)
        images.forget()
        height, width = image.shape[:2]
        assert item['place'][2:] == [width + 2 * MARGIN, height + 2 * MARGIN], (number, index)
        colour = crop(path, item['place'])[inner, inner]
        faces = slanted.get(index, ()) if number == 0 else ()
        if faces:
            colour = colour.astype(np.float32)
            for face, place, run in faces:
                images.insert_straightened(colour, crop(face, place).astype(np.float32), run)
            colour = np.clip(np.round(colour), 0, 255).astype(np.uint8)
        visible = image[..., 3] > 0
        if number == 0 and visible.any():
            # The model saw the usual neighbours of a wall piece around it. Their colour must not get into the soft outline,
            # it would be a fine line where the piece meets something else.
            colour = images.fill(np.dstack([colour, images.enlarge(image[..., 3])]))
        errors = difference(colour, blurred(image), visible) if visible.any() else (0.0, 0.0)
        alpha = images.smooth_mask(image[..., 3])
        yield trimmed((index, 0), (width, height), 0, 0, colour, alpha, digest(image), errors)


def cut_floor(path, layout, neighbourhoods):
    border = scene.BLEND
    cut = slice((MARGIN - border) * SCALE, -(MARGIN - border) * SCALE)
    inner = slice(MARGIN, -MARGIN)
    for item, around in zip(layout, neighbourhoods):
        source = images.floor_with_margin(around)
        large = crop(path, item['place'])
        added = large - scene.smooth(source, SCALE)
        picture = np.clip(np.round(added[cut, cut]) + FLOOR_OFFSET, 0, 255).astype(np.uint8)
        tile = source[inner, inner]
        soft = gaussian_filter(source.astype(np.float32), (images.BLUR, images.BLUR, 0))[inner, inner]
        errors = difference(large[MARGIN * SCALE:-MARGIN * SCALE, MARGIN * SCALE:-MARGIN * SCALE], soft,
                            np.ones(tile.shape[:2], bool))
        base, overlay = item['image']
        picture = np.dstack([picture, np.full(picture.shape[:2], 255, np.uint8)])
        yield Cut((base[1], overlay[1] if overlay else -1), (scene.TILE, scene.TILE), -border, -border, picture,
                  digest(tile), *errors)


def cut_roof(number, offset, parts):
    """The parts overlap by twice the margin and are faded into each other there; then the roof is cut into its tiles."""
    image, tiles = roofs.read(GAME, offset)
    loaded = {(left, top): crop(path, place).copy() for path, place, left, top in parts}
    step, height, width = SHEET - 2 * MARGIN, *image.shape[:2]
    ramp = np.minimum(1, (np.arange(SHEET * SCALE) + 0.5) / (2 * MARGIN * SCALE)).astype(np.float32)
    b = ROOF_BORDER
    for tile, (x, y, w, h) in enumerate(tiles):
        x0, y0 = x - b + MARGIN, y - b + MARGIN     # in the roof with its margin
        size = ((h + 2 * b) * SCALE, (w + 2 * b) * SCALE)
        colour, total = np.zeros((*size, 3), np.float32), np.zeros((*size, 1), np.float32)
        complete = True
        for left in range(max(x0 - SHEET + 1, 0) // step * step, x0 + w + 2 * b, step):
            for top in range(max(y0 - SHEET + 1, 0) // step * step, y0 + h + 2 * b, step):
                part_w, part_h = min(SHEET, width + 2 * MARGIN - left), min(SHEET, height + 2 * MARGIN - top)
                if left >= width or top >= height or part_w <= 0 or part_h <= 0:
                    continue
                a0, a1 = max(x0, left), min(x0 + w + 2 * b, left + part_w)
                c0, c1 = max(y0, top), min(y0 + h + 2 * b, top + part_h)
                if a0 >= a1 or c0 >= c1:
                    continue
                part = loaded.get((left, top))
                if part is None:    # not finished, or nothing visible in it
                    padded = image[max(c0 - MARGIN, 0):max(c1 - MARGIN, 0), max(a0 - MARGIN, 0):max(a1 - MARGIN, 0), 3]
                    complete &= not padded.any()
                    continue
                assert part.shape[:2] == (part_h * SCALE, part_w * SCALE), (number, left, top)
                rows, columns = slice((c0 - top) * SCALE, (c1 - top) * SCALE), slice((a0 - left) * SCALE, (a1 - left) * SCALE)
                across = np.minimum(ramp[:part_w * SCALE], ramp[:part_w * SCALE][::-1])[columns]
                down = np.minimum(ramp[:part_h * SCALE], ramp[:part_h * SCALE][::-1])[rows]
                weight = (down[:, None] * across)[..., None]
                target = np.s_[(c0 - y0) * SCALE:(c1 - y0) * SCALE, (a0 - x0) * SCALE:(a1 - x0) * SCALE]
                colour[target] += part[rows, columns] * weight
                total[target] += weight
        if not complete:
            continue
        colour = np.clip(np.round(colour / np.maximum(total, 1e-6)), 0, 255).astype(np.uint8)
        # The outline depends on a few pixels around, so a window around the tile is enough.
        reach = 8
        wx0, wy0, wx1, wy1 = max(x - reach, 0), max(y - reach, 0), min(x + w + reach, width), min(y + h + reach, height)
        window = images.smooth_mask(image[wy0:wy1, wx0:wx1, 3])
        window = np.pad(window, b * SCALE)
        ax, ay = (x - wx0) * SCALE, (y - wy0) * SCALE
        alpha = window[ay:ay + size[0], ax:ax + size[1]]
        original = image[y:y + h, x:x + w]
        visible = original[..., 3] > 0
        cut = slice(b * SCALE, -b * SCALE)
        errors = difference(colour[cut, cut], blurred(original), visible) if visible.any() else (0.0, 0.0)
        yield trimmed((number, tile), (w, h), -b, -b, colour, alpha, digest(original), errors)


@functools.cache
def floor_places():
    whole = world.load(GAME)
    return whole, world.typical_places(whole)


def tasks(pack):
    """(function, arguments) for every sheet or roof of a pack."""
    if pack == 'floor':
        whole, places = floor_places()
        for path, layout in finished('floor'):
            pairs = [tuple(ref and tuple(ref) for ref in item['image']) for item in layout]
            yield cut_floor, (path, layout, [world.neighbourhood(whole, places[pair]) for pair in pairs])
    elif pack == 'roofs':
        parts = collections.defaultdict(list)
        for path, layout in finished('roofs'):
            for item in layout:
                number, left, top = item['image']
                parts[number].append((path, item['place'], left, top))
        for number, offset in enumerate(roofs.directory(GAME)):
            if parts[number]:
                yield cut_roof, (number, offset, parts[number])
    else:
        slanted, unfinished = collections.defaultdict(list), set()
        if pack == 'bank0':
            for path, layout in finished('slanted'):
                for item in layout:
                    slanted[item['image'][1]].append((path, item['place'], item['image'][2:]))
            for path in open_sheets('slanted'):
                layout = json.loads(path.with_name(path.name.replace('_input.png', '.json')).read_text())['images']
                unfinished.update(item['image'][1] for item in layout)
        for path, layout in finished('objects' if pack == 'bank0' else pack):
            faces = {item['image'][1]: slanted[item['image'][1]] for item in layout if item['image'][1] in slanted}
            yield cut_sprites, (path, layout, faces, unfinished)
