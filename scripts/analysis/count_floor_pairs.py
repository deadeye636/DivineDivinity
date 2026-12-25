"""Count the different floor cells (base tile with overlay) of the whole game world. Read-only.
Usage: count_floor_pairs.py game/original"""
import collections
import pathlib
import struct
import sys

folder = pathlib.Path(sys.argv[1]) / 'main' / 'startup'
total = collections.Counter()
for region in range(5):
    data = (folder / f'world.x{region}').read_bytes()
    pairs = collections.Counter()
    for offset in struct.unpack_from('<1024I', data):  # one sector per row of 512 cells
        for cell in struct.unpack_from('<512H', data, offset):
            pairs[struct.unpack_from('<hh', data, offset + 1024 + cell)] += 1
    print(f'region {region}: {len(pairs)} pairs')
    total += pairs
overlays = {pair: n for pair, n in total.items() if pair[1] != -1}
print(f'all: {len(total)} pairs from {len({base for base, _ in total})} base tiles, {len(overlays)} with overlay '
      f'({sum(overlays.values()) / sum(total.values()):.1%} of all cells)')
