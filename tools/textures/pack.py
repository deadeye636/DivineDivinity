"""Write the finished textures of the full run into packs for the renderer. CPU only, can run beside the full run.

pack.py build [pack ...]     write assets/hd/packs/<pack>.ddhd and <pack>.csv (colour differences to the original)
pack.py status               which packs exist and what is missing in them
pack.py stamp [pack ...]     accept existing packs as current, after a change of the fingerprint itself

`heroes` stands for the layers of all player figures, which are not part of a build without names.
Packs are skipped if neither their sheets nor the method changed: raise METHODS after a change that alters the textures. check_packs.py tests them. File format: docs/hd-pack-format.md."""
import csv
import ctypes
import hashlib
import json
import multiprocessing
import os
import struct
import sys
import time

import etcpak
import numpy as np
import texture2ddecoder
from scipy.ndimage import binary_dilation

import cut
import heroes
import images
import roofs
import scene
import world
from full_run import GROUPS, HD, SHEETS
from images import GAME, SCALE

PACKS = HD / 'packs'
ALL = ['floor', 'bank0', 'roofs', *(group for group in GROUPS if group.startswith('bank'))]
VERSION = 1
HEADER = struct.Struct('<4s7IQQQ8x')       # magic, version, kind, bank, scale, mips, entries, 0, table, meta, meta size
ENTRY = struct.Struct('<iiHHhhHHIQ8s')     # key, original size, position, texture size, bytes, offset, source hash
METHODS = {'bank0': 2}                     # version of the way a pack is made, 1 for all others
MIPS = 3                                   # 4x, 2x and 1x; at 1x every texel is one original pixel
WORKERS = 6


def kind_and_bank(pack):
    if pack in heroes.NAMES:
        return cut.HEROES, heroes.NAMES.index(pack)
    return {'floor': (cut.FLOOR, world.FLOOR_BANK), 'roofs': (cut.ROOFS, cut.ROOF_BANK)}.get(pack) \
        or (cut.SPRITES, int(pack[4:]))


def halve(picture):
    """Half size. Colours count by their opacity, so hidden pixels do not bleed into the outline."""
    h, w = picture.shape[0] // 2, picture.shape[1] // 2
    blocks = picture.reshape(h, 2, w, 2, 4).astype(np.float32)
    alpha = blocks[..., 3:]
    opacity = alpha.sum((1, 3))
    colour = np.where(opacity > 0, (blocks[..., :3] * alpha).sum((1, 3)) / np.maximum(opacity, 1),
                      blocks[..., :3].mean((1, 3)))
    return np.round(np.dstack([colour, opacity / 4])).astype(np.uint8)


def bc7(picture):
    """BC7 blocks of a picture. Blocks away from anything visible are not worth the time and become plain zero."""
    rows, columns = picture.shape[0] // 4, picture.shape[1] // 4
    blocks = picture.reshape(rows, 4, columns, 4, 4).swapaxes(1, 2)
    # Blocks beside visible ones keep their colour: filtering mixes it into the outline.
    used = binary_dilation(blocks[..., 3].any((2, 3)), np.ones((3, 3)))
    chosen = np.concatenate([np.zeros((1, 4, 4, 4), np.uint8), blocks[used]])
    settings = etcpak.BC7CompressBlockParams()
    settings.m_max_partitions = 0       # five times as fast, adds less than 0.1 of 255 to the mean error
    data = etcpak.compress_bc7(chosen.swapaxes(0, 1).tobytes(), 4 * len(chosen), 4, settings)
    packed = np.frombuffer(data, np.uint8).reshape(-1, 16)
    out = np.empty((rows, columns, 16), np.uint8)
    out[:] = packed[0]
    out[used] = packed[1:]
    return out.tobytes()


def compress(picture):
    """BC7 blocks of all mip levels, largest first. Levels are padded to whole blocks by repeating the edge."""
    out = []
    for level in range(MIPS):
        if level:
            picture = halve(picture)
        h, w = picture.shape[:2]
        padded = np.pad(picture, ((0, -h % 4), (0, -w % 4), (0, 0)), mode='edge')
        out.append(bc7(padded))
    return b''.join(out)


def level_sizes(width, height):
    """(width, height, bytes) of each mip level."""
    return [(w, h, -(-w // 4) * -(-h // 4) * 16) for w, h in ((width >> n, height >> n) for n in range(MIPS))]


def work(task):
    function, arguments = task
    return [(c.key, c.size, c.left, c.top, c.picture.shape[1::-1], compress(c.picture) if c.picture.size else b'',
             c.source, c.error, c.worst) for c in function(*arguments)]


def low_priority():
    if sys.platform == 'win32':
        kernel = ctypes.windll.kernel32
        kernel.GetCurrentProcess.restype = ctypes.c_void_p
        kernel.SetPriorityClass(ctypes.c_void_p(kernel.GetCurrentProcess()), 0x4000)


def groups_of(pack):
    return ['objects', 'slanted'] if pack == 'bank0' else [pack]


def sheet_files(pack):
    # Not the .part files of a run that is under way: they vanish at any moment.
    return [path for group in groups_of(pack)
            for path in sorted(p for p in (SHEETS / group).glob('?????.*') if p.suffix in ('.json', '.png'))]


def fingerprint(pack):
    """Changes with every new sheet, with the settings and with the method."""
    out = hashlib.blake2b(digest_size=16)
    out.update(repr((METHODS.get(pack, 1), VERSION, SCALE, MIPS, images.MODELS, images.BLUR, images.MARGIN, images.MASK_BLUR,
                     images.MASK_CONTRAST, images.STRAIGHT_CUT, scene.BLEND, cut.ROOF_BORDER, cut.FLOOR_OFFSET)).encode())
    for path in sheet_files(pack):
        info = path.stat()
        out.update(f'{path.parent.name}/{path.name} {info.st_size} {info.st_mtime_ns}'.encode())
    return out.hexdigest()


def expected(pack):
    """All keys a complete pack has, including images the full run cannot read yet (flags 9 in bank 7)."""
    if pack == 'floor':
        return {(base[1], overlay[1] if overlay else -1) for base, overlay in cut.floor_places()[1]
                if base and base[1] != world.VOID}
    if pack == 'roofs':
        return {(number, tile) for number, offset in enumerate(roofs.directory(GAME))
                for tile in range(len(roofs.read(GAME, offset)[1]))}
    return {(index, 0) for index in range(len(images.bank(pack if pack in heroes.NAMES else int(pack[4:])).entries))}


def current(pack):
    """The pack as a reader, or None if it does not exist or was made from other sheets or with another method."""
    try:
        found = Pack(PACKS / f'{pack}.ddhd')
    except (FileNotFoundError, ValueError):
        return None
    return found if found.meta['fingerprint'] == fingerprint(pack) else None


def build(pack, pool):
    target = PACKS / f'{pack}.ddhd'
    if current(pack):
        print(f'{pack}: up to date')
        return
    if not sheet_files(pack):       # a pack from another computer must not be replaced by an empty one
        print(f'{pack}: no sheets here, nothing built')
        return
    mark = fingerprint(pack)     # before reading: a sheet that arrives meanwhile leads to a new build
    started, entries, rows = time.time(), [], []
    part = target.with_suffix('.part')
    kind, number = kind_and_bank(pack)
    with open(part, 'wb') as f:
        f.write(bytes(HEADER.size))
        for results in pool.imap_unordered(work, cut.tasks(pack)):
            for key, size, left, top, texture, data, source, error, worst in results:
                entries.append(ENTRY.pack(*key, *size, left, top, *texture, len(data), f.tell() if data else 0, source))
                rows.append((*key, *size, f'{error:.2f}', f'{worst:.2f}'))
                f.write(data)
        entries.sort(key=lambda e: struct.unpack_from('<ii', e))
        missing = sorted(expected(pack) - {struct.unpack_from('<ii', e) for e in entries})
        meta = {'pack': pack, 'fingerprint': mark, 'models': images.MODELS, 'blur': images.BLUR,
                'mask_blur': images.MASK_BLUR, 'mask_contrast': images.MASK_CONTRAST, 'missing': missing}
        encoded = json.dumps(meta).encode()
        table = f.tell()
        f.write(b''.join(entries))
        f.write(encoded)
        f.seek(0)
        f.write(HEADER.pack(b'DDHD', VERSION, kind, number, SCALE, MIPS, len(entries), 0, table,
                            table + len(entries) * ENTRY.size, len(encoded)))
    os.replace(part, target)
    with open(target.with_suffix('.csv'), 'w', newline='') as f:
        writer = csv.writer(f, delimiter=';')
        writer.writerow(('key', 'key2', 'width', 'height', 'error', 'worst'))
        writer.writerows(sorted(rows))
    print(f'{pack}: {len(entries)} textures, {len(missing)} missing, {target.stat().st_size / 1e6:.0f} MB, '
          f'{time.time() - started:.0f} s', flush=True)


class Pack:
    """Reads a pack the way the renderer will."""

    def __init__(self, path):
        self.path = path
        with open(path, 'rb') as f:
            magic, version, self.kind, self.bank, self.scale, self.mips, count, _, table, meta, size = \
                HEADER.unpack(f.read(HEADER.size))
            if (magic, version) != (b'DDHD', VERSION):
                raise ValueError(f'{path}: not a pack of version {VERSION}')
            self.table = table      # the textures lie between header and table
            f.seek(table)
            data = f.read(count * ENTRY.size)
            f.seek(meta)
            self.meta = json.loads(f.read(size))
        self.count, self.entries = count, {e[:2]: e[2:] for e in ENTRY.iter_unpack(data)}

    def level(self, key, level=0):
        """RGBA of one mip level."""
        *_, width, height, size, offset, _ = self.entries[key]
        levels = level_sizes(width, height)
        w, h, count = levels[level]
        with open(self.path, 'rb') as f:
            f.seek(offset + sum(n for _, _, n in levels[:level]))
            data = f.read(count)
        pw, ph = -(-w // 4) * 4, -(-h // 4) * 4
        # The decoder returns blue first.
        return np.frombuffer(texture2ddecoder.decode_bc7(data, pw, ph), np.uint8).reshape(ph, pw, 4)[:h, :w, [2, 1, 0, 3]]

    def image(self, key):
        """The whole picture at full size, with the transparent borders that were cut off."""
        width, height, left, top, w, h, *_ = self.entries[key]
        out = np.zeros((height * self.scale, width * self.scale, 4), np.uint8)
        if w:
            picture = self.level(key)
            y, x = max(-top, 0) * self.scale, max(-left, 0) * self.scale
            top, left = max(top, 0) * self.scale, max(left, 0) * self.scale
            picture = picture[y:y + out.shape[0] - top, x:x + out.shape[1] - left]
            out[top:top + picture.shape[0], left:left + picture.shape[1]] = picture
        return out

    def floor_detail(self, pair):
        """Additions for scene.render_floor, None if there are none."""
        base, overlay = pair
        key = (base[1] if base else -1, overlay[1] if overlay else -1)
        if key not in self.entries:
            return None
        return self.level(key)[..., :3].astype(np.float32) - cut.FLOOR_OFFSET


def stamp(packs):
    """Write the present fingerprint into packs that are newer than all of their sheets. The textures stay as they are."""
    for pack in packs:
        path, files = PACKS / f'{pack}.ddhd', sheet_files(pack)
        if not path.exists() or not files:
            print(f'{pack}: no pack or no sheets')
        elif current(pack):
            print(f'{pack}: up to date')
        elif (written := path.stat()).st_mtime_ns < max(file.stat().st_mtime_ns for file in files):
            print(f'{pack}: older than its sheets, has to be built')
        else:
            found = Pack(path)
            mark = fingerprint(pack)
            assert len(mark) == len(found.meta['fingerprint'])      # so everything keeps its place
            encoded = json.dumps({**found.meta, 'fingerprint': mark}).encode()
            with open(path, 'r+b') as f:
                *_, meta, size = HEADER.unpack(f.read(HEADER.size))
                assert len(encoded) == size, pack
                f.seek(meta)
                f.write(encoded)
            os.utime(path, ns=(written.st_atime_ns, written.st_mtime_ns))
            print(f'{pack}: stamped')


def status(packs):
    for pack in packs:
        path = PACKS / f'{pack}.ddhd'
        if not path.exists():
            print(f'{pack:7} not built')
        elif not sheet_files(pack):
            print(f'{pack:7} made on another computer, no sheets here')
        elif not (found := current(pack)):
            print(f'{pack:7} outdated')
        else:
            print(f"{pack:7} current, {len(found.entries)} textures, {len(found.meta['missing'])} missing, "
                  f'{path.stat().st_size / 1e6:.0f} MB')


def main():
    command, chosen = sys.argv[1] if len(sys.argv) > 1 else '', heroes.expand(sys.argv[2:] or ALL)
    unknown = set(chosen) - set(ALL) - set(heroes.NAMES)
    if unknown or command not in ('build', 'status', 'stamp'):
        sys.exit(f"unknown pack: {', '.join(unknown)}" if unknown else __doc__)
    if command == 'build':
        PACKS.mkdir(parents=True, exist_ok=True)
        with multiprocessing.Pool(WORKERS, low_priority) as pool:
            for pack in chosen:
                build(pack, pool)
    elif command == 'stamp':
        stamp(chosen)
    else:
        status(chosen)


if __name__ == '__main__':
    main()
