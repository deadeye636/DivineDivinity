"""Measure the image banks of a game install from its CPackedi.<n>c index files. Read-only.
Usage: python scripts/analysis/measure_banks.py game/original"""
import collections
import pathlib
import struct
import sys

folder = pathlib.Path(sys.argv[1]) / 'static' / 'imagelists'
print('Bank  Entries  MPixel  BC7 2x GB  BC7 4x GB  max size  flags')
for bank in range(13):
    data = (folder / f'CPackedi.{bank}c').read_bytes()
    assert len(data) % 56 == 0, f'bank {bank}: length is not a multiple of 56'
    entries = list(struct.iter_unpack('<14I', data))
    pixels = sum(e[1] * e[2] for e in entries)
    flags = dict(collections.Counter(e[3] for e in entries))
    print(f'{bank:4} {len(entries):8} {pixels / 1e6:7.1f} {pixels * 4 / 1e9:10.2f} {pixels * 16 / 1e9:10.2f}'
          f'  {max(e[1] for e in entries)}x{max(e[2] for e in entries)}  {flags}')
