"""Texture probe: prepare a small sample for ComfyUI, cut the results apart and build comparison pictures.

probe.py prepare <scene>    sheets, layout.json and one workflow per model in assets/probe/<scene>/work
probe.py finish <scene>     sprites from assets/probe/<scene>/raw/<model> into assets/probe/<scene>/<variant> and
                            comparison pictures into assets/probe/compare

A sample is part of a recorded scene (floor and objects), for some scenes with an animation. Objects are
upscaled twice: each on its own, and wall pieces with their neighbours and with diagonal faces straightened. Everything
stays in assets/ (ignored)."""
import json
import pathlib
import shutil
import sys

import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter

import banks
import images
import scene
import walls
import world
from images import BLUR, GAME, MARGIN, MODELS, ROOT, SCALE, enlarge, original

TRACES = ROOT / 'local' / 'traces' / '2026-12-22-gog-1600x1200'
SCENES = {  # recorded frame, region (x, y, width, height in world pixels), animation class in apackedi.0
    'house': (5399, (560, 620, 480, 270), 1344),
    'cellar': (2399, (440, 290, 480, 270), None),
}
SCENE = sys.argv[2] if len(sys.argv) > 2 else 'house'
FRAME, REGION, ANIMATION = SCENES[SCENE]
OUT = ROOT / 'assets' / 'probe' / SCENE
COMPARE = ROOT / 'assets' / 'probe' / 'compare'
# Which sheets make up the sprites of a variant.
VARIANTS = {'single': ('objects_single',), 'walls': ('objects', 'slanted')}
SHEET_WIDTH = 1024


def overlaps(x, y, width, height):
    left, top, w, h = REGION
    return x < left + w and x + width > left and y < top + h and y + height > top


def sample():
    """Images of the probe: floor pairs (base, overlay), object and animation references."""
    floor, sprites = scene.load(TRACES / f'trace_frame_{FRAME}.csv', 1600)
    pairs = []
    for r, row in enumerate(floor):
        for c, pair in enumerate(row):
            if pair[0] and overlaps(c * 64, r * 64, 64, 64) and pair not in pairs:
                pairs.append(pair)
    objects = []
    for bank, index, x, y in sprites:
        height, width = original(bank, index).shape[:2]
        if overlaps(x, y, width, height) and (bank, index) not in objects:
            objects.append((bank, index))
    frames = [(bank, index) for bank, index, _, _ in banks.animation(GAME, ANIMATION)] if ANIMATION else []
    return floor, sprites, pairs, objects, frames


def pack(pictures):
    """Place padded pictures on a sheet, row by row. Returns the sheet and the positions."""
    order = sorted(pictures, key=lambda k: -pictures[k].shape[0])
    places, x, y, row_height = {}, 0, 0, 0
    for key in order:
        h, w = pictures[key].shape[:2]
        if x + w > SHEET_WIDTH:
            x, y, row_height = 0, y + row_height, 0
        places[key] = (x, y, w, h)
        x, row_height = x + w, max(row_height, h)
    size = (y + row_height, max(p[0] + p[2] for p in places.values()))
    sheet = np.zeros((*size, 3), np.uint8)
    for key, (px, py, w, h) in places.items():
        sheet[py:py + h, px:px + w] = pictures[key]
    return sheet, places


def workflow(model_file, sheets, prefix):
    nodes = {'1': {'class_type': 'UpscaleModelLoader', 'inputs': {'model_name': model_file}}}
    for n, name in enumerate(sheets):
        load, up, save = (str(10 * (n + 1) + k) for k in range(3))
        nodes[load] = {'class_type': 'LoadImage', 'inputs': {'image': f'dd_probe_{SCENE}_{name}.png'}}
        nodes[up] = {'class_type': 'ImageUpscaleWithModel', 'inputs': {'upscale_model': ['1', 0], 'image': [load, 0]}}
        nodes[save] = {'class_type': 'SaveImage', 'inputs': {'filename_prefix': f'dd_probe_{prefix}_{SCENE}_{name}', 'images': [up, 0]}}
    return nodes


def prepare():
    work = OUT / 'work'
    work.mkdir(parents=True, exist_ok=True)
    _, _, pairs, objects, frames = sample()
    whole = world.load(GAME)
    places = world.typical_places(whole)
    neighbours = walls.Neighbours(GAME, images.size, MARGIN)
    companions = {ref: neighbours.companions(ref[1]) for ref in objects}
    padded = {ref: images.pad(original(*ref), companions[ref]) for ref in objects}
    groups = {
        'floor': {pair: images.floor_with_margin(world.neighbourhood(whole, places[pair])) for pair in pairs},
        'objects_single': {ref: images.fill(images.pad(original(*ref))) for ref in objects},
        'objects': {ref: images.fill(image) for ref, image in padded.items()},
        'slanted': {(*ref, *run): images.straighten(run, padded[ref])
                    for ref in objects if companions[ref] for run in images.slanted_runs(ref)},
        'animation': {ref: images.fill(images.pad(original(*ref))) for ref in frames},
    }
    print('wall pieces:', {ref[1]: (len(found), images.slanted_runs(ref)) for ref, found in companions.items() if found})
    groups = {name: pictures for name, pictures in groups.items() if pictures}
    layout = {}
    for name, pictures in groups.items():
        sheet, places = pack(pictures)
        Image.fromarray(sheet).save(work / f'dd_probe_{SCENE}_{name}_source.png')
        blurred = np.round(gaussian_filter(sheet.astype(np.float32), (BLUR, BLUR, 0))).astype(np.uint8)
        Image.fromarray(blurred).save(work / f'dd_probe_{SCENE}_{name}_input.png')
        layout[name] = [{'image': key, 'place': place} for key, place in places.items()]
        print(f'{name}: {len(pictures)} images on {sheet.shape[1]}x{sheet.shape[0]}')
    (work / 'layout.json').write_text(json.dumps(layout, indent=1))
    sheets = [f'{name}_input' for name in groups]
    for model, file in MODELS.items():
        (work / f'workflow_{model}.json').write_text(json.dumps(workflow(file, sheets, model), indent=1))


def load_sheet(path):
    return np.asarray(Image.open(path).convert('RGB'))


def cut_results(name):
    """Average the upscaled sheets of the models and cut them apart: key and enlarged picture with its margin.

    For the floor the picture holds what the models added to a plain enlargement."""
    paths = [sorted((OUT / 'raw' / model).glob(f'dd_probe_{model}_{SCENE}_{name}_input_*.png')) for model in MODELS]
    if not all(paths):
        return
    sheet = sum(load_sheet(found[-1]).astype(np.float32) for found in paths) / len(MODELS)
    source = load_sheet(OUT / 'work' / f'dd_probe_{SCENE}_{name}_source.png')
    for item in json.loads((OUT / 'work' / 'layout.json').read_text())[name]:
        x, y, w, h = item['place']
        large = sheet[y * SCALE:(y + h) * SCALE, x * SCALE:(x + w) * SCALE]
        yield tuple(ref and (tuple(ref) if isinstance(ref, list) else ref) for ref in item['image']), \
            large - scene.smooth(source[y:y + h, x:x + w], SCALE) if name == 'floor' else large


def floor_details():
    """What scene.render_floor needs for each floor pair. The black tile outside of rooms stays plain."""
    cut = slice((MARGIN - scene.BLEND) * SCALE, -(MARGIN - scene.BLEND) * SCALE)
    return {pair: added[cut, cut] for pair, added in cut_results('floor') if pair[0][1] != world.VOID}


def finished_sprites(names):
    """Sprites as RGBA of exactly four times the original size; later sheets replace diagonal faces of earlier ones."""
    colours = {}
    for name in names:
        for ref, large in cut_results(name):
            if name == 'slanted':
                images.insert_straightened(colours[ref[:2]], large, ref[2:])
            else:
                colours[ref] = large[MARGIN * SCALE:-MARGIN * SCALE, MARGIN * SCALE:-MARGIN * SCALE].copy()
    out = {}
    for ref, colour in colours.items():
        alpha = original(*ref)[..., 3]
        out[ref] = np.dstack([np.clip(np.round(colour), 0, 255).astype(np.uint8), images.smooth_mask(alpha)])
        assert out[ref].shape[:2] == (alpha.shape[0] * SCALE, alpha.shape[1] * SCALE), (ref, out[ref].shape)
    return out


def colour_error(large, source):
    """Mean difference per channel (0 to 255) between the original and the result scaled back down."""
    h, w = source.shape[:2]
    small = large[..., :3].reshape(h, SCALE, w, SCALE, 3).mean((1, 3))
    visible = source[..., 3] > 0 if source.shape[2] == 4 else np.ones((h, w), bool)
    return np.abs(small - source[..., :3])[visible]


def border_check(picture, ground, axis):
    """Look for seams at the tile borders across one axis (1: vertical borders, 0: horizontal ones).

    Returns the mean brightness step at tile borders relative to all other original pixel borders of the same picture
    (about 1 without seams), and the largest brightness deviation from the original in the strips of one original
    pixel beside a border segment, after removing the overall deviation (catches bleeding and washed-out joints)."""
    large, small = picture.astype(np.float32).mean(2), ground.astype(np.float32).mean(2)
    if axis == 0:
        large, small = large.T, small.T
    start, other = REGION[1 - axis], REGION[axis]
    lit = (small > 8).repeat(SCALE, 0)  # the black void outside of rooms says nothing about seams
    lit = lit[:, 1:] & lit[:, :-1]
    step = np.abs(np.diff(large, axis=1))[:, SCALE - 1::SCALE]
    at_tile = (np.arange(1, step.shape[1] + 1) + start) % 64 == 0
    h, w = small.shape
    deviation = large.reshape(h, SCALE, w, SCALE).mean((1, 3)) - small
    deviation -= deviation.mean()
    rows = [0, *range(-other % 64 or 64, h, 64), h]
    worst = max(abs(deviation[a:b, column].mean()) for border in np.flatnonzero(at_tile) for column in (border, border + 1)
                for a, b in zip(rows, rows[1:]) if b - a >= 16)
    return step[:, at_tile][lit[:, at_tile]].mean() / step[:, ~at_tile][lit[:, ~at_tile]].mean(), worst


def bright_lines(picture, ground, axis):
    """Brightest line parallel to the tile borders that the model added: at the borders and elsewhere.

    A line is brighter than its surroundings on average over the length of a tile. Joints and planks cause some
    everywhere; seams show as clearly higher values at the borders. Finds lines of up to one original pixel, wider
    strips only show in border_check or to the eye."""
    added, small = (picture - scene.smooth(ground, SCALE)).mean(2), ground.mean(2)
    if axis == 0:
        added, small = added.T, small.T
    start, other = REGION[1 - axis], REGION[axis]
    height, width = small.shape
    at_border, elsewhere = [0], [0]
    for top in range(-other % 64, height - 63, 64):
        profile = added[top * SCALE:(top + 64) * SCALE].mean(0)
        lit = (small[top:top + 64] > 8).mean(0) > 0.9
        for x in range(12, width * SCALE - 16):
            column = x // SCALE
            if lit[column - 3:column + 4].all():
                distance = abs((x / SCALE + start + 32) % 64 - 32)
                line = profile[x] - np.median(profile[x - 6:x + 7])
                (at_border if distance <= scene.BLEND + 0.25 else elsewhere).append(line)
    return max(at_border), max(elsewhere)


def finish():
    COMPARE.mkdir(exist_ok=True)
    shutil.copy(pathlib.Path(__file__).with_name('compare.html'), COMPARE / 'index.html')
    floor, sprites, _, objects, frames = sample()
    keep = set(objects)
    sprites = [s for s in sprites if s[:2] in keep]
    figure, added = finished_sprites(['animation'] if frames else []), floor_details()
    results = {}
    for variant, names in VARIANTS.items():
        results[variant] = finished_sprites(names) | figure
        for (bank, index), image in results[variant].items():
            folder = OUT / variant / str(bank)
            folder.mkdir(parents=True, exist_ok=True)
            Image.fromarray(image).save(folder / f'{index}.png')
    ground = scene.render_floor(floor, REGION, original)
    for name, pictures in {'original': None, **results}.items():
        if pictures is None:
            get, picture = (lambda b, i: enlarge(original(b, i))), enlarge(ground)
        else:
            get, picture = (lambda b, i: pictures[b, i]), scene.render_floor(floor, REGION, original, SCALE, added.get)
            errors = [colour_error(picture, ground).mean(),
                      *(np.concatenate([colour_error(pictures[ref], original(*ref)) for ref in refs]).mean()
                        for refs in (objects, frames) if refs)]
            print(f'{name}: colour error of floor, objects, animation:', ', '.join(f'{e:.1f}' for e in errors))
            for kind, axis in (('vertical', 1), ('horizontal', 0)):
                ratio, worst = border_check(picture, ground, axis)
                print(f'  {kind} tile borders: step ratio {ratio:.2f}, largest brightness deviation {worst:.1f}, '
                      'brightest added line {:.1f}, elsewhere {:.1f}'.format(*bright_lines(picture, ground, axis)))
        Image.fromarray(picture).save(COMPARE / f'{SCENE}_floor_{name}.png')
        picture = scene.add_sprites(picture.copy(), sprites, REGION, get, SCALE)
        Image.fromarray(picture).save(COMPARE / f'{SCENE}_scene_{name}.png')
        if frames:
            save_animation(name, get)
    print('compared', ', '.join(['original', *results]), 'in', COMPARE)


def save_animation(name, get):
    """All frames on a plain background, aligned by their draw offset."""
    frames = banks.animation(GAME, ANIMATION)
    left, top = min(f[2] for f in frames), min(f[3] for f in frames)
    width = max(x + original(b, i).shape[1] for b, i, x, _ in frames) - left
    height = max(y + original(b, i).shape[0] for b, i, _, y in frames) - top
    strip = []
    for bank, index, x, y in frames:
        canvas = np.full((height * SCALE, width * SCALE, 3), 96, np.uint8)
        scene.blend(canvas, get(bank, index), (x - left) * SCALE, (y - top) * SCALE)
        strip.append(Image.fromarray(canvas))
    strip[0].save(COMPARE / f'animation_{name}.webp', save_all=True, append_images=strip[1:], duration=80, loop=0,
                  lossless=True, method=0)


if __name__ == '__main__':
    {'prepare': prepare, 'finish': finish}[sys.argv[1]]()
