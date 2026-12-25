"""Check a recorded trace against the game's index files and look at the images it could not identify.
Usage: summarize_trace.py <folder with trace_*.csv> game/original"""
import collections
import csv
import pathlib
import struct
import sys

trace, game = map(pathlib.Path, sys.argv[1:3])
index = {b: list(struct.iter_unpack('<14I', (game / f'static/imagelists/CPackedi.{b}c').read_bytes())) for b in range(13)}


def rows(path):
    with open(path, newline='') as f:
        return list(csv.DictReader(f, delimiter=';'))


images = rows(trace / 'trace_images.csv')
print(len(images), 'distinct images, per bank:', dict(collections.Counter(int(r['bank']) for r in images)))
same = different = 0
texture_bytes = 0
for r in images:
    bank, number, width, height = (int(r[k]) for k in ('bank', 'index', 'width', 'height'))
    if bank in index:
        entry = index[bank][number]
        texture_bytes += entry[1] * entry[2] * 16
        if entry[3] & 1:  # raw tiles have no header to compare
            same, different = same + (entry[1:3] == (width, height)), different + (entry[1:3] != (width, height))
    else:
        texture_bytes += width * height * 16
print(f'dimensions match the index: {same}, differ: {different}')
print(f'these images at 4x, 1 byte per pixel: {texture_bytes / 1e6:.0f} MB')

total = tiles = 0
others = []
print('frame  sprites  unknown  of these on a 64-pixel grid')
for path in sorted(trace.glob('trace_frame_*.csv'), key=lambda p: int(p.stem.split('_')[-1])):
    sprites = [r for r in rows(path) if r['slot'] == '20']
    unknown = [r for r in sprites if r['kind'] == 'unknown']
    # Tiles of one roof share the depth in a4 and the horizontal offset within the grid.
    groups = collections.Counter((r['a4'], int(r['a2']) % 64) for r in unknown)
    grid = [r for r in unknown if int(r['width']) <= 64 and int(r['height']) <= 64
            and groups[r['a4'], int(r['a2']) % 64] > 1]
    others += [(r['width'], r['height']) for r in unknown if r not in grid]
    total, tiles = total + len(unknown), tiles + len(grid)
    print(f"{path.stem.split('_')[-1]:>5} {len(sprites):8} {len(unknown):8} {len(grid):8}")
print(f'{tiles} of {total} unknown sprites are grid tiles, others: {others}')
