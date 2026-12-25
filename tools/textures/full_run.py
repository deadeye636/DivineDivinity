"""Upscale all images of the game with ComfyUI. Can be stopped at any time and picks up where it left off.

full_run.py prepare [group ...]    write the input sheets (CPU only)
full_run.py upscale [group ...]    run them through ComfyUI, in the order of GROUPS
full_run.py status                 what is done and how long the rest takes
full_run.py compare <group> <n ...> upscale finished sheets again and compare, to check a change of the method

The layers of the player figures (surfA to wizmE) are not part of a run without groups; `heroes` stands for all of them.
COMFY_URL is the address of ComfyUI if it is not the usual one. It has to run on the same computer.

Works in assets/hd/sheets/<group>/<number>: _input.png goes in, .json says what is where, .png is the result, four times
as large and the average of both models. Cutting the results into textures is a separate step without the GPU.
Create assets/hd/STOP to stop after the current sheet; the file is removed at the next start."""
import ctypes
import functools
import json
import os
import pathlib
import sys
import time
import urllib.error
import urllib.request
import uuid

import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter

import banks
import heroes
import images
import roofs
import walls
import world

HD = images.ROOT / 'assets' / 'hd'
SHEETS = HD / 'sheets'
STOP = HD / 'STOP'
URL = os.environ.get('COMFY_URL', 'http://127.0.0.1:8188')
SHEET = 992
PIECE = 384          # ComfyUI gets the sheets in pieces; its own tiles of 512 need more than the 4 GB of the GPU
OVERLAP = 64
BATCH = 400          # images sorted by height together before packing
HERO_BATCH = 3000    # the same for the layers of the figures, which are small
# Animations last: they take most of the time.
GROUPS = ['floor', 'objects', 'slanted', 'bank3', 'roofs', 'bank7', 'bank8', 'bank12', 'bank10', 'bank4', 'bank5',
          'bank6', 'bank9', 'bank1']


# --- input sheets -----------------------------------------------------------------------------------------------

def floor_images(_):
    whole = world.load(images.GAME)
    for pair, place in world.typical_places(whole).items():
        if pair[0] and pair[0][1] != world.VOID:
            yield pair, images.floor_with_margin(world.neighbourhood(whole, place))


def object_images(skipped, slanted):
    neighbours = walls.Neighbours(images.GAME, images.size, images.MARGIN)
    for index in range(len(images.bank(0).entries)):
        companions = neighbours.companions(index)
        runs = images.slanted_runs((0, index)) if companions and slanted else []
        if slanted and not runs:
            continue
        padded = images.pad(images.original(0, index), companions)
        for run in runs:
            yield (0, index, *run), images.straighten(run, padded)
        if not slanted:
            yield (0, index), images.fill(padded)


def bank_images(skipped, number):
    for index in range(len(images.bank(number).entries)):
        try:
            image = images.original(number, index)
        except ValueError as error:  # flags 9 in bank 7; every frame of the figures is readable
            if number in heroes.NAMES:
                raise
            skipped.append([number, index, str(error)])
            continue
        yield (number, index), images.fill(images.pad(image))


def roof_images(_):
    """Whole roofs in overlapping parts, so that the tiles they are drawn in fit together."""
    step = SHEET - 2 * images.MARGIN
    for number, roof in enumerate(roofs.load(images.GAME)):
        padded = images.pad(roof)
        for top in range(0, roof.shape[0], step):
            for left in range(0, roof.shape[1], step):
                part = padded[top:top + SHEET, left:left + SHEET]
                if (part[..., 3] > 0).any():
                    yield (number, left, top), images.fill(part)


SOURCES = {'floor': floor_images, 'roofs': roof_images,
           'objects': lambda skipped: object_images(skipped, False),
           'slanted': lambda skipped: object_images(skipped, True)}


def shelves(batch):
    """Pack images onto sheets of at most SHEET x SHEET, wider or higher only for a single larger image."""
    batch = sorted(batch, key=lambda item: (-item[1].shape[0], -item[1].shape[1]))
    sheet, x, y, row_height = [], 0, 0, 0
    for key, image in batch:
        h, w = image.shape[:2]
        if x and x + w > SHEET:
            x, y, row_height = 0, y + row_height, 0
        if sheet and y + h > SHEET:
            yield sheet
            sheet, x, y, row_height = [], 0, 0, 0
        sheet.append((key, (x, y, w, h), image))
        x, row_height = x + w, max(row_height, h)
    if sheet:
        yield sheet


def prepare(group):
    folder = SHEETS / group
    done = folder / 'prepared.json'
    if done.exists():
        print(f'{group}: already prepared')
        return
    folder.mkdir(parents=True, exist_ok=True)
    skipped, number, count, started = [], 0, 0, time.time()
    source = SOURCES.get(group) or (lambda s: bank_images(s, group if group in heroes.NAMES else int(group[4:])))
    batch = []

    def flush():
        nonlocal number
        for sheet in shelves(batch):
            width = max(x + w for _, (x, _, w, _), _ in sheet)
            height = max(y + h for _, (_, y, _, h), _ in sheet)
            picture = np.zeros((height, width, 3), np.float32)
            for _, (x, y, w, h), image in sheet:
                picture[y:y + h, x:x + w] = image
            blurred = np.round(gaussian_filter(picture, (images.BLUR, images.BLUR, 0))).astype(np.uint8)
            name = folder / f'{number:05}'
            Image.fromarray(blurred).save(f'{name}_input.png', compress_level=3)
            layout = [{'image': key, 'place': place} for key, place, _ in sheet]
            pathlib.Path(f'{name}.json').write_text(json.dumps({'size': [width, height], 'images': layout}))
            number += 1
        batch.clear()

    for item in source(skipped):
        batch.append(item)
        images.forget()
        count += 1
        if len(batch) >= (HERO_BATCH if group in heroes.NAMES else BATCH):
            flush()
    flush()
    done.write_text(json.dumps({'images': count, 'sheets': number, 'skipped': skipped, 'blur': images.BLUR,
                                'margin': images.MARGIN, 'models': images.MODELS}))
    print(f'{group}: {count} images on {number} sheets, {len(skipped)} skipped, {time.time() - started:.0f} s', flush=True)


# --- ComfyUI ----------------------------------------------------------------------------------------------------

def request(path, body=None, headers=None, timeout=30):
    with urllib.request.urlopen(urllib.request.Request(URL + path, body, headers or {}), timeout=timeout) as answer:
        return json.load(answer)


def upload(path, name):
    mark = uuid.uuid4().hex
    parts = [f'--{mark}\r\nContent-Disposition: form-data; name="overwrite"\r\n\r\ntrue\r\n'.encode(),
             f'--{mark}\r\nContent-Disposition: form-data; name="image"; filename="{name}"\r\n'
             f'Content-Type: image/png\r\n\r\n'.encode(), path.read_bytes(), f'\r\n--{mark}--\r\n'.encode()]
    request('/upload/image', b''.join(parts), {'Content-Type': f'multipart/form-data; boundary={mark}'})


def starts(length):
    """Where the pieces begin along one side of a sheet. They overlap by at least OVERLAP."""
    if length <= PIECE:
        return [0]
    count = -(-(length - OVERLAP) // (PIECE - OVERLAP))
    return [round(i * (length - PIECE) / (count - 1)) for i in range(count)]


def submit(source, prefix):
    """Upscale a sheet in pieces small enough for the memory of the GPU; every piece is saved by the node save_<x>_<y>."""
    name = f'{prefix}_input.png'
    upload(source, name)
    with Image.open(source) as picture:
        width, height = picture.size
    nodes = {'load': {'class_type': 'LoadImage', 'inputs': {'image': name}}}
    for model, file in images.MODELS.items():
        nodes[f'{model}_model'] = {'class_type': 'UpscaleModelLoader', 'inputs': {'model_name': file}}
    first, second = images.MODELS
    for y in starts(height):
        for x in starts(width):
            piece = f'{x}_{y}'
            nodes[f'crop_{piece}'] = {'class_type': 'ImageCrop', 'inputs': {
                'image': ['load', 0], 'width': min(PIECE, width), 'height': min(PIECE, height), 'x': x, 'y': y}}
            for model in images.MODELS:
                nodes[f'{model}_{piece}'] = {'class_type': 'ImageUpscaleWithModel', 'inputs': {
                    'upscale_model': [f'{model}_model', 0], 'image': [f'crop_{piece}', 0]}}
            nodes[f'mean_{piece}'] = {'class_type': 'ImageBlend', 'inputs': {
                'image1': [f'{first}_{piece}', 0], 'image2': [f'{second}_{piece}', 0], 'blend_factor': 0.5, 'blend_mode': 'normal'}}
            nodes[f'save_{piece}'] = {'class_type': 'SaveImage', 'inputs': {
                'images': [f'mean_{piece}', 0], 'filename_prefix': f'{prefix}_{piece}'}}
    return request('/prompt', json.dumps({'prompt': nodes}).encode(), {'Content-Type': 'application/json'})['prompt_id']


def ramp(start, length, whole):
    """Weight of a piece along one side: nothing at the outermost pixels, where the model lacks surroundings, then rising
    evenly. At the border of the sheet it stays full."""
    position = np.arange(length * 4) + 0.5
    weight = np.ones(length * 4, np.float32)
    skip, rise = OVERLAP // 4 * 4, OVERLAP // 2 * 4
    if start > 0:
        weight = np.minimum(weight, np.clip((position - skip) / rise, 0, 1))
    if start + length < whole:
        weight = np.minimum(weight, np.clip((length * 4 - position - skip) / rise, 0, 1))
    return np.maximum(weight, 1e-4)


def assemble(pieces, width, height):
    """The whole sheet from {(x, y): file}, blended where the pieces overlap."""
    missing = {(x, y) for y in starts(height) for x in starts(width)} ^ pieces.keys()
    if missing:
        raise RuntimeError(f'pieces do not match the sheet: {sorted(missing)}')
    total = np.zeros((height * 4, width * 4, 3), np.float32)
    weights = np.zeros((height * 4, width * 4, 1), np.float32)
    for (x, y), file in pieces.items():
        with Image.open(file) as picture:
            piece = np.asarray(picture.convert('RGB'), np.float32)
        h, w = piece.shape[0] // 4, piece.shape[1] // 4
        if (w, h) != (min(PIECE, width), min(PIECE, height)):
            raise RuntimeError(f'{file}: wrong size {w * 4}x{h * 4}')
        weight = np.outer(ramp(y, h, height), ramp(x, w, width))[..., None]
        area = np.s_[y * 4:(y + h) * 4, x * 4:(x + w) * 4]
        total[area] += piece * weight
        weights[area] += weight
    return Image.fromarray(np.round(total / weights).astype(np.uint8))


@functools.cache
def output_folder():
    """Where ComfyUI saves pictures, worked out from the place of its models."""
    return pathlib.Path(request('/internal/folder_paths')['upscale_models'][0]).parents[1] / 'output'


def result(prompt_id, limit=900):
    """Finished pieces as {(x, y): file}; raises if the run failed or takes too long."""
    started = time.time()
    while time.time() - started < limit:
        try:
            entry = request(f'/history/{prompt_id}').get(prompt_id)
        except (TimeoutError, urllib.error.URLError):
            entry = None  # busy or gone; the time limit decides
        if entry and entry['status'].get('completed'):
            pieces = {}
            for node, output in entry['outputs'].items():
                _, x, y = node.split('_')
                image = output['images'][0]
                pieces[int(x), int(y)] = output_folder() / image['subfolder'] / image['filename']
            return pieces
        if entry and entry['status'].get('status_str') == 'error':
            raise RuntimeError(f"ComfyUI: {json.dumps(entry['status']['messages'])[-600:]}")
        time.sleep(0.5)
    # Get the job out of the way; otherwise the next ones queue up behind it.
    for path, body in (('/queue', {'delete': [prompt_id]}), ('/interrupt', {'prompt_id': prompt_id})):
        try:
            urllib.request.urlopen(urllib.request.Request(URL + path, json.dumps(body).encode()), timeout=30).close()
        except OSError:
            pass
    raise RuntimeError(f'no result after {limit} s')


def upscale_sheet(path):
    with Image.open(path) as source:
        size = source.size
    # A name of its own for every call: runs beside each other must not swap their pictures, and ComfyUI would answer a
    # repeated one from its cache with files that are gone.
    prefix = f'dd_hd_{uuid.uuid4().hex[:12]}'
    try:
        return assemble(result(submit(path, prefix)), *size)
    finally:
        for folder in (output_folder(), output_folder().parent / 'input'):
            for file in folder.glob(f'{prefix}_*.png'):
                file.unlink(missing_ok=True)


def open_sheets(group):
    return [p for p in sorted((SHEETS / group).glob('*_input.png')) if not p.with_name(p.name.replace('_input', '')).exists()]


def megapixels(path):
    width, height = json.loads(path.with_name(path.name.replace('_input.png', '.json')).read_text())['size']
    return width * height / 1e6


def upscale(groups):
    unprepared = [group for group in groups if not (SHEETS / group / 'prepared.json').exists()]
    if unprepared:
        sys.exit(f"not prepared yet: {', '.join(unprepared)}")
    STOP.unlink(missing_ok=True)
    if sys.platform == 'win32':  # keep the computer awake while this process runs
        ctypes.windll.kernel32.SetThreadExecutionState(0x80000000 | 0x00000001)
    todo = [(group, path) for group in groups for path in open_sheets(group)]
    total, finished, started = sum(megapixels(p) for _, p in todo), 0, time.time()
    print(f'{len(todo)} sheets, {total:.0f} megapixels', flush=True)
    failures = 0
    for number, (group, path) in enumerate(todo, 1):
        if STOP.exists():
            print('stopped on request', flush=True)
            return 3
        target = path.with_name(path.name.replace('_input', ''))
        try:
            part = target.with_suffix('.part')
            upscale_sheet(path).save(part, 'PNG', compress_level=4)
            os.replace(part, target)
            failures = 0
        except (RuntimeError, OSError) as error:
            failures += 1
            print(f'{group} {path.name}: {error}', flush=True)
            if failures >= 5:
                print('giving up after five failures in a row', flush=True)
                return 1
            time.sleep(20)
            continue
        finished += megapixels(path)
        rate = finished / (time.time() - started)
        print(f'{time.strftime("%d.%m. %H:%M:%S")}  {number}/{len(todo)}  {group} {target.name}  '
              f'{rate:.3f} MP/s  left {(total - finished) / rate / 3600:.1f} h', flush=True)
    missing = sum(len(open_sheets(group)) for group in groups)
    print(f'finished, {missing} sheets missing', flush=True)
    return 1 if missing else 0


def compare(group, numbers):
    """Upscale finished sheets again and report how far the result is from the stored one. Changes nothing."""
    for number in numbers:
        path = SHEETS / group / f'{int(number):05}_input.png'
        started = time.time()
        new = np.asarray(upscale_sheet(path), np.int16)
        seconds = time.time() - started
        with Image.open(path.with_name(f'{int(number):05}.png')) as picture:
            old = np.asarray(picture.convert('RGB'), np.int16)
        difference = np.abs(new - old).max(2)
        height, width = old.shape[0] // 4, old.shape[1] // 4
        seams = np.zeros(difference.shape, bool)
        for before, start in zip(starts(height), starts(height)[1:]):
            seams[start * 4:(before + PIECE) * 4] = True
        for before, start in zip(starts(width), starts(width)[1:]):
            seams[:, start * 4:(before + PIECE) * 4] = True
        print(f'{group} {number}: {width}x{height} in {seconds:.0f} s, difference of 255: mean {difference.mean():.2f}, '
              f'at seams {difference[seams].mean() if seams.any() else 0:.2f}, 99.9 % below {np.percentile(difference, 99.9):.0f}, '
              f'largest {difference.max()}', flush=True)
        folder = HD / 'compare'
        folder.mkdir(exist_ok=True)
        Image.fromarray(new.astype(np.uint8)).save(folder / f'{group}_{int(number):05}.png', compress_level=1)


def status(groups):
    for group in groups:
        folder = SHEETS / group
        if (folder / 'prepared.json').exists():
            sheets = len(list(folder.glob('*_input.png')))
            print(f'{group:8} {sheets - len(open_sheets(group)):5} of {sheets:5} sheets done')
        else:
            print(f'{group:8} not prepared')


if __name__ == '__main__':
    command, chosen = sys.argv[1] if len(sys.argv) > 1 else '', sys.argv[2:] or GROUPS
    if command != 'compare':
        chosen = heroes.expand(chosen)
    if command == 'prepare':
        for name in chosen:
            prepare(name)
    elif command == 'upscale':
        sys.exit(upscale(chosen))
    elif command == 'compare':
        compare(sys.argv[2], sys.argv[3:])
    elif command == 'status':
        status(chosen)
    else:
        sys.exit(__doc__)
