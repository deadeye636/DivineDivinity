"""Read images from the game's image banks (CPackedi/CPackedb). Read-only.
Format: docs/original-engine.md. Bank 11 (roofs) is read by roofs.py."""
import pathlib
import struct

import lzallright
import numpy as np

FLAG_SPRITE = 0x01


def rgb565(values):
    """Expand 16-bit pixels to 8 bits per channel, filling the low bits so that white stays white."""
    v = np.asarray(values, dtype=np.uint16)
    r, g, b = v >> 11, (v >> 5) & 0x3F, v & 0x1F
    return np.stack([r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2], axis=-1).astype(np.uint8)


class Bank:
    def __init__(self, install, number):
        folder = pathlib.Path(install) / 'static' / 'imagelists'
        self.number = number
        self.entries = list(struct.iter_unpack('<14I', (folder / f'CPackedi.{number}c').read_bytes()))
        self.path = folder / f'CPackedb.{number}c'
        offsets = sorted({e[0] for e in self.entries}) + [self.path.stat().st_size]
        self.following = dict(zip(offsets, offsets[1:]))

    def raw(self, index):
        """Unpacked image data as the game stores it."""
        offset = self.entries[index][0]
        with open(self.path, 'rb') as f:
            f.seek(offset)
            packed = f.read(self.following[offset] - offset)
        return bytes(lzallright.LZOCompressor.decompress(packed[4:], struct.unpack_from('<I', packed)[0]))

    def image(self, index):
        """RGBA array; transparent pixels are black with alpha 0."""
        _, width, height, flags = self.entries[index][:4]
        data = self.raw(index)
        if not flags & FLAG_SPRITE:
            colour = rgb565(np.frombuffer(data, '<u2').reshape(height, width))
            return np.dstack([colour, np.full((height, width), 255, np.uint8)])
        if flags != FLAG_SPRITE:
            raise ValueError(f'bank {self.number}, image {index}: flags {flags} not supported')
        return decode_sprite(data)


def decode_sprite(data):
    """RGBA array from a span table followed by the visible pixels."""
    pixels = struct.unpack_from('<I', data, 4)[0]
    width, height = struct.unpack_from('<hh', data, 8)
    colours = rgb565(np.frombuffer(data, '<u2', (len(data) - pixels) // 2, pixels))
    out = np.zeros((height, width, 4), np.uint8)
    pos = 12
    for y in range(height):
        spans, offset = struct.unpack_from('<HI', data, pos)
        source = offset // 2
        for s in range(spans):
            start, length = struct.unpack_from('<HH', data, pos + 6 + 4 * s)
            out[y, start:start + length, :3] = colours[source:source + length]
            out[y, start:start + length, 3] = 255
            source += length
        pos += 8 + 4 * spans
    return out


def animation(install, class_index, family=0):
    """Frames of an animation class: list of (bank, image index, offset x, offset y)."""
    folder = pathlib.Path(install) / 'static' / 'imagelists'
    bank, count, offset, _ = struct.unpack_from('<4I', (folder / f'APackedi.{family}').read_bytes(), class_index * 16)
    data = (folder / f'APackedb.{family}').read_bytes()
    frames = (struct.unpack_from('<5i', data, offset + 32 * n) for n in range(count))
    return [(bank, f[0], f[3], f[4]) for f in frames]
