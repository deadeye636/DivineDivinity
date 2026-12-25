"""Read the building roofs from roofs.000 (bank 11). Read-only. Format: docs/original-engine.md."""
import pathlib
import struct

import numpy as np

import banks


def directory(install):
    """File offsets of all roofs in order of their index."""
    with open(pathlib.Path(install) / 'static' / 'imagelists' / 'roofs.000', 'rb') as f:
        count = struct.unpack('<I', f.read(4))[0]
        entries = sorted((struct.unpack('<3I', f.read(12)) for _ in range(count)), key=lambda entry: entry[1])
    for number, (_, index, _) in enumerate(entries):
        assert index == number, f'roof {number} is missing'
    return [offset for offset, _, _ in entries]


def read(install, offset):
    """One roof put together from its tiles as RGBA, and the tiles as (x, y, width, height) in file order."""
    with open(pathlib.Path(install) / 'static' / 'imagelists' / 'roofs.000', 'rb') as f:
        f.seek(offset)
        _, _, count, _, _, width, height = struct.unpack('<7I', f.read(28))
        out, tiles = np.zeros((height, width, 4), np.uint8), []
        for _ in range(count):
            x, y, total = struct.unpack('<3I', f.read(12))
            tile = banks.decode_sprite(struct.pack('<I', total) + f.read(total - 4))
            out[y:y + tile.shape[0], x:x + tile.shape[1]] = tile
            tiles.append((x, y, tile.shape[1], tile.shape[0]))
    return out, tiles


def load(install):
    """Yield all roofs in order of their index, each put together from its tiles as RGBA."""
    for offset in directory(install):
        yield read(install, offset)[0]
