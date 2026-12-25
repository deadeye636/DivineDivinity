"""Test finished packs: check_packs.py [pack ...]

Every entry: size, position, place in the file, and whether something is missing without being listed. A sample of
textures is cut again from the sheets and compared on all mip levels. That finds damage in the packs, not mistakes in
cut.py; for those look at the pictures (samples.py). Ends with an error if a pack fails."""
import itertools
import multiprocessing
import sys

import numpy as np

import cut
import heroes
import images
import scene
from images import SCALE
from pack import ALL, MIPS, WORKERS, current, expected, halve, level_sizes, low_priority

SAMPLES = 200
WORST = 12              # largest allowed mean difference of one texture, colour or opacity, of 255
MEAN = {cut.HEROES: 5}  # the same for the average of the sample, 4 for other kinds: the small, busy layers of the
                        # figures lose more on the smallest level


def structure(pack, found):
    """Problems of the table, one line each."""
    border = {cut.FLOOR: scene.BLEND, cut.ROOFS: cut.ROOF_BORDER}.get(found.kind, 0)
    ranges = []
    if found.count != len(found.entries):
        yield f'{found.count - len(found.entries)} duplicate keys'
    for key, (width, height, left, top, w, h, count, offset, _) in found.entries.items():
        if count != (sum(n for _, _, n in level_sizes(w, h)) if w else 0):
            yield f'{key}: {count} bytes do not fit {w}x{h}'
        if w % SCALE or h % SCALE:
            yield f'{key}: no whole original pixels'
        if left < -border or top < -border or left + w // SCALE > width + border or top + h // SCALE > height + border:
            yield f'{key}: reaches beyond the original'
        if found.kind == cut.FLOOR and not w == h == (scene.TILE + 2 * border) * SCALE:
            yield f'{key}: wrong floor size'
        if found.kind == cut.HEROES and (width, height) != tuple(images.bank(pack).entries[key[0]][4:6]):
            yield f'{key}: original has another size'
        if found.kind == cut.SPRITES and (width, height) != tuple(images.bank(found.bank).entries[key[0]][1:3]):
            yield f'{key}: original has another size'
        if count:
            ranges.append((offset, offset + count))
    ranges.sort()
    if ranges and (ranges[0][0] < 64 or ranges[-1][1] > found.table):
        yield 'textures outside of their part of the file'
    if any(a[1] > b[0] for a, b in zip(ranges, ranges[1:])):
        yield 'textures overlap'
    if expected(pack) - found.entries.keys() != {tuple(key) for key in found.meta['missing']}:
        yield 'list of missing images is wrong'


def compare(found, item):
    """Mean difference of colour and opacity on each mip level between a pack and a freshly cut texture."""
    picture, out = item.picture, []
    for level in range(MIPS):
        if level:
            picture = halve(picture)
        shown = picture[..., 3:] / 255
        off = np.abs(found.level(item.key, level).astype(np.float32) - picture)
        out.append(((off[..., :3] * shown).sum() / max(shown.sum() * 3, 1), off[..., 3].mean()))
    return out


def check(pack):
    """(sound, report)"""
    found = current(pack)
    if not found:
        return False, f'{pack}: missing, outdated or made on another computer, see pack.py status'
    problems, losses = list(structure(pack, found)), []
    todo = list(cut.tasks(pack))
    for function, arguments in todo[::-(-len(todo) // 8)]:
        for item in itertools.islice(function(*arguments), SAMPLES // 8):
            entry = found.entries.get(item.key)
            if entry is None:
                problems.append(f'{item.key}: not in the pack')
            elif entry[:6] != (*item.size, item.left, item.top, *item.picture.shape[1::-1]) or entry[-1] != item.source:
                problems.append(f'{item.key}: size, position or source differ')
            elif item.picture.size:
                loss = compare(found, item)
                losses.append(loss)
                if np.max(loss) > WORST:
                    problems.append(f'{item.key}: picture differs by {np.max(loss):.0f}')
    text = ''
    if losses:
        mean = np.mean(losses, 0)
        if mean.max() > MEAN.get(found.kind, 4):
            problems.append(f'sample differs by {mean.max():.1f}')
        text = f"; compression loss of {len(losses)}, large to small: colour {' / '.join(f'{v:.2f}' for v in mean[:, 0])}, " \
               f"opacity {' / '.join(f'{v:.2f}' for v in mean[:, 1])}, worst {np.max(losses):.1f}"
    state = f'{len(problems)} PROBLEMS' if problems else 'sound'
    lines = [f"{pack}: {state}, {len(found.entries)} textures, {len(found.meta['missing'])} missing{text}"]
    return not problems, '\n  '.join(lines + problems[:10])


def main():
    chosen = heroes.expand(sys.argv[1:] or ALL)
    if set(chosen) - set(ALL) - set(heroes.NAMES):
        sys.exit(__doc__)
    failed = False
    with multiprocessing.Pool(WORKERS, low_priority) as pool:
        for sound, report in pool.imap(check, chosen):
            print(report, flush=True)
            failed |= not sound
    sys.exit(failed)


if __name__ == '__main__':
    main()
