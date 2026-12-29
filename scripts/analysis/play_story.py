"""Runs a quest logic (story.000) without the game, with the rule engine of the game. For tests: send events, see what the rules ask the game to do.

    game = Play('game/work/main/startup/story.000')
    game.event('NpcKilled', 'NPC_Ragon')       -> ['InterfaceDisabled(ENGINE_GAME, 1)', ...]
    game.facts('Dead')                          -> {('NPC_Hero',), ...}, texts in quotes
    game.inventory['NPC_Hero', 'OBJECT_CLASS_Pile_of_gold'] = 5000

What the game would do is only imitated as far as needed: inventories, switches of conversations, counters and sums. Every other question is
answered with no. Walks, cameras, timers and conversations do not end by themselves, the test has to send their events.
Needs build/analysis/play_story.exe, see scripts/README.md."""
import collections
import functools
import pathlib
import subprocess
import tempfile

import read_story
import story_source

ROOT = pathlib.Path(__file__).resolve().parents[2]
DLL = ROOT / 'game/original/OsirisDLL.dll'
SUMS = {'IntegerSum': lambda a, b: a + b, 'IntegerSubtract': lambda a, b: a - b, 'IntegerProduct': lambda a, b: a * b,
        'IntegerDivide': lambda a, b: a // b if b else 0, 'IntegerMin': min, 'IntegerMax': max}


@functools.cache
def source(path):
    return story_source.Source(path)


class Play:
    def __init__(self, path):
        path = pathlib.Path(path).resolve()
        story = self.told = source(path)
        self.number = {name: mark | numbers[1] << 4 for name, mark, numbers in story.objects}
        self.number |= {'ENGINE_GAME': 12, 'FUNCTION_Math': 13}
        self.name = {number: name for name, number in self.number.items()}
        self.functions, self.of = {}, {}
        for name, types, kind, (group, _, number, _), _ in story.declared:
            if kind in (1, 2, 3):
                handle = group | 16 * ((kind == 1) | number << 16)
                self.functions[handle] = name, types
                self.of[name, len(types)] = handle, types
        self.inventory, self.counters, self.log = collections.Counter(), collections.Counter(), []
        self.folder = tempfile.TemporaryDirectory()     # of its own: a merge writes files with fixed names
        self.game = subprocess.Popen([ROOT / 'build/analysis/play_story.exe', DLL, path], stdin=subprocess.PIPE, stdout=subprocess.PIPE, cwd=self.folder.name)
        self.errors = []
        self.answer()

    # --- what the game answers
    def ask(self, name, values):
        if name in SUMS:
            return SUMS[name](values[1], values[2])
        if name in ('ObjectInInventory', 'AmountInInventory'):
            return self.inventory[values[0], values[1]]
        if name == 'GetCounter':
            return self.counters[values[1]]
        return None

    def act(self, name, values):
        if name in ('PutInInventory', 'RemoveFromInventory'):
            self.inventory[values[0], values[1]] += values[2] if name[0] == 'P' else -values[2]
        elif name in ('PutObjectInInventory', 'TransferBetweenInventories'):
            thing = values[1]
            for key in [key for key in self.inventory if key[1] == thing]:
                del self.inventory[key]
            self.inventory[values[2] if name[0] == 'T' else values[0], thing] = 1
        elif name == 'Drop':
            del self.inventory[values[0], values[1]]
        elif name == 'CreateCounter':
            self.counters[values[1]] = values[2]
        elif name in ('IncrementCounter', 'DecrementCounter'):
            self.counters[values[1]] += values[2] if name[0] == 'I' else -values[2]

    # --- speaking with the program
    def send(self, *words):
        self.game.stdin.write(('\t'.join(map(str, words)) + '\n').encode('latin1'))
        self.game.stdin.flush()

    def value(self, text):
        kind, _, rest = text.partition(' ')
        return rest if kind == '3' else int(rest) if kind in ('0', '1', '2') else self.name.get(int(rest), f'#{rest}')

    def answer(self):
        """Reads until the program is done and returns the calls"""
        calls = []
        while True:
            line = self.game.stdout.readline().decode('latin1')
            if not line:
                raise RuntimeError('the program has ended')
            what, *words = line.rstrip('\r\n').split('\t')
            if what == 'done':
                self.log += calls
                return calls
            if what == 'error':
                self.errors.append(words[0])
                continue
            name, _ = self.functions[int(words[0])]
            values = [self.value(word) for word in words[1:]]
            if what == 'call':
                self.act(name, values)
                calls.append(f"{name}({', '.join(map(str, values))})")
            else:
                found = self.ask(name, values)
                self.send(*(['no'] if found is None else ['yes', found]))

    def event(self, name, *values):
        handle, types = self.of[name, len(values)]
        self.send('event', handle, *(f"{t} {v if isinstance(v, (int, str)) and t < 4 else self.number[v]}" for t, v in zip(types, values)))
        return self.answer()

    def start(self):
        self.send('start')
        return self.answer()

    def merge(self, path):
        """As the game does when it loads a saved game that is older than the installed story"""
        self.send('merge', pathlib.Path(path).resolve())
        return self.answer()

    def save(self, path):
        self.send('save', pathlib.Path(path).resolve())
        return self.answer()

    # --- looking into it
    def facts(self, name):
        with tempfile.TemporaryDirectory() as folder:
            file = pathlib.Path(folder) / 'story.000'
            self.save(file)
            return read_story.Story(file).known(name)

    def close(self):
        self.game.stdin.close()
        self.game.stdout.close()
        self.game.wait(20)
        self.folder.cleanup()
