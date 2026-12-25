"""Wall pieces: their usual neighbours in the game world, and faces that run diagonally into the picture.

A model that sees a wall piece alone invents a different border than for the piece next to it. And it cannot read bricks
that are sheared by 45 degrees; shifting every column by its own number of pixels makes them rectangular again."""
import collections
import pathlib
import struct

import numpy as np

import world

MIN_SHARE = 0.1         # a neighbour counts if this part of all places of a piece has it at the same offset
MIN_COMPANION = 0.15    # pieces whose most common neighbour is rarer than this are no wall pieces
MIN_RUN = 12            # narrower diagonal edges are mostly plinths and rubble, in columns
MAX_PLACES = 300        # enough to tell what is usual
REACH = 256             # furthest offset of a neighbour that can touch, in world pixels


def objects(install):
    """All placed objects by image index in bank 0: (region, x, y) of the top left corner."""
    out = collections.defaultdict(list)
    for region in range(world.REGIONS):
        data = (pathlib.Path(install) / 'main' / 'startup' / f'world.x{region}').read_bytes()
        for row, offset in enumerate(struct.unpack_from(f'<{world.ROWS}I', data)):
            for column, cell in enumerate(struct.unpack_from(f'<{world.COLUMNS}H', data, offset)):
                start = offset + 2 * world.COLUMNS + cell
                for n in range(data[start + 6]):
                    place, kind = struct.unpack_from('<II', data, start + 16 + 8 * n)
                    out[kind >> 10 & 0x3FFF].append((region, column * 64 + (place & 63), row * 64 + (place >> 6 & 63)))
    return out


class Neighbours:
    def __init__(self, install, size, margin):
        """size(index) returns (width, height); neighbours count if they reach into the margin around a piece."""
        self.places, self.size, self.margin = objects(install), size, margin
        self.tiles = collections.defaultdict(list)
        for index, places in self.places.items():
            for region, x, y in places:
                self.tiles[region, x // REACH, y // REACH].append((index, x, y))

    def around(self, index, place):
        region, x, y = place
        width, height = self.size(index)
        for tx in (-1, 0, 1):
            for ty in (-1, 0, 1):
                for other, ox, oy in self.tiles[region, x // REACH + tx, y // REACH + ty]:
                    w, h = self.size(other)
                    dx, dy = ox - x, oy - y
                    if (other, dx, dy) != (index, 0, 0) and -w - self.margin < dx < width + self.margin \
                            and -h - self.margin < dy < height + self.margin:
                        yield other, dx, dy

    def companions(self, index):
        """Usual neighbours (index, dx, dy) at the most typical place of a wall piece; empty for everything else."""
        places = self.places.get(index, [])
        places = places[::-(-len(places) // MAX_PLACES) or 1]
        found = [set(self.around(index, place)) for place in places]
        counts = collections.Counter(n for neighbours in found for n in neighbours)
        if len(places) < 3 or not counts or counts.most_common(1)[0][1] < MIN_COMPANION * len(places):
            return []
        usual = {n for n, count in counts.items() if count >= MIN_SHARE * len(places)}
        best = max((neighbours & usual for neighbours in found), key=lambda s: sum(counts[n] for n in s))
        return sorted(best, key=lambda n: n[2] + self.size(n[0])[1])


def slanted_columns(alpha, window=16):
    """Columns whose lower edge rises by one pixel per column, allowing for grass or rubble along the edge."""
    visible = alpha > 0
    height, width = visible.shape
    low = np.where(visible.any(0), height - 1 - np.argmax(visible[::-1], 0), -1)
    out = np.zeros(width, bool)
    offsets = np.arange(window) - (window - 1) / 2
    for x in range(width - window + 1):
        part = low[x:x + window]
        if (part >= 0).all():
            slope = (part * offsets).sum() / (offsets ** 2).sum()
            if abs(slope + 1) < 0.2 and np.abs(part - part.mean() - slope * offsets).max() < 5:
                out[x:x + window] = True
    # The tolerance lets a run start too early, so it is cut back except at the edge of the picture.
    for x in np.flatnonzero(out[1:] & ~out[:-1]) + 1:
        out[x:x + window // 4] = False
    for x in np.flatnonzero(out[:-1] & ~out[1:]):
        out[x + 1 - window // 4:x + 1] = False
    return out


def shear(image):
    """Shift column x down by x pixels. New corners are transparent."""
    height, width = image.shape[:2]
    out = np.zeros((height + width, width, 4), np.uint8)
    for x in range(width):
        out[x:x + height, x] = image[:, x]
    return out


def unshear(large, height, scale):
    """Undo shear on an enlarged picture; height is that of the original image."""
    width = large.shape[1]
    out = np.empty((height * scale, width, large.shape[2]), large.dtype)
    for x in range(width):
        start = max(x - scale // 2, 0)  # centre of the enlarged column relative to its original pixel
        out[:, x] = large[start:start + height * scale, x]
    return out
