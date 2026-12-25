"""Read the layers of the player figures (static/heroes). Read-only. Format: docs/original-engine.md.

heroes.py check [class ...]    unpack every frame, compare it with the index and count repeated pictures"""
import bisect
import collections
import hashlib
import pathlib
import re
import struct
import sys

import lzallright

import banks

CLASSES = ['surf', 'surm', 'warf', 'warm', 'wizf', 'wizm']
LAYERS = 'ABCDE'       # legs, torso, weapon, head, shield
NAMES = [name + letter for name in CLASSES for letter in LAYERS]
RECORD = struct.Struct('<II4H12h')      # offset, bytes, left, top, width, height, six attachment points
ALL_NAMES = 'heroes'   # stands for all layers on the command line
CACHED = 32            # unpacked groups; the images of one sheet come from a few groups


def expand(names):
    """The names with `heroes` replaced by all layers, without repetitions."""
    return list(dict.fromkeys(n for name in names for n in (NAMES if name == ALL_NAMES else [name])))


class Layer:
    """One of the five layers of a figure: groups of frames, each group packed as one block.
    Like banks.Bank it has `entries` with the size of an image at [4:6], and image(index)."""

    def __init__(self, install, name, letter):
        folder = pathlib.Path(install) / 'static' / 'heroes'
        self.entries = list(RECORD.iter_unpack((folder / f'{name}{letter}.idc').read_bytes()))
        self.path = folder / f'{name}{letter}.bic'
        self.groups = []       # (name, first frame, last + 1), in the order of the blocks
        self.cache = collections.OrderedDict()
        for line in (folder / f'{name}.key').read_text('ascii').splitlines():
            found = re.fullmatch(r'(\w{4}),(\d+),(\d+)', line.strip())
            if found and found[1][2].upper() == letter:     # some groups are named in lower case
                self.groups.append((found[1], int(found[2]), int(found[3])))

        self.groups.sort(key=lambda group: group[1])

    def group(self, name, first, last):
        """Unpacked frames of one group. The first frame holds the place of the block in the file."""
        with open(self.path, 'rb') as f:
            f.seek(self.entries[first][0])
            size, = struct.unpack('<I', f.read(4))
            total = sum(entry[1] for entry in self.entries[first:last])
            data = bytes(lzallright.LZOCompressor.decompress(f.read(size), total))
        if len(data) != total:
            raise ValueError(f'{self.path.name} {name}: {len(data)} instead of {total} bytes')
        out, start = [], 0
        for entry in self.entries[first:last]:
            out.append(data[start:start + entry[1]])
            start += entry[1]
        return out

    def frames(self):
        """(index, unpacked frame) of all frames, group by group."""
        for name, first, last in self.groups:
            yield from enumerate(self.group(name, first, last), first)

    def image(self, index):
        """RGBA array; transparent pixels are black with alpha 0."""
        place = bisect.bisect_right(self.groups, index, key=lambda group: group[1]) - 1
        name, first, last = self.groups[place]
        if not first <= index < last:
            raise ValueError(f'{self.path.name}, frame {index}: in no group')
        if place not in self.cache:
            self.cache[place] = self.group(name, first, last)
            if len(self.cache) > CACHED:
                self.cache.popitem(last=False)
        return banks.decode_sprite(self.cache[place][index - first])


def check(name, install):
    for letter in LAYERS:
        layer = Layer(install, name, letter)
        covered = [n for _, first, last in layer.groups for n in range(first, last)]
        end = max(layer.entries[first][0] for _, first, _ in layer.groups)
        with open(layer.path, 'rb') as f:
            f.seek(end)
            end += 4 + struct.unpack('<I', f.read(4))[0]
        left_over = layer.path.stat().st_size - end
        count = pixels = wrong = empty = 0
        seen, unique = set(), 0
        for index, data in layer.frames():
            _, size, _, _, width, height, *_ = layer.entries[index]
            count += 1
            if struct.unpack_from('<I', data)[0] != size or struct.unpack_from('<HH', data, 8) != (width, height):
                wrong += 1
            pixels += width * height
            empty += not width * height
            mark = hashlib.blake2b(data, digest_size=16).digest()
            if mark not in seen:
                seen.add(mark)
                unique += (width + 32) * (height + 32)
            if index % 997 == 0 and width and height:
                assert banks.decode_sprite(data).shape == (height, width, 4), (name, letter, index)
        print(f'{name}{letter}: {len(layer.groups)} groups, {count} frames, {len(layer.entries)} in the index, '
              f'{len(covered) - len(set(covered))} covered twice, {wrong} wrong, {empty} empty, '
              f'{left_over} bytes left over, {len(seen)} different, '
              f'{pixels / 1e6:.0f} megapixels, {unique / 1e6:.0f} different with margin', flush=True)


if __name__ == '__main__':
    if len(sys.argv) < 2 or sys.argv[1] != 'check':
        sys.exit(__doc__)
    for chosen in sys.argv[2:] or CLASSES:
        check(chosen, pathlib.Path(__file__).resolve().parents[2] / 'game' / 'original')
