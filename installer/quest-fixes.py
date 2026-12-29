"""Makes installer/src/quest-fixes.bin: what turns the quest logic of the GOG version into that of the patch from 2003 with the arrest of Dorian, and
quest-fixes-back.bin for the way back. quest-fixes-update.bin brings the logic of the setups 0.1.3 to 0.1.6, which had no arrest, to the present one.

uv run --no-project --python 3.12 --with bsdiff4 python installer/quest-fixes.py <story.000 of GOG> <story.000 of the patch>

The patch gets the version 2.7.70 in place of 2.0.26. It has to be higher than 2.7.68 of GOG and 2.7.69 of the setups before, then the game brings
older saved games up to it.
The files hold no game data that is unchanged: steps (add, new, seek), the differences and the new bytes, compressed by Windows (LZMS).
All numbers are 32 bit: size of the result, number of steps, length of the differences, length of the new bytes; then these three."""
import ctypes
import hashlib
import pathlib
import struct
import sys

import bsdiff4.core

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / 'scripts' / 'analysis'))
import read_story  # noqa: E402

OLD, BEFORE, NEW = b'2.0.26\0', b'2.7.69\0', b'2.7.70\0'
KEY = 0xAD      # of texts in the file


def hidden(text):
    return bytes(b ^ KEY for b in text)


def raised(story, version):
    assert story[58:65] == OLD and story.count(hidden(OLD)) == 1, 'not the story of patch 1.0.0.34'
    return story[:58] + version + story[65:].replace(hidden(OLD), hidden(version))


class Story(read_story.Story):
    """Remembers where the actions of each rule are."""
    def __init__(self, path):
        self.places = []
        super().__init__(path)

    def actions(self):
        start = self.at
        found = super().actions()
        self.places.append((start, self.at))
        return found

    def arrest(self):
        """Place of what happens when Dorian is arrested. The rules are read first and in the order of the nodes."""
        rules = [node for node in self.nodes.values() if node['kind'] == 7]
        found = [place for node, place in zip(rules, self.places) if self.condition(node['parent'], node['adaptor']) == ['DorianArrested(1)']]
        assert len(found) == 1, 'the rule for the arrest is not there once'
        return slice(*found[0])


def with_arrest(gog, patch):
    """The patch emptied this rule, so Dorian never came to prison and all that needs his arrest was missing. It gets the actions of GOG again."""
    (old, there), (new, here) = ((story.data, story.arrest()) for story in (Story(gog), Story(patch)))
    return new[:here.start] + old[there] + new[here.stop:]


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
    gog, patch = sys.argv[1:3]
    old, before, new = pathlib.Path(gog).read_bytes(), raised(pathlib.Path(patch).read_bytes(), BEFORE), raised(with_arrest(gog, patch), NEW)
    change(old, new, 'quest-fixes.bin')
    change(new, old, 'quest-fixes-back.bin')
    change(before, new, 'quest-fixes-update.bin')
    for name, story in ('GOG', old), ('setups 0.1.3 to 0.1.6', before), ('now', new):
        print('SHA-256', hashlib.sha256(story).hexdigest(), name)


main()
