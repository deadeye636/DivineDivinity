"""Look at finished packs: original beside the result as the renderer will get it.

samples.py sheet <pack> [worst|local|random|key ...]    12 images, chosen by colour difference (mean or worst area),
                                                        by chance, or by index
samples.py scene <frame> <x> <y> <width> <height>       part of a recorded frame, floor and objects from the packs
samples.py roof <number> <x> <y> <width> <height>       part of a roof, put together from its tiles

Writes assets/hd/samples/*.png."""
import csv
import random
import sys

import numpy as np
from PIL import Image

import cut
import heroes
import images
import roofs
import scene
from images import SCALE, enlarge
from pack import PACKS, Pack

OUT = images.ROOT / 'assets' / 'hd' / 'samples'
TRACES = images.ROOT / 'local' / 'traces' / '2026-12-22-gog-1600x1200'
CELL = 480          # largest side of a picture on the sheet
GREY = 96


def on_grey(picture):
    alpha = picture[..., 3:] / 255
    return np.round(picture[..., :3] * alpha + GREY * (1 - alpha)).astype(np.uint8)


def pair(pack, key):
    """Original and result at four times the size, as RGB."""
    if pack.kind == cut.ROOFS:
        image, tiles = roofs.read(images.GAME, roofs.directory(images.GAME)[key[0]])
        x, y, w, h = tiles[key[1]]
        source = image[y:y + h, x:x + w]
    elif pack.kind == cut.FLOOR:
        refs = tuple((pack.bank, index) if index >= 0 else None for index in key)
        source = scene.floor_tile(refs, images.original)
        border = scene.BLEND * SCALE
        added = pack.floor_detail(refs)[border:-border, border:-border]
        return enlarge(source), np.clip(np.round(scene.smooth(source, SCALE) + added), 0, 255).astype(np.uint8)
    else:
        source = images.original(heroes.NAMES[pack.bank] if pack.kind == cut.HEROES else pack.bank, key[0])
    return on_grey(enlarge(source)), on_grey(pack.image(key))


def centre(picture):
    """The middle of a picture, at most CELL on each side, so that single pixels stay visible."""
    y, x = max(picture.shape[0] - CELL, 0) // 2, max(picture.shape[1] - CELL, 0) // 2
    return picture[y:y + CELL, x:x + CELL]


def sheet(name, choice):
    pack = Pack(PACKS / f'{name}.ddhd')
    with open(PACKS / f'{name}.csv', newline='') as f:
        rows = [row for row in csv.DictReader(f, delimiter=';')
                if pack.entries[int(row['key']), int(row['key2'])][4] and int(row['width']) * int(row['height']) >= 400]
    if choice[0] in ('worst', 'local'):
        column = 'error' if choice[0] == 'worst' else 'worst'
        rows.sort(key=lambda row: -float(row[column]))
        rows = rows[:12]
    elif choice[0] == 'random':
        rows = random.Random(int(choice[1]) if len(choice) > 1 else 1).sample(rows, min(12, len(rows)))
    else:
        rows = [row for row in rows if row['key'] in choice][:12]
    canvas = np.full((3 * (CELL + 8), 8 * (CELL + 8), 3), 32, np.uint8)
    for number, row in enumerate(rows):
        key = int(row['key']), int(row['key2'])
        for side, picture in enumerate(map(centre, pair(pack, key))):
            y, x = number // 4 * (CELL + 8), (number % 4 * 2 + side) * (CELL + 8)
            canvas[y:y + picture.shape[0], x:x + picture.shape[1]] = picture
        print(number, key, f"{row['width']}x{row['height']}", 'error', row['error'], 'worst area', row['worst'])
    path = OUT / f'{name}_{choice[0]}.png'
    Image.fromarray(canvas).save(path)
    print(path)


def rebuild(frame, *region):
    floor, sprites = scene.load(TRACES / f'trace_frame_{frame}.csv', 1600)
    details, packs = Pack(PACKS / 'floor.ddhd'), {}

    def get(bank, index):
        if bank not in packs:
            path = PACKS / f'bank{bank}.ddhd'
            packs[bank] = Pack(path) if path.exists() else None
        if packs[bank] and (index, 0) in packs[bank].entries:
            return packs[bank].image((index, 0))
        print('original used for', bank, index)
        return enlarge(images.original(bank, index))

    x, y, width, height = region
    sprites = [s for s in sprites if s[2] < x + width and s[3] < y + height and
               s[2] + images.bank(s[0]).entries[s[1]][1] > x and s[3] + images.bank(s[0]).entries[s[1]][2] > y]
    before = scene.add_sprites(enlarge(scene.render_floor(floor, region, images.original)), sprites, region,
                               lambda bank, index: enlarge(images.original(bank, index)), SCALE)
    after = scene.add_sprites(scene.render_floor(floor, region, images.original, SCALE, details.floor_detail), sprites,
                              region, get, SCALE)
    for name, picture in (('original', before), ('hd', after)):
        path = OUT / f'scene_{frame}_{name}.png'
        Image.fromarray(picture).save(path)
        print(path)


def roof(number, *region):
    pack = Pack(PACKS / 'roofs.ddhd')
    image, tiles = roofs.read(images.GAME, roofs.directory(images.GAME)[number])
    left, top, width, height = region
    after = np.full((height * SCALE, width * SCALE, 3), GREY, np.uint8)
    for tile, (x, y, w, h) in enumerate(tiles):
        if x < left + width and x + w > left and y < top + height and y + h > top:
            if (number, tile) in pack.entries:
                scene.blend(after, pack.image((number, tile)), (x - left) * SCALE, (y - top) * SCALE)
            else:
                print('missing tile', tile)
    before = on_grey(enlarge(image[top:top + height, left:left + width]))
    for name, picture in (('original', before), ('hd', after)):
        path = OUT / f'roof_{number}_{name}.png'
        Image.fromarray(picture).save(path)
        print(path)


if __name__ == '__main__':
    OUT.mkdir(parents=True, exist_ok=True)
    if len(sys.argv) > 2 and sys.argv[1] == 'sheet':
        sheet(sys.argv[2], sys.argv[3:] or ['worst'])
    elif len(sys.argv) == 7 and sys.argv[1] == 'scene':
        rebuild(*map(int, sys.argv[2:]))
    elif len(sys.argv) == 7 and sys.argv[1] == 'roof':
        roof(*map(int, sys.argv[2:]))
    else:
        sys.exit(__doc__)
