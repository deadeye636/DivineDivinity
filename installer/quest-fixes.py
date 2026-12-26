"""Makes installer/src/quest-fixes.bin: what turns the quest logic of the GOG version into that of the patch from 2003, and quest-fixes-back.bin for the way back.

uv run --no-project --python 3.12 --with bsdiff4 python installer/quest-fixes.py <story.000 of GOG> <story.000 of the patch>

The patch gets the version 2.7.69 in place of 2.0.26. It has to be higher than 2.7.68 of GOG, then the game brings older saved games up to it.
The files hold no game data that is unchanged: steps (add, new, seek), the differences and the new bytes, compressed by Windows (LZMS).
All numbers are 32 bit: size of the result, number of steps, length of the differences, length of the new bytes; then these three."""
import ctypes
import hashlib
import pathlib
import struct
import sys

import bsdiff4.core

OLD, NEW = b'2.0.26\0', b'2.7.69\0'
KEY = 0xAD      # of texts in the file


def hidden(text):
    return bytes(b ^ KEY for b in text)


def raised(story):
    assert story[58:65] == OLD and story.count(hidden(OLD)) == 1, 'not the story of patch 1.0.0.34'
    return story[:58] + NEW + story[65:].replace(hidden(OLD), hidden(NEW))


def compress(data):
    api, handle, size = ctypes.WinDLL('cabinet', use_last_error=True), ctypes.c_void_p(), ctypes.c_size_t()
    if not api.CreateCompressor(5, None, ctypes.byref(handle)):
        raise ctypes.WinError(ctypes.get_last_error())
    out = ctypes.create_string_buffer(len(data) + 65536)
    if not api.Compress(handle, data, ctypes.c_size_t(len(data)), out, ctypes.c_size_t(len(out)), ctypes.byref(size)):
        raise ctypes.WinError(ctypes.get_last_error())
    api.CloseCompressor(handle)
    return out.raw[:size.value]


def change(old, new, name):
    steps, difference, extra = bsdiff4.core.diff(old, new)
    # 64 bit each, the highest bit is the sign.
    flat = [-(n & (1 << 63) - 1) if n >> 63 else n for n in struct.unpack(f'<{len(steps) // 8}Q', steps)]
    assert sum(flat[::3]) == len(difference) and sum(flat[1::3]) == len(extra)
    data = struct.pack('<4I', len(new), len(flat) // 3, len(difference), len(extra)) + struct.pack(f'<{len(flat)}i', *flat) + difference + extra
    target = pathlib.Path(__file__).with_name('src') / name
    target.write_bytes(compress(data))
    print(f'{target.name}: {target.stat().st_size} bytes, {len(flat) // 3} steps, {len(extra)} new bytes')


def main():
    old, new = pathlib.Path(sys.argv[1]).read_bytes(), raised(pathlib.Path(sys.argv[2]).read_bytes())
    change(old, new, 'quest-fixes.bin')
    change(new, old, 'quest-fixes-back.bin')
    print('SHA-256 before', hashlib.sha256(old).hexdigest())
    print('SHA-256 after ', hashlib.sha256(new).hexdigest())


main()
