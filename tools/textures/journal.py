"""Draws the stone behind the journal (CPacked.12/0) anew and wide enough for a screen of 16:9. Needs ComfyUI for draw and finish.

journal.py mask             writes renderer/src/journal-masks.png, prints the table for journal.cpp and shows what stays, in assets/hd/journal/mask_*.png
journal.py draw [count]     several drafts to choose from, in assets/hd/journal
journal.py draft <seed>     one of them
journal.py finish <seed>    enlarges the chosen draft and writes renderer/src/journal-stone.jpg

The page is 1024 pixels wide, a screen of 16:9 has room for 1366. Stone that only went on beside the page did not match its structure, so all of it is
drawn anew. The parchment and the buttons always come from the game of the player, the mask says where they are. The bar below the map (CPacked.12/1381)
lies on the same stone. The smaller pages for a larger interface get the same stone as well, but masks of their own."""
import json
import sys
import time

import numpy as np
from PIL import Image, ImageFilter
from scipy.ndimage import binary_closing, binary_dilation, binary_fill_holes, binary_opening, gaussian_filter, label

import full_run
import images

BANK, PAGE, BAR = 12, 0, 1381
PICTURES = (0, 1, 2, 1381, 1382, 1383)     # page and bar for 1024, 800 and 640 pixels. The same order in journal.cpp
WIDTH, HEIGHT = 1024, 768
WIDE = 1368                         # 16:9 and a little more, a multiple of 8 for the model. The same in journal.cpp
SIDE = (WIDE - WIDTH) // 2
LARGE = 3                           # enlargement of the stone in the file. The same in journal.cpp
SAMPLE = (440, 672, 912, 766)       # a large piece of stone in the page, the model starts from its structure
BLOCK, OVERLAP = 48, 16             # pieces of it
LIFT = 0.5                          # the stone is almost black. The model sees it brightened with this exponent
CHECKPOINT = 'DreamShaper8_pruned.safetensors'
STEPS, STRENGTH, GUIDANCE = 30, 0.6, 4.5
WANTED = 'close-up of rough weathered slate, fine rugged relief, small pits and thin horizontal ridges, like petrified bark, dark bluish grey stone texture, evenly lit, highly detailed'
AVOID = 'boulders, large stones, masonry, gaps, veins, text, letters, watermark, signature, frame, border, face, figure, plants, wood, paper, bricks, smooth, blurry, bright light, colorful, low quality'
OUT = images.HD / 'journal'
TARGET = images.ROOT / 'renderer' / 'src'


def lifted(picture):
    return 255 * (np.asarray(picture, float).clip(0, 255) / 255) ** LIFT


def lowered(picture):
    return 255 * (np.asarray(picture, float).clip(0, 255) / 255) ** (1 / LIFT)


def picture(index):
    return images.original(BANK, index)[..., :3]


def kept(index):
    """Opacity of what stays: the parchment and the buttons."""
    p = picture(index).astype(int)
    # Yellow or bright. The stone is dark and grey.
    found = ((p[..., 0] - p[..., 2] > 22) & (p[..., 0] > 48)) | (p.min(-1) > 78)
    parts, count = label(binary_closing(np.pad(found, 8), np.ones((3, 3)), 2)[8:-8, 8:-8])
    keep = np.zeros(found.shape, bool)
    for part in range(1, count + 1):
        rows, columns = np.nonzero(parts == part)
        if len(rows) < 600 or p[parts == part].mean() < 85:       # bright spots of the stone
            continue
        if len(rows) > 100000:
            pieces, _ = label(binary_opening(binary_fill_holes(parts == part), np.ones((5, 5))))
            keep |= pieces == np.bincount(pieces.ravel())[1:].argmax() + 1
        else:       # a button is a rectangle, without the bright stone that touches it
            rows, columns = np.nonzero(binary_opening(binary_fill_holes(parts == part), np.ones((21, 21))))
            keep[max(rows.min() - 1, 0):rows.max() + 2, columns.min() - 1:columns.max() + 2] = True      # with its dark border
    return keep


def shade(index):
    """Brightness of the stone in the page, without its structure, and beyond the page as at its edge. Keeps the shadow of the parchment."""
    stone = ~binary_dilation(kept(index), iterations=3)
    p = np.pad(lifted(picture(index)).mean(-1), ((0, 0), (SIDE, SIDE)), 'edge')
    known = np.pad(stone, ((0, 0), (SIDE, SIDE)), 'edge').astype(float)
    out, todo = np.zeros(p.shape), np.ones(p.shape, bool)
    for sigma in (14, 28, 56, 112):
        weight = gaussian_filter(known, sigma, mode='nearest')
        now = todo & (weight > 0.15)
        out[now] = (gaussian_filter(p * known, sigma, mode='nearest') / np.maximum(weight, 1e-6))[now]
        todo &= ~now
    out[todo] = out[~todo].mean()
    return gaussian_filter(out, 6, mode='nearest')


def flat(picture):
    """Only the structure, without the large differences in brightness."""
    return picture - gaussian_filter(picture, (24, 24, 0), mode='nearest')


def cheapest(cost):
    """Way from top to bottom through the places with the lowest cost, as the column in every row."""
    total = cost.copy()
    for y in range(1, len(total)):
        before = np.pad(total[y - 1], 1, constant_values=np.inf)
        total[y] += np.minimum(np.minimum(before[:-2], before[1:-1]), before[2:])
    way = [int(total[-1].argmin())]
    for y in range(len(total) - 2, -1, -1):
        near = range(max(way[-1] - 1, 0), min(way[-1] + 2, total.shape[1]))
        way.append(min(near, key=lambda x: total[y, x]))
    return np.array(way[::-1])


def rough_stone(seed):
    """Pieces of the stone in the page that fit to each other (image quilting). Only where the model starts, it draws all of it anew."""
    left, top, right, bottom = SAMPLE
    sample = flat(lifted(picture(PAGE)[top:bottom, left:right]))
    sources = [sample, sample[:, ::-1]]
    rng = np.random.default_rng(seed)
    step = BLOCK - OVERLAP
    out = np.zeros((HEIGHT + BLOCK, WIDE + BLOCK, 3))
    for y in range(0, HEIGHT, step):
        for x in range(0, WIDE, step):
            there, known = out[y:y + BLOCK, x:x + BLOCK].copy(), np.zeros((BLOCK, BLOCK), bool)
            known[:, :OVERLAP if x else 0] = known[:OVERLAP if y else 0] = True
            tries = []
            for _ in range(150):
                source = sources[rng.integers(2)]
                at, across = rng.integers(0, source.shape[0] - BLOCK + 1), rng.integers(0, source.shape[1] - BLOCK + 1)
                piece = source[at:at + BLOCK, across:across + BLOCK]
                tries.append((((piece - there) ** 2)[known].sum(), rng.random(), piece))
            tries.sort(key=lambda t: t[:2])
            piece = tries[rng.integers(3)][2]
            cost, new = ((piece - there) ** 2).sum(-1), np.ones((BLOCK, BLOCK))
            if x:
                new *= np.arange(BLOCK) >= cheapest(cost[:, :OVERLAP])[:, None]
            if y:
                new *= np.arange(BLOCK)[:, None] >= cheapest(cost[:OVERLAP].T)
            new = np.where(known, gaussian_filter(new, 1), 1)[..., None]
            out[y:y + BLOCK, x:x + BLOCK] = there + (piece - there) * new
    return out[:HEIGHT, :WIDE]


def run(name, seed):
    nodes = {
        'model': ('CheckpointLoaderSimple', {'ckpt_name': CHECKPOINT}),
        'image': ('LoadImage', {'image': f'{name}.png'}),
        'encode': ('VAEEncode', {'pixels': ['image', 0], 'vae': ['model', 2]}),
        'wanted': ('CLIPTextEncode', {'text': WANTED, 'clip': ['model', 1]}),
        'avoid': ('CLIPTextEncode', {'text': AVOID, 'clip': ['model', 1]}),
        'sample': ('KSampler', {'model': ['model', 0], 'positive': ['wanted', 0], 'negative': ['avoid', 0], 'latent_image': ['encode', 0], 'seed': seed,
                                'steps': STEPS, 'cfg': GUIDANCE, 'sampler_name': 'dpmpp_2m', 'scheduler': 'karras', 'denoise': STRENGTH}),
        'decode': ('VAEDecode', {'samples': ['sample', 0], 'vae': ['model', 2]}),
        'save': ('SaveImage', {'images': ['decode', 0], 'filename_prefix': name})}
    prompt = {key: {'class_type': kind, 'inputs': inputs} for key, (kind, inputs) in nodes.items()}
    number = full_run.request('/prompt', json.dumps({'prompt': prompt}).encode(), {'Content-Type': 'application/json'})['prompt_id']
    end = time.time() + 600
    while time.time() < end:
        entry = full_run.request(f'/history/{number}').get(number)
        if entry and entry['status'].get('status_str') == 'error':
            raise RuntimeError(json.dumps(entry['status']['messages'])[-600:])
        if entry and entry['status'].get('completed'):
            image = entry['outputs']['save']['images'][0]
            file = full_run.output_folder() / image['subfolder'] / image['filename']
            with Image.open(file) as result:
                drawn = np.asarray(result.convert('RGB'))
            file.unlink()
            return drawn
        time.sleep(0.5)
    raise RuntimeError('ComfyUI did not finish')


def draft(seed):
    name = f'dd_journal_{seed}'
    # Colours of the model differ from piece to piece, those of the page are almost the same everywhere.
    left, top, right, bottom = SAMPLE
    tint = lifted(picture(PAGE)[top:bottom, left:right]).mean((0, 1))
    file = OUT / f'{name}.png'
    Image.fromarray((rough_stone(seed) + tint / tint.mean() * 95).clip(0, 255).round().astype(np.uint8)).save(file)
    full_run.upload(file, file.name)
    structure = flat(run(name, seed).astype(float))
    level = shade(PAGE)[..., None]
    # Darker stone has less contrast.
    return lowered(level * tint / tint.mean() + structure * np.clip(level / 95, 0.3, 1.2)).round().astype(np.uint8)


def opacity(index):
    return gaussian_filter(kept(index).astype(float), 0.6)


def as_shown(stone, index):
    p, keep = picture(index), opacity(index)[..., None]
    out = stone[-p.shape[0]:].astype(float)
    area = out[:, SIDE:SIDE + WIDTH]
    area += (p - area) * keep
    return out.round().astype(np.uint8)


def draw(seeds):
    for seed in seeds:
        stone = draft(seed)
        Image.fromarray(stone).save(OUT / f'drawn_{seed}.png')
        Image.fromarray(np.vstack([as_shown(stone, PAGE), as_shown(stone, BAR)])).save(OUT / f'shown_{seed}.png')
        print(f'draft {seed}', flush=True)


def fingerprint(index):
    """How journal.cpp recognises the picture: a sum over every eighth pixel in every eighth row, in the colours of the game."""
    p = picture(index)[::8, ::8].astype(int)
    total = 0xcbf29ce484222325
    for value in (p[..., 0] >> 3 << 11 | p[..., 1] >> 2 << 5 | p[..., 2] >> 3).ravel():
        total = (total ^ int(value)) * 0x100000001b3 % 2 ** 64
    return total


def finish(seed):
    # In the same way as all other pictures, so that it is as sharp as the page from the HD pack.
    source = OUT / 'stone_input.png'
    Image.open(OUT / f'drawn_{seed}.png').filter(ImageFilter.GaussianBlur(images.BLUR)).save(source)
    large = Image.fromarray(np.asarray(full_run.upscale_sheet(source))[..., :3]).resize((WIDE * LARGE, HEIGHT * LARGE), Image.Resampling.LANCZOS)
    # Nobody sees the stone below the parchment.
    left, top, right, bottom = 60, 45, 960, 645
    large.paste((0, 0, 0), tuple(LARGE * v for v in (SIDE + left, top, SIDE + right, bottom)))
    file = TARGET / 'journal-stone.jpg'
    large.save(file, quality=88, subsampling=0, optimize=True)
    print(f'{file.name}: {file.stat().st_size // 1024} KB')


def mask():
    masks = [np.round(opacity(index) * 255).astype(np.uint8) for index in PICTURES]
    whole = np.zeros((sum(len(m) for m in masks), WIDTH), np.uint8)
    row = 0
    for index, opaque in zip(PICTURES, masks):
        whole[row:row + len(opaque), :opaque.shape[1]] = opaque
        print(f'{{{index}, {opaque.shape[1]}, {len(opaque)}, {row}, {fingerprint(index):#x}}},')
        row += len(opaque)
        look = picture(index).astype(float)
        look[~kept(index)] = (90, 40, 160)
        Image.fromarray(look.astype(np.uint8)).save(OUT / f'mask_{index}.png')
    Image.fromarray(whole).save(TARGET / 'journal-masks.png', optimize=True)


def main():
    command, *rest = sys.argv[1:] or ['']
    OUT.mkdir(parents=True, exist_ok=True)
    if command == 'mask' and not rest:
        mask()
    elif command == 'draw' and len(rest) < 2:
        draw(range(1, 1 + (int(rest[0]) if rest else 4)))
    elif command == 'draft' and len(rest) == 1:
        draw([int(rest[0])])
    elif command == 'finish' and len(rest) == 1:
        finish(int(rest[0]))
    else:
        sys.exit(__doc__)


if __name__ == '__main__':
    main()
