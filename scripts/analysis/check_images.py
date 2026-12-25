"""Unpack a sample of each image bank and check the sprite and tile layout. Read-only.
Usage: check_images.py game/original [images per bank, default 300]
Needs lzallright (LZO1X). Bank 11 (roofs) is stored uncompressed in roofs.000 as tiles of up to 64x64."""
import pathlib
import struct
import sys

import lzallright

folder = pathlib.Path(sys.argv[1]) / 'static' / 'imagelists'
sample = int(sys.argv[2]) if len(sys.argv) > 2 else 300


def check_sprite(cell, width, height):
    """Walk the span table; return the number of visible pixels or raise."""
    total, pixels, w, h = struct.unpack_from('<IIhh', cell)
    assert total == len(cell), 'total size'
    assert (w, h) == (width, height), 'dimensions'
    pos, visible = 12, 0
    for _ in range(h):
        spans = struct.unpack_from('<H', cell, pos)[0]
        offset = struct.unpack_from('<I', cell, pos + 2)[0]
        expected = visible * 2
        assert not spans or offset == expected, 'row offset'
        end = 0
        for s in range(spans):
            start, length = struct.unpack_from('<HH', cell, pos + 6 + 4 * s)
            assert start >= end and start + length <= w, 'span'
            end = start + length
            visible += length
        pos += 8 + 4 * spans
    assert pos == pixels, 'end of span table'
    assert pixels + visible * 2 <= total <= pixels + visible * 2 + 3, 'pixel block'
    return visible


for bank in (b for b in range(13) if b != 11):
    index = (folder / f'CPackedi.{bank}c').read_bytes()
    entries = list(struct.iter_unpack('<14I', index))
    data_file = folder / f'CPackedb.{bank}c'
    size = data_file.stat().st_size
    offsets = sorted({e[0] for e in entries}) + [size]
    following = dict(zip(offsets, offsets[1:]))
    good, visible, area, errors = 0, 0, 0, {}
    with open(data_file, 'rb') as f:
        for e in entries[::max(1, len(entries) // sample)]:
            offset, width, height, flags = e[:4]
            try:
                f.seek(offset)
                raw = f.read(following[offset] - offset)
                expected = struct.unpack_from('<I', raw)[0]
                cell = bytes(lzallright.LZOCompressor.decompress(raw[4:], expected))
                assert len(cell) == expected, 'unpacked size'
                if flags & 1:
                    visible += check_sprite(cell, width, height)
                    area += width * height
                else:
                    assert len(cell) == width * height * 2, 'tile size'
                good += 1
            except Exception as error:  # count every kind of mismatch
                key = f'flags {flags}: {type(error).__name__}: {error}'
                errors[key] = errors.get(key, 0) + 1
    share = f'{visible / area:.0%} visible' if area else ''
    print(f'bank {bank:2}: {good} ok {share} {errors or ""}')

# roofs.000: count, then (offset, index, bank) per roof. Each roof: index, bank, tile count, two unknown values, width
# and height, then per tile x, y and a sprite as above.
index = list(struct.iter_unpack('<14I', (folder / 'CPackedi.11c').read_bytes()))
good = 0
with open(folder / 'roofs.000', 'rb') as f:
    directory = [struct.unpack('<3I', f.read(12)) for _ in range(struct.unpack('<I', f.read(4))[0])]
    for offset, number, bank in directory:
        f.seek(offset)
        head = struct.unpack('<7I', f.read(28))
        assert head[:2] == (number, bank) and head[5:] == index[number][1:3], f'roof {number}: header'
        for _ in range(head[2]):
            x, y, total = struct.unpack('<3I', f.read(12))
            cell = struct.pack('<I', total) + f.read(total - 4)
            width, height = struct.unpack_from('<hh', cell, 8)
            assert width <= 64 and height <= 64 and x % 64 == y % 64 == 0, f'roof {number}: tile'
            assert x + width <= head[5] and y + height <= head[6], f'roof {number}: position'
            check_sprite(cell, width, height)
            good += 1
print(f'roofs  : {len(directory)} roofs, {good} tiles ok')
