"""Reads the conversations of the game (dialogs.div, dialogids.dat, dialogtxt.dat) and shows or compares them. Read-only.

read_dialogs.py show <folder> <dialogue>         all lines of one conversation, by name or number
read_dialogs.py diff <folder> <folder>           lines whose conditions, effects or links differ, texts are not compared

A folder is localizations/english, or localizations/german/male or female. The layout is described in docs/original-engine.md."""
import pathlib
import struct
import sys

# need: switches that must be on, unless: switches that must be off, on and off: switches the line sets
LISTS = ('need', 'unless', 'on', 'off')


class Dialogs:
    def __init__(self, folder):
        folder = pathlib.Path(folder)
        self.data, self.at = (folder / 'dialogs.div').read_bytes(), 0
        self.head = self.numbers(3)
        self.lines = {}
        for _ in range(self.number()):
            dialogue, count = self.numbers(2)
            self.lines[dialogue] = dict(self.line() for _ in range(count))
        self.unread = len(self.data) - self.at

        self.data, self.at = (folder / 'dialogids.dat').read_bytes(), 4
        self.switches = self.names()
        self.dialogues = self.names()

        data = (folder / 'dialogtxt.dat').read_bytes()
        count = struct.unpack_from('<I', data, 8)[0]
        places = struct.iter_unpack('<2I', data[12:12 + 8 * count])
        start = 12 + 8 * count
        self.texts = [''.join(chr(c - 1 & 0xffff) for c, in struct.iter_unpack('<H', data[start + at:start + at + size])) for at, size in places]

    def numbers(self, count):
        self.at += 4 * count
        return struct.unpack_from(f'<{count}I', self.data, self.at - 4 * count)

    def number(self):
        return self.numbers(1)[0]

    def names(self):
        found = {}
        for _ in range(self.number()):
            size = self.number()
            name = self.data[self.at:self.at + size].decode('latin1')
            self.at += size
            found[self.number()] = name
        return found

    def line(self):
        number, text, first = self.numbers(3)
        size = self.number()  # of a name, empty in all known files
        self.at += size
        self.numbers(2)
        line = {'text': text, 'first': first}
        for name in LISTS:
            line[name] = self.numbers(self.number())
        line['ends'], line['once'], line['order'], _, line['active'] = self.numbers(5)
        line['links'] = [self.numbers(2) for _ in range(self.number())]
        return number, line

    def readable(self, line):
        """All fields except the text, with the names of the switches"""
        found = {name: [self.switches.get(n, n) for n in line[name]] for name in LISTS if line[name]}
        found.update({name: line[name] for name in ('first', 'ends', 'once', 'order') if line[name]})
        if not line['active']:
            found['active'] = 0
        found['links'] = ' '.join(f'{kind}:{number & 0xffff:x}' for kind, number in line['links'])
        return found

    def text(self, line):
        return self.texts[line['text']] if line['text'] < len(self.texts) else ''


def show(folder, wanted):
    dialogs = Dialogs(folder)
    for number, name in dialogs.dialogues.items():
        if wanted in (name, str(number)):
            print(f'{number} {name}')
            for key, line in dialogs.lines[number].items():
                print(f'  {key & 0xffff:x} {dialogs.readable(line)}\n      {dialogs.text(line)}')


def diff(old, new):
    old, new = Dialogs(old), Dialogs(new)
    for one in (old, new):
        print(f'{len(one.lines)} conversations, {sum(map(len, one.lines.values()))} lines, {len(one.switches)} switches, {len(one.texts)} texts, {one.unread} bytes unread')
    print('switches gone:', sorted(set(old.switches.items()) - set(new.switches.items())))
    print('switches new:', sorted(set(new.switches.items()) - set(old.switches.items())))
    for number in sorted(set(old.lines) | set(new.lines)):
        a, b = old.lines.get(number, {}), new.lines.get(number, {})
        for key in sorted(set(a) | set(b)):
            before, after = a.get(key), b.get(key)
            before, after = before and old.readable(before), after and new.readable(after)
            if before != after:
                print(f'{number} {old.dialogues.get(number)} {key & 0xffff:x}\n  - {before}\n  + {after}')


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    if len(sys.argv) == 4 and sys.argv[1] in ('show', 'diff'):
        {'show': show, 'diff': diff}[sys.argv[1]](sys.argv[2], sys.argv[3])
    else:
        sys.exit(__doc__)
