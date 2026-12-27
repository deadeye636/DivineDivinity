"""Draws what lies behind the logo in the picture of the main menu (CPacked.12/1338). Needs ComfyUI for draw and finish.

menu.py mask             shows which pixels count as logo, in assets/hd/menu/mask.png
menu.py draw [count]     several drafts to choose from, in assets/hd/menu
menu.py draft <seed>     one of them
menu.py finish <seed>    enlarges the chosen draft and writes renderer/src/menu-behind-logo.jpg and menu-logo-masks.png

On wide screens the renderer enlarges the picture until it fills the screen, but the logo keeps its size. The place it leaves needs a background.
The result holds only what the model has drawn. Its soft border resembles the original, because there it has to fit. Logo and scene always come from the game of the player, see renderer/README.md."""
import json
import sys
import time

import numpy as np
from PIL import Image, ImageFilter
from scipy.ndimage import binary_closing, binary_dilation, binary_fill_holes, gaussian_filter, label

import full_run
import images

BANK, INDEX = 12, 1338
BOX = (200, 0, 840, 352)            # left, top, right, bottom: the logo with some room, in pixels of the picture. The same in main_menu.cpp
CANVAS = (136, 0, 904, 448)         # what the model sees
GRIP = (495, 38, 512, 98)            # handle of the sword, as dark as the forest
HALO = 5                            # soft shadow around the letters that belongs to the logo
BEHIND = 14                         # so far beyond the logo the background is drawn anew, wider than the halo
OWN = 0.3                           # opacity from which the drawn background goes into the file
FREEDOM = 0.55                      # of the model where the original shows between the letters; it has to fit, but trunks shall go on
CHECKPOINT = 'DreamShaper8_pruned.safetensors'
STEPS, STRENGTH, GUIDANCE = 32, 0.9, 5.5
WANTED = 'dark fantasy forest at night, slanted old tree trunk on a rock, tree trunks, conifer trees in violet blue mist, large dark rock with roots, forest path, dim, muted colors, painted game background'
AVOID = 'text, letters, logo, sword, red, gold, watermark, signature, frame, people, animals, building, bright, white light, sunbeams, sun, moon, lamp, glowing, saturated, blurry, low quality'
OUT = images.HD / 'menu'
TARGET = images.ROOT / 'renderer' / 'src'


def picture():
    return images.original(BANK, INDEX)[..., :3]


def logo():
    """The letters, the sword and the red flames, without their shadow."""
    p = picture().astype(int)
    r, g, b = p[..., 0], p[..., 1], p[..., 2]
    gold = (r > 95) & (r - b > 22) & (r >= g)
    red = (r > 48) & (r > 1.7 * g) & (r > 1.6 * b)
    shine = p.min(-1) > 150                         # highlights and the trade mark sign
    found = gold | red | shine
    inside = np.zeros_like(found)
    inside[8:334, 224:808] = True
    found = binary_closing(found & inside, iterations=3)
    parts, count = label(found, np.ones((3, 3)))
    sizes = np.bincount(parts.ravel())
    found = np.isin(parts, [i for i in range(1, count + 1) if sizes[i] >= 40])
    found[GRIP[1]:GRIP[3], GRIP[0]:GRIP[2]] = True
    # Cracks are part of a letter, but the scene shows through its opening.
    holes, count = label(binary_fill_holes(found) & ~found)
    sizes = np.bincount(holes.ravel())
    return found | np.isin(holes, [i for i in range(1, count + 1) if sizes[i] < 90])


def masks():
    """Opacity of the logo, and of the background drawn anew, for the whole picture."""
    core = logo()
    disk = np.hypot(*np.mgrid[-1:2, -1:2]) < 1.2
    of_logo = gaussian_filter(binary_dilation(core, disk, HALO - 2).astype(float), 1.6)
    # One area without islands between the letters.
    area = np.pad(binary_dilation(core, disk, BEHIND), 40)
    area = binary_fill_holes(binary_closing(area, disk, 22))[40:-40, 40:-40]
    behind = np.clip(gaussian_filter(area.astype(float), 5) * 1.5 - 0.25, 0, 1)
    return np.clip(of_logo, 0, 1), behind


def freedom():
    """How much the model may change: everything behind the logo, less between the letters, nothing outside."""
    of_logo, behind = masks()
    close = np.clip(gaussian_filter(binary_dilation(of_logo > 0.02, iterations=2).astype(float), 3) * 1.4, 0, 1)
    return np.clip(FREEDOM + (1 - FREEDOM) * close, 0, 1) * behind


def cut(array, box):
    left, top, right, bottom = box
    return array[top:bottom, left:right]


def filled(hidden):
    """The picture with the hidden pixels taken from around them, coarse ones first."""
    out = picture().astype(float)
    known = (~hidden).astype(float)
    todo = hidden.copy()
    for sigma in (3, 6, 12, 24, 48):
        weight = gaussian_filter(known, sigma)
        smooth = np.dstack([gaussian_filter(out[..., c] * known, sigma) for c in range(3)]) / np.maximum(weight, 1e-6)[..., None]
        now = todo & (weight > 0.12)
        out[now] = smooth[now]
        todo &= ~now
    return out.clip(0, 255).round().astype(np.uint8)


def draft(seed):
    hidden = binary_dilation(masks()[0] > 0.02, iterations=2)
    for kind, content in (('input', filled(hidden)), ('mask', np.dstack([np.round(freedom() * 255).astype(np.uint8)] * 3))):
        file = OUT / f'dd_menu_{kind}.png'
        Image.fromarray(np.ascontiguousarray(cut(content, CANVAS))).save(file)
        full_run.upload(file, file.name)
    nodes = {
        'model': ('CheckpointLoaderSimple', {'ckpt_name': CHECKPOINT}),
        'gradual': ('DifferentialDiffusion', {'model': ['model', 0]}),
        'image': ('LoadImage', {'image': 'dd_menu_input.png'}),
        'mask': ('LoadImageMask', {'image': 'dd_menu_mask.png', 'channel': 'red'}),
        'encode': ('VAEEncode', {'pixels': ['image', 0], 'vae': ['model', 2]}),
        'latent': ('SetLatentNoiseMask', {'samples': ['encode', 0], 'mask': ['mask', 0]}),
        'wanted': ('CLIPTextEncode', {'text': WANTED, 'clip': ['model', 1]}),
        'avoid': ('CLIPTextEncode', {'text': AVOID, 'clip': ['model', 1]}),
        'sample': ('KSampler', {'model': ['gradual', 0], 'positive': ['wanted', 0], 'negative': ['avoid', 0], 'latent_image': ['latent', 0], 'seed': seed,
                                'steps': STEPS, 'cfg': GUIDANCE, 'sampler_name': 'dpmpp_2m', 'scheduler': 'karras', 'denoise': STRENGTH}),
        'decode': ('VAEDecode', {'samples': ['sample', 0], 'vae': ['model', 2]}),
        'save': ('SaveImage', {'images': ['decode', 0], 'filename_prefix': f'dd_menu_{seed}'})}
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


def without_logo(drawn):
    """The whole picture with the draft in place of the logo."""
    whole = picture().astype(float)
    weight = cut(masks()[1], CANVAS)[..., None]
    area = cut(whole, CANVAS)
    area += (drawn - area) * weight
    return whole.round().astype(np.uint8)


def as_shown(scene, width=1366, height=768):
    """What the renderer makes of it at 16:9, for a look at the drafts."""
    factor = width / scene.shape[1]
    large = np.asarray(Image.fromarray(scene).resize((width, round(scene.shape[0] * factor)), Image.Resampling.BICUBIC))[:height].astype(float)
    left = (width - scene.shape[1]) // 2
    area = large[:, left:left + scene.shape[1]]
    area += (picture() - area) * masks()[0][..., None]
    return Image.fromarray(large.round().astype(np.uint8))


def draw(seeds):
    for seed in seeds:
        drawn = draft(seed)
        Image.fromarray(drawn).save(OUT / f'drawn_{seed}.png')
        scene = without_logo(drawn)
        Image.fromarray(scene).save(OUT / f'scene_{seed}.png')
        as_shown(scene).save(OUT / f'shown_{seed}.png')
        print(f'draft {seed}', flush=True)


def finish(seed):
    # In the same way as all other pictures, so that it is as sharp as its surroundings from the HD pack.
    source = OUT / 'scene_input.png'
    Image.open(OUT / f'drawn_{seed}.png').filter(ImageFilter.GaussianBlur(images.BLUR)).save(source)
    large = np.asarray(full_run.upscale_sheet(source)).astype(float)
    left, top = ((BOX[i] - CANVAS[i]) * images.SCALE for i in (0, 1))
    width, height = ((BOX[i + 2] - BOX[i]) * images.SCALE for i in (0, 1))
    large = large[top:top + height, left:left + width]
    of_logo, behind = (cut(mask, BOX) for mask in masks())
    # Farther away from the logo the model has hardly changed the original. That part stays out, smeared colours take its place.
    used = np.asarray(Image.fromarray(((behind > OWN) * 255).astype(np.uint8)).resize((width, height), Image.Resampling.NEAREST)) > 0
    near = gaussian_filter(used.astype(float), 12)
    around = np.dstack([gaussian_filter(large[..., c] * used, 12) for c in range(3)]) / np.maximum(near, 1e-3)[..., None]
    large[~used] = around[~used]
    file = TARGET / 'menu-behind-logo.jpg'
    Image.fromarray(large.clip(0, 255).round().astype(np.uint8)).save(file, quality=90, subsampling=0, optimize=True)
    both = np.dstack([of_logo, behind, np.zeros_like(behind)])
    Image.fromarray(np.round(both * 255).astype(np.uint8)).save(TARGET / 'menu-logo-masks.png', optimize=True)
    for name in (file.name, 'menu-logo-masks.png'):
        print(f'{name}: {(TARGET / name).stat().st_size // 1024} KB')


def main():
    command, *rest = sys.argv[1:] or ['']
    OUT.mkdir(parents=True, exist_ok=True)
    if command == 'mask' and not rest:
        of_logo, behind = masks()
        Image.fromarray(np.round(picture() * of_logo[..., None] + np.array([60, 90, 160]) * (behind - of_logo).clip(0, 1)[..., None]).clip(0, 255).astype(np.uint8)).save(OUT / 'mask.png')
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
