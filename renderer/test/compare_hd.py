"""Colour difference between two pictures of the same view, with HD and without. Needs numpy and Pillow.

compare_hd.py <original.png> <hd.png>

Take both with drive_game.py shot and switch HD in the settings window in between, without moving the cursor. Compared are
blocks of 8 x 8 output pixels, so that added detail does not count; the interface in the lower part is left out."""
import sys

import numpy as np
from PIL import Image


def blocks(name):
    with Image.open(name) as image:
        small = image.convert('RGB').resize((image.width // 8, image.height // 8), Image.Resampling.BOX)
    return np.asarray(small, np.float64)[:small.height * 13 // 15]


if len(sys.argv) != 3:
    sys.exit(__doc__)
original, hd = blocks(sys.argv[1]), blocks(sys.argv[2])
difference = np.abs(original - hd).mean(2)
y, x = np.unravel_index(difference.argmax(), difference.shape)
print(f'mean {difference.mean():.2f}, brighter by {(hd - original).mean():.2f}, worst {difference.max():.1f} at {x * 8},{y * 8}')
dark = original.max(2) < 3
if dark.any():
    print(f'dark areas: original {original[dark].mean():.3f}, HD {hd[dark].mean():.3f}')
