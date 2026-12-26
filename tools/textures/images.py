"""What the probe and the full run share: game images, their margins, and masks.

DD_GAME_DIR and DD_HD_DIR name another folder for the game and for the results."""
import os
import pathlib

import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt, gaussian_filter

import banks
import heroes
import scene
import walls

ROOT = pathlib.Path(__file__).resolve().parents[2]
GAME = pathlib.Path(os.environ.get('DD_GAME_DIR') or ROOT / 'game' / 'original')
HD = pathlib.Path(os.environ.get('DD_HD_DIR') or ROOT / 'assets' / 'hd')
# The result is the average of both: invented detail differs and fades, detail from the original stays.
MODELS = {'remacri': '4x_foolhardy_Remacri.pth', 'nmkd': '4x_NMKD-Superscale-SP_178000_G.pth'}
SCALE = 4
BLUR = 0.5                     # before the model, in original pixels; it draws fibres from pixel noise otherwise
MARGIN = 16                    # context around every image; keeps neighbours on a sheet apart as well
MASK_BLUR = 0.7                # in original pixels
MASK_CONTRAST = 4
STRAIGHT_CUT = 8               # visible pixels in a row along the edge of a picture

_banks, _images = {}, {}


def bank(number):
    """An image bank, or a layer of a player figure if `number` is one of heroes.NAMES."""
    if number not in _banks:
        _banks[number] = heroes.Layer(GAME, number[:-1], number[-1]) if number in heroes.NAMES else banks.Bank(GAME, number)
    return _banks[number]


def original(number, index):
    if (number, index) not in _images:
        _images[number, index] = bank(number).image(index)
    return _images[number, index]


def forget(limit=3000):
    """Keep the cache of unpacked images from growing without end."""
    if len(_images) > limit:
        _images.clear()


def size(index):
    """Width and height of an image in bank 0, without unpacking it."""
    return bank(0).entries[index][1:3]


def floor_with_margin(neighbourhood):
    """Visible floor of the middle one of three by three cells, with MARGIN of its neighbours around it."""
    region = (64 - MARGIN, 64 - MARGIN, 64 + 2 * MARGIN, 64 + 2 * MARGIN)
    return scene.render_floor(neighbourhood, region, original)


def fill(image):
    """Give transparent pixels the colour of the nearest visible one."""
    nearest = distance_transform_edt(image[..., 3] == 0, return_distances=False, return_indices=True)
    return image[..., :3][tuple(nearest)]


def pad(image, companions=()):
    """Add MARGIN on each side, with the companions (index, dx, dy) of a wall piece showing there."""
    height, width = image.shape[:2]
    out = np.zeros((height + 2 * MARGIN, width + 2 * MARGIN, 4), np.uint8)
    for index, dx, dy in companions:
        paste(out, original(0, index), dx + MARGIN, dy + MARGIN)
    paste(out, image, MARGIN, MARGIN)
    return out


def paste(target, image, x, y):
    h, w = image.shape[:2]
    x0, y0, x1, y1 = max(x, 0), max(y, 0), min(x + w, target.shape[1]), min(y + h, target.shape[0])
    if x0 < x1 and y0 < y1:
        part = image[y0 - y:y1 - y, x0 - x:x1 - x]
        area = target[y0:y1, x0:x1]
        area[part[..., 3] > 0] = part[part[..., 3] > 0]


def slanted_runs(ref):
    """Column ranges (first, last + 1) of the diagonal faces of a wall piece; most pieces have one, some several."""
    columns = walls.slanted_columns(original(*ref)[..., 3])
    edges = np.flatnonzero(np.diff(np.r_[0, columns, 0]))
    return [(int(a), int(b)) for a, b in zip(edges[::2], edges[1::2]) if b - a >= walls.MIN_RUN]


def straighten(run, padded):
    """One diagonal face of a wall piece with its bricks made rectangular, MARGIN around it."""
    first, last = run
    return fill(walls.shear(padded[:, first:last + 2 * MARGIN]))


def insert_straightened(colour, large, run):
    """Put an upscaled straightened face back into the enlarged picture, fading into the rest of the piece."""
    first, last = run
    inner = slice(MARGIN * SCALE, -MARGIN * SCALE)
    face = walls.unshear(large, colour.shape[0] // SCALE + 2 * MARGIN, SCALE)[inner, inner]
    area = colour[:, first * SCALE:last * SCALE]
    ramp = np.arange(area.shape[1]) / (2 * SCALE)
    weight = np.ones(area.shape[1])
    if first:
        weight = np.minimum(weight, ramp)
    if last * SCALE < colour.shape[1]:
        weight = np.minimum(weight, ramp[::-1])
    area += (face - area) * weight[None, :, None]


def smooth_mask(alpha):
    """Enlarge a hard mask to a soft outline. The models would keep the pixel steps as if they were detail.

    Where a picture is cut off straight, the next piece continues; a soft edge there would let the background through."""
    if (alpha == 255).all():
        return enlarge(alpha)
    padded = np.pad(alpha, 4).astype(np.float32) / 255
    for side in (padded, padded[::-1], padded.T, padded.T[::-1]):  # views, each with one edge of the picture on top
        edge = side[4] > 0
        starts = np.flatnonzero(np.diff(np.r_[0, edge, 0]))
        for first, last in zip(starts[::2], starts[1::2]):
            if last - first >= STRAIGHT_CUT:
                side[:4, first:last] = 1
    size = (padded.shape[1] * SCALE, padded.shape[0] * SCALE)
    large = np.asarray(Image.fromarray(gaussian_filter(padded, MASK_BLUR)).resize(size, Image.Resampling.BICUBIC))
    cut = 4 * SCALE
    soft = np.clip((large - 0.5) * MASK_CONTRAST + 0.5, 0, 1)[cut:-cut, cut:-cut]
    return np.round(soft * 255).astype(np.uint8)


def enlarge(image):
    return image.repeat(SCALE, 0).repeat(SCALE, 1)
