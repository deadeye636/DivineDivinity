"""Finer maps for the journal: upscales the finest one of the game (1/8 of the world) to 1/4 and 1/2.

maps.py upscale [map ...]    needs ComfyUI; continues where it stopped, a file assets/hd/maps/stop ends it after the current block
maps.py pack                 writes the map files to assets/hd/maps
maps.py install <work|work_de>   copies them into a working copy of the game; the renderer then offers the further zoom levels
maps.py status

Format of the files: docs/original-engine.md."""
import os
import pathlib
import shutil
import struct
import sys
import time
from concurrent.futures import ProcessPoolExecutor

import lzallright
import numpy as np
from PIL import Image, ImageFilter

import banks
import full_run
import images

MAPS, WIDTH, HEIGHT = 5, 4096, 8192
TILE = 64
BLOCK, MARGIN = 320, 32     # pixels of the map of the game; both margins included a block is one PIECE of full_run.py
FACTORS = (2, 4)
OUT = images.ROOT / 'assets' / 'hd' / 'maps'
UNSEEN = 24                 # where nothing is brighter, the map is empty


class Map:
    def __init__(self, number):
        path = images.GAME / 'dat' / f'automap_{number}_{WIDTH}'
        self.offsets = struct.unpack(f'<{WIDTH // TILE * HEIGHT // TILE + 1}I', path.with_suffix('.lzi').read_bytes())
        self.data = path.with_suffix('.lzb').read_bytes()

    def tile(self, x, y):
        at = y * (WIDTH // TILE) + x
        packed = self.data[self.offsets[at]:self.offsets[at + 1]]
        return np.frombuffer(bytes(lzallright.LZOCompressor.decompress(packed, TILE * TILE * 2)), '<u2').reshape(TILE, TILE)

    def picture(self):
        rows = [np.hstack([self.tile(x, y) for x in range(WIDTH // TILE)]) for y in range(HEIGHT // TILE)]
        return banks.rgb565(np.vstack(rows))


def blocks():
    return [(x, y) for y in range(0, HEIGHT, BLOCK) for x in range(0, WIDTH, BLOCK)]


def block_file(number, x, y):
    return OUT / 'blocks' / f'{number}_{y:04d}_{x:04d}.png'


def cut(picture, x, y):
    """A block with its margin, which repeats the outermost pixels at the border of the map."""
    rows = np.clip(np.arange(y - MARGIN, min(y + BLOCK, HEIGHT) + MARGIN), 0, HEIGHT - 1)
    columns = np.clip(np.arange(x - MARGIN, min(x + BLOCK, WIDTH) + MARGIN), 0, WIDTH - 1)
    return picture[rows][:, columns]


def upscale(numbers):
    (OUT / 'blocks').mkdir(parents=True, exist_ok=True)
    stop = OUT / 'stop'
    stop.unlink(missing_ok=True)
    source = OUT / f'input_{os.getpid()}.png'     # several runs may share the maps between them
    started, done = time.time(), 0
    for number in numbers:
        picture = Map(number).picture()
        todo = [(x, y) for x, y in blocks() if not block_file(number, x, y).exists() and cut(picture, x, y).max() >= UNSEEN]
        print(f'map {number}: {len(todo)} blocks', flush=True)
        for x, y in todo:
            if stop.exists():
                print('stopped on request')
                return
            small = Image.fromarray(cut(picture, x, y))
            small.filter(ImageFilter.GaussianBlur(images.BLUR)).save(source)
            for attempt in range(3):
                try:
                    large = full_run.upscale_sheet(source)
                    break
                except (RuntimeError, OSError) as error:
                    print(f'{x}, {y}: {error}', flush=True)
                    if attempt == 2:
                        raise
                    time.sleep(20)
            edge = MARGIN * 4
            target = block_file(number, x, y)
            part = target.with_suffix('.part')
            large.crop((edge, edge, large.width - edge, large.height - edge)).save(part, 'PNG', compress_level=2)
            os.replace(part, target)
            done += 1
            print(f'{time.strftime("%H:%M:%S")}  map {number}  {x}, {y}  {(time.time() - started) / done:.0f} s per block', flush=True)
    source.unlink(missing_ok=True)
    print('finished')


def rgb565(picture):
    p = np.asarray(picture, np.uint16)
    # Rounded instead of cut off, otherwise the map would become darker.
    r, g, b = ((p[..., i] * top + 127) // 255 for i, top in enumerate((31, 63, 31)))
    return (r << 11 | g << 5 | b).astype('<u2')


def packed_row(task):
    """All tiles of one row of blocks: {factor: [tile, ...]}, row by row."""
    number, y = task
    game = Map(number)
    tall = min(BLOCK, HEIGHT - y)
    whole = Image.new('RGB', (WIDTH * 4, tall * 4))
    for x in range(0, WIDTH, BLOCK):
        file = block_file(number, x, y)
        if file.exists():
            with Image.open(file) as block:
                whole.paste(block, (x * 4, 0))
            continue
        wide = min(BLOCK, WIDTH - x)
        tiles = [np.hstack([game.tile(i, j) for i in range(x // TILE, (x + wide) // TILE)]) for j in range(y // TILE, (y + tall) // TILE)]
        whole.paste(Image.fromarray(banks.rgb565(np.vstack(tiles))).resize((wide * 4, tall * 4), Image.Resampling.NEAREST), (x * 4, 0))
    packer = lzallright.LZOCompressor()
    result = {}
    for factor in FACTORS:
        pixels = rgb565(whole.reduce(4 // factor) if factor < 4 else whole)
        result[factor] = [bytes(packer.compress(pixels[j:j + TILE, i:i + TILE].tobytes()))
                          for j in range(0, pixels.shape[0], TILE) for i in range(0, pixels.shape[1], TILE)]
    return result


def missing(number):
    picture = Map(number).picture()
    return [(x, y) for x, y in blocks() if not block_file(number, x, y).exists() and cut(picture, x, y).max() >= UNSEEN]


def pack():
    for number in range(MAPS):
        if missing(number):
            sys.exit(f'map {number} is not complete')
    with ProcessPoolExecutor(4) as pool:
        for number in range(MAPS):
            names = {f: OUT / f'automap_{number}_{WIDTH * f}' for f in FACTORS}
            files = {f: open(names[f].with_suffix('.lzb.part'), 'wb') for f in FACTORS}
            offsets = {f: [16] for f in FACTORS}
            for f in FACTORS:
                files[f].write(struct.pack('<4I', *(WIDTH * f, HEIGHT * f) * 2))
            for row in pool.map(packed_row, [(number, y) for y in range(0, HEIGHT, BLOCK)]):
                for f in FACTORS:
                    for tile in row[f]:
                        files[f].write(tile)
                        offsets[f].append(offsets[f][-1] + len(tile))
            for f in FACTORS:
                files[f].close()
                names[f].with_suffix('.lzi').write_bytes(struct.pack(f'<{len(offsets[f])}I', *offsets[f]))
                os.replace(names[f].with_suffix('.lzb.part'), names[f].with_suffix('.lzb'))
                print(f'map {number}, {WIDTH * f} wide: {offsets[f][-1] / 1e6:.0f} MB', flush=True)


def install(copy):
    if copy not in ('work', 'work_de'):
        sys.exit('only work or work_de')
    target = images.ROOT / 'game' / copy / 'dat'
    files = sorted(OUT.glob('automap_*.lz[bi]'))
    if len(files) != MAPS * len(FACTORS) * 2:
        sys.exit('run pack first')
    for file in files:
        shutil.copyfile(file, target / file.name)
    print(f'{len(files)} files copied')


def main():
    command, *rest = sys.argv[1:] or ['status']
    if command == 'upscale':
        upscale([int(n) for n in rest] or range(MAPS))
    elif command == 'pack':
        pack()
    elif command == 'install' and len(rest) == 1:
        install(rest[0])
    elif command == 'status':
        for number in range(MAPS):
            print(f'map {number}: {len(missing(number))} blocks missing')
    else:
        sys.exit(__doc__)


if __name__ == '__main__':
    main()
