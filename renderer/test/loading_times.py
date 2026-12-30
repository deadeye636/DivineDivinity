"""How long the test game takes to start, to load a saved game and to change the map, and what its main thread does meanwhile.

loading_times.py run <out.json> [--cold] [--place <text>]    needs build.ps1 -TestInput -Cheats in a window of 1440x810
loading_times.py show <run.json> ...                         needs pefile, for example with: uv run --no-project --with pefile python ...

"run" starts the game with drive_game.py, loads the first saved game of the list, and teleports to the first place found with --place (default "fd_iona", on another map; _ stands for a space).
About 150 times per second it holds the main thread for well under a millisecond and notes where it is and what lies on its stack. It only reads.
--cold first throws the files of the game and the HD packs out of the cache of Windows.
"show" adds the samples up. The addresses hold for div.exe 1.0.0.62. The computer has to be idle: the share of time it was busy is printed as well."""
import argparse
import bisect
import collections
import ctypes as c
import ctypes.wintypes as w
import json
import pathlib
import re
import struct
import subprocess
import sys
import threading
import time

ROOT = pathlib.Path(__file__).resolve().parents[2]
TIMER, LOADING_PICTURE = 0x658c44, 0x6ddcec     # ticks of the game; not 0 while the loading screen shows
FILE_CALLS = ('NtReadFile', 'NtCreateFile', 'NtOpenFile', 'NtClose', 'NtQueryInformationFile', 'NtSetInformationFile', 'NtQueryDirectoryFile', 'NtQueryDirectoryFileEx',
              'NtQueryAttributesFile', 'NtQueryFullAttributesFile')


class ThreadEntry(c.Structure):
    _fields_ = [(name, w.DWORD) for name in ('size', 'usage', 'thread', 'process', 'base', 'delta', 'flags')]


class ModuleInfo(c.Structure):
    _fields_ = [('base', c.c_void_p), ('size', w.DWORD), ('entry', c.c_void_p)]


def busy_times(kernel):
    times = [c.c_ulonglong() for _ in range(3)]     # idle, kernel with idle, user
    kernel.GetSystemTimes(*[c.byref(t) for t in times])
    return times[0].value, times[1].value + times[2].value


def run(out, cold, place):
    sys.argv = ['drive_game.py', 'wait', '0']
    sys.path.insert(0, str(ROOT / 'renderer/test'))
    import drive_game as game
    kernel, info = c.WinDLL('kernel32'), c.WinDLL('psapi')
    for function in (kernel.CreateFileW, kernel.OpenThread, kernel.CreateToolhelp32Snapshot):
        function.restype = c.c_void_p
    if cold:
        for folder in (game.WORK, ROOT / 'assets/hd/packs'):
            for file in folder.rglob('*'):
                # Opening a file without buffering drops its pages.
                handle = kernel.CreateFileW(str(file), 0x80000000, 7, None, 3, 0x20000000, None) if file.is_file() else None
                if handle and handle != c.c_void_p(-1).value:
                    kernel.CloseHandle(c.c_void_p(handle))
    (game.WORK / 'sinfo.000').write_bytes(bytes([1, 0, 0, 0, 2, 0, 0, 0]))      # as in drive_game.start
    game.LOG.unlink(missing_ok=True)
    before, start = busy_times(kernel), time.perf_counter()
    process = subprocess.Popen([str(game.WORK / 'div.exe')], cwd=game.WORK)
    game.PID.write_text(str(process.pid))
    handle = c.c_void_p(int(process._handle))
    snapshot, entry, main = c.c_void_p(kernel.CreateToolhelp32Snapshot(4, 0)), ThreadEntry(), None
    entry.size = c.sizeof(entry)
    more = kernel.Thread32First(snapshot, c.byref(entry))
    while more and main is None:
        if entry.process == process.pid:
            main = c.c_void_p(kernel.OpenThread(0x4A, False, entry.thread))     # suspend, context, query
        more = kernel.Thread32Next(snapshot, c.byref(entry))
    rows, marks, done = [], [], threading.Event()

    def read(address, size):
        data, got = c.create_string_buffer(size), c.c_size_t()
        kernel.ReadProcessMemory(handle, c.c_void_p(address), data, size, c.byref(got))
        return data.raw[:got.value]

    def number(address):
        data = read(address, 4)
        return struct.unpack('<i', data)[0] if len(data) == 4 else 0

    def sample():
        context, io, times = c.create_string_buffer(716), (c.c_ulonglong * 6)(), [c.c_ulonglong() for _ in range(4)]
        while not done.is_set():
            moment = time.perf_counter() - start
            struct.pack_into('<I', context, 0, 0x10001)
            kernel.Wow64SuspendThread(main)
            stack, at = b'', 0
            if kernel.Wow64GetThreadContext(main, context):
                at = struct.unpack_from('<I', context, 184)[0]
                stack = read(struct.unpack_from('<I', context, 196)[0], 3000)
            kernel.ResumeThread(main)
            kernel.GetProcessIoCounters(handle, io)
            kernel.GetThreadTimes(main, *[c.byref(t) for t in times])
            words = [x for x in struct.unpack(f'<{len(stack) // 4}I', stack[:len(stack) // 4 * 4]) if 0x401000 <= x < 0x606000 or 0x10000000 <= x < 0x7f000000][:60]
            timer = number(TIMER)
            rows.append((round(moment, 4), at, words, io[3], (times[2].value + times[3].value) / 1e7, int(number(LOADING_PICTURE) != 0), number(timer) if timer else -1))
            time.sleep(0.004)

    def until(condition, limit):
        end = time.time() + limit
        while time.time() < end and not condition():
            time.sleep(0.01)

    sampler = threading.Thread(target=sample)
    sampler.start()
    until(game.window, 30)
    game.activate()
    until(lambda: rows[-1][5] == 0 and rows[-1][6] >= 0, 60)
    time.sleep(1.2)
    for x, y in ((720, 460), (520, 236), (866, 566)):       # load, the first entry, the button
        game.click(x, y)
        time.sleep(1 if y != 566 else 0)
    until(lambda: rows[-1][5] == 1, 10)
    until(lambda: rows[-1][5] == 0, 60)
    time.sleep(2.5)
    game.COMMANDS['cheats']()
    time.sleep(1)
    game.click(1149, 555)       # Teleport ...
    time.sleep(1)
    game.write(place)
    time.sleep(1)
    marks.append(('teleport', time.perf_counter() - start))
    game.click(1220, 158)
    time.sleep(6)
    after = busy_times(kernel)
    handles, need, modules = (w.HMODULE * 300)(), w.DWORD(), []
    info.EnumProcessModulesEx(handle, handles, c.sizeof(handles), c.byref(need), 1)
    for module in handles[:need.value // c.sizeof(w.HMODULE)]:
        name, about = c.create_unicode_buffer(300), ModuleInfo()
        info.GetModuleFileNameExW(handle, c.c_void_p(module), name, 300)
        info.GetModuleInformation(handle, c.c_void_p(module), c.byref(about), c.sizeof(about))
        modules.append((about.base, about.size, name.value.split('\\')[-1].lower()))
    done.set()
    sampler.join()
    game.stop()
    busy = 100 * (1 - (after[0] - before[0]) / (after[1] - before[1]))
    pathlib.Path(out).write_text(json.dumps({'marks': marks, 'modules': modules, 'rows': rows, 'busy': busy}))
    print(len(rows), 'samples')


def show(files):
    import pefile
    exports = sorted((e.address, e.name.decode()) for e in pefile.PE(r'C:\Windows\SysWOW64\ntdll.dll').DIRECTORY_ENTRY_EXPORT.symbols if e.name and e.name.startswith((b'Nt', b'Rtl')))
    starts = [e[0] for e in exports]
    for file in files:
        run_data = json.loads(pathlib.Path(file).read_text())
        rows = run_data['rows']

        def module(address):
            return next(((name, address - base) for base, size, name in run_data['modules'] if base <= address < base + size), ('', 0))

        def kind(row):
            name, offset = module(row[1])
            call = exports[bisect.bisect(starts, offset) - 1][1] if name == 'ntdll.dll' else ''
            on_stack = [module(x)[0] for x in row[2]]
            first = next((x for x in on_stack if x in ('slash4.dll', 'div.exe')), '')
            if name == 'd3dcompiler_47.dll':
                return 'renderer: shaders'
            if name == 'osirisdll.dll' or 'osirisdll.dll' in on_stack[:12]:
                return 'game: story'
            owner = 'renderer' if name == 'slash4.dll' or first == 'slash4.dll' else 'game'
            if call in FILE_CALLS:
                return owner + ': files'
            return owner + (': waits' if call.startswith('NtWait') or call == 'NtDelayExecution' else ': calculates')

        menu = next(r[0] for r in rows if r[5] == 0 and r[6] >= 0)
        load = next(r[0] for r in rows if r[0] > menu and r[5] == 1)
        world = next(r[0] for r in rows if r[0] > load and r[5] == 0)
        longest, last = (0, 0, 0), None
        for r in rows:      # the longest stop of the ticks after the click
            if r[0] < run_data['marks'][0][1]:
                continue
            if last is None or r[6] != last[6]:
                if last and r[0] - last[0] > longest[0]:
                    longest = (r[0] - last[0], last[0], r[0])
                last = r
        print(f"{pathlib.Path(file).name}: computer {run_data['busy']:.0f} % busy")
        for name, begin, end in (('start', 0, menu), ('load', load, world), ('map', longest[1], longest[2])):
            part, shares = [r for r in rows if begin <= r[0] <= end], collections.Counter()
            for one, following in zip(part, part[1:]):
                shares[kind(one)] += following[0] - one[0]
            print(f'  {name:5} {end - begin:5.2f} s, {(part[-1][3] - part[0][3]) / 1e6:4.0f} MB read;', ', '.join(f'{k} {v:.2f}' for k, v in shares.most_common()))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest='command', required=True)
    one = commands.add_parser('run')
    one.add_argument('out')
    one.add_argument('--cold', action='store_true')
    one.add_argument('--place', default='fd_iona')
    commands.add_parser('show').add_argument('files', nargs='+')
    arguments = parser.parse_args()
    if arguments.command == 'run':
        run(arguments.out, arguments.cold, arguments.place)
    else:
        show(arguments.files)
