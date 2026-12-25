"""Floor of the game world (main/startup/world.x0 to x4): where does a floor pair have its most typical surroundings?"""
import pathlib
import struct

import numpy as np

REGIONS, ROWS, COLUMNS = 5, 1024, 512
VOID = 274      # black tile outside of rooms
FLOOR_BANK = 2


def load(install):
    """All regions as array (region, row, column, 2) of base and overlay index; -1 means none, for both."""
    out = np.empty((REGIONS, ROWS, COLUMNS, 2), np.int32)
    for region in range(REGIONS):
        data = (pathlib.Path(install) / 'main' / 'startup' / f'world.x{region}').read_bytes()
        shorts = np.frombuffer(data, np.uint8)
        for row, offset in enumerate(struct.unpack_from(f'<{ROWS}I', data)):
            cells = np.frombuffer(data, '<u2', COLUMNS, offset).astype(np.int64) + offset + 2 * COLUMNS
            raw = shorts[cells[:, None] + np.arange(4)].copy()
            out[region, row] = raw.view('<i2')
    return out


def typical_places(world):
    """Map each floor pair to the (region, row, column) whose surroundings are typical for this pair.

    Places with the fewest black or missing tiles among the eight neighbours come first, since a tile upscaled next to
    black gets a bright edge. Among those, the one with the most common direct neighbours wins."""
    keys = world[..., 0].astype(np.int64) << 16 | (world[..., 1] & 0xFFFF)
    pairs, ids = np.unique(keys, return_inverse=True)
    ids = ids.reshape(keys.shape)
    black = np.isin(world[..., 0], (VOID, -1))
    padded = np.pad(black, ((0, 0), (1, 1), (1, 1)), mode='edge').astype(np.int8)
    black_around = sum(padded[:, 1 + r:1 + r + ROWS, 1 + c:1 + c + COLUMNS] for r in (-1, 0, 1) for c in (-1, 0, 1)
                       if r or c)
    score = np.zeros(keys.shape)
    for axis in (1, 2):
        first = tuple(slice(None, -1) if a == axis else slice(None) for a in range(3))
        second = tuple(slice(1, None) if a == axis else slice(None) for a in range(3))
        combined = ids[first] * len(pairs) + ids[second]
        _, inverse, counts = np.unique(combined, return_inverse=True, return_counts=True)
        common = counts[inverse].reshape(combined.shape)
        score[first] += np.where(black[second], 0, common)
        score[second] += np.where(black[first], 0, common)
    order = np.lexsort((-score.ravel(), black_around.ravel(), ids.ravel()))
    best = order[np.searchsorted(ids.ravel()[order], np.arange(len(pairs)))]
    return {to_pair(*world.reshape(-1, 2)[flat]): tuple(int(v) for v in np.unravel_index(flat, keys.shape)) for flat in best}


def to_pair(base, overlay):
    return tuple((FLOOR_BANK, int(index)) if index != -1 else None for index in (base, overlay))


def neighbourhood(world, place):
    """Rows of floor pairs, three by three, around a place; cells beyond the edge of the world repeat it."""
    region, row, column = place
    return [[to_pair(*world[region, min(max(row + r, 0), ROWS - 1), min(max(column + c, 0), COLUMNS - 1)])
             for c in (-1, 0, 1)] for r in (-1, 0, 1)]
