"""Reads the compiled quest logic of the game (main/startup/story.000) and shows it as text, or compares two versions. Read-only.

read_story.py show <story.000>               all goals with their rules, for reading
read_story.py diff <old> <new> [<goal>...]    goals whose rules differ; with goal names, the rules themselves

Layout after the documentation of OpenDivine (osiris.md) and of StoryEditor (MIT, see docs/sources.md)."""
import collections
import struct
import sys

OPERATORS = ['<', '<=', '>', '>=', '==', '!=']


class Story:
    def __init__(self, path):
        with open(path, 'rb') as f:
            self.data = f.read()
        self.at, self.key = 1, self.data[0]
        self.header = self.text()
        self.at += 4
        self.version = self.data[self.at:self.at + 128].split(b'\0')[0].decode()
        self.at += 132
        self.key = 0xAD
        self.objects = [self.object() for _ in range(self.number())]
        self.forms = {}  # {(name, count of arguments): (kind, node)}, a name can have several forms
        self.functions = [self.function() for _ in range(self.number())]
        self.arity = {node: count for (_, count), (_, node) in self.forms.items()}
        self.nodes = {i + 1: self.node() for i in range(self.number())}
        self.adaptors = dict(self.adaptor() for _ in range(self.number()))
        self.facts = [self.base() for _ in range(self.number())]
        self.goals = {}
        self.tree = {}   # {goal: (1 if all goals below it have to end, numbers of the goals below it)}
        for _ in range(self.number()):
            number, name, all_needed = self.number(), self.text(), self.byte()
            self.numbers(self.number())
            self.tree[number] = all_needed, self.numbers(self.number())
            self.byte()
            self.goals[number] = (name, self.actions(), self.actions())
        self.last = self.actions()
        self.unread = len(self.data) - self.at

    # --- reading
    def skip(self, count):
        self.at += count

    def byte(self):
        self.at += 1
        return self.data[self.at - 1]

    def number(self):
        self.at += 4
        return struct.unpack_from('<I', self.data, self.at - 4)[0]

    def numbers(self, count):
        self.at += 4 * count
        return struct.unpack_from(f'<{count}I', self.data, self.at - 4 * count)

    def text(self):
        end = self.data.index(bytes([self.key]), self.at)
        found = bytes(b ^ self.key for b in self.data[self.at:end]).decode('latin1')
        self.at = end + 1
        return found

    def value(self):
        mark, kind = self.byte(), self.number()
        if mark == 0x31:
            return f'#{self.number()}'
        if mark != 0x30:
            raise ValueError(f'unknown value at {self.at:#x}')
        if kind == 0:
            return '_'
        if kind in (1, 2):
            raw = struct.pack('<I', self.number())
            return str(struct.unpack('<i', raw)[0]) if kind == 1 else f"{struct.unpack('<f', raw)[0]:g}"
        if kind == 3:
            return repr(self.text()) if self.byte() else '""'
        return self.text()

    def object(self):
        name = self.text()
        self.skip(17)
        return name

    def function(self):
        self.numbers(3)
        node, kind = self.number(), self.byte()
        self.skip(16)
        name = self.text()
        self.skip(self.number())
        types = self.numbers(self.byte())
        self.forms[name, len(types)] = kind, node
        return name, types

    def actions(self):
        found = []
        for _ in range(self.number()):
            name, values = self.text(), []
            if name:
                if self.byte():
                    for _ in range(self.byte()):
                        variable, value = self.byte(), self.value()
                        extra = self.data[self.at:self.at + (6 if variable else 3)]
                        self.skip(len(extra))
                        # The value of a variable is left over from the last run of the rule.
                        values.append(f'v{extra[3]}' if variable else value)
                negated = self.byte()
                name = ('NOT ' if negated else '') + f"{name}({', '.join(values)})"
            special = self.number()
            found.append(name or f'goal command {special}')
        return found

    def node(self):
        kind = self.byte()
        _, base = self.numbers(2)
        node = {'kind': kind, 'base': base, 'name': self.text()}
        if node['name']:
            self.byte()
        if kind in (1, 2):
            node['links'] = [self.numbers(3) for _ in range(self.number())]
        elif kind in (4, 5):
            node['link'] = self.numbers(3)
            node['left'], node['right'], node['left_adaptor'], node['right_adaptor'], _ = self.numbers(5)
            self.skip(12 + 1 + 4 + 12 + 1)
        elif kind == 6:
            node['link'] = self.numbers(3)
            node['left'], node['left_adaptor'], _ = self.numbers(3)
            self.skip(12 + 1)
            node['variables'] = self.byte(), self.byte()
            node['values'] = self.value(), self.value()
            node['operator'] = self.number()
        elif kind == 7:
            self.skip(12)
            node['parent'], node['adaptor'], _ = self.numbers(3)
            self.skip(12 + 1)
            node['actions'] = self.actions()
            for _ in range(self.byte()):
                self.byte()
                self.value()
                self.skip(6)
            node['line'] = self.number()
        elif kind not in (3, 8):
            raise ValueError(f'unknown node {kind} at {self.at:#x}')
        return node

    def adaptor(self):
        key = self.number()
        fixed = {self.byte(): self.value() for _ in range(self.byte())}
        count = self.byte()
        variables = self.data[self.at:self.at + count]
        self.skip(count)
        self.skip(2 * self.byte())
        return key, [f'v{v}' if v != 255 else fixed.get(i, '_') for i, v in enumerate(variables)]

    def base(self):
        key = self.number()
        self.numbers(self.byte())
        return key, [tuple(self.value() for _ in range(self.byte())) for _ in range(self.number())]

    def known(self, name):
        """All facts of this name"""
        rows, found = dict(self.facts), set()
        for (other, count), (_, node) in self.forms.items():
            if other == name and node in self.nodes:
                found |= {row[:count] for row in rows.get(self.nodes[node]['base'], [])}
        return found

    # --- rules
    def condition(self, number, adaptor):
        node = self.nodes[number]
        if node['kind'] in (4, 5):
            right = self.condition(node['right'], node['right_adaptor'])
            return self.condition(node['left'], node['left_adaptor']) + [('NOT ' if node['kind'] == 5 else '') + right[0], *right[1:]]
        if node['kind'] == 6:
            sides = [f'v{v}' if v != 255 else value for v, value in zip(node['variables'], node['values'])]
            return self.condition(node['left'], node['left_adaptor']) + [f"{sides[0]} {OPERATORS[node['operator']]} {sides[1]}"]
        # Saved games fill up the list to five. All places are shown: PreStartDialog(x) and PreStartDialog(x, _) are different.
        return [f"{node['name']}({', '.join(self.adaptors[adaptor][:self.arity.get(number, 99)])})"]

    def rules(self):
        """{goal name: [rule as text]}"""
        found = collections.defaultdict(list)
        for number, node in sorted(self.nodes.items(), key=lambda item: item[1].get('line', 0)):
            if node['kind'] != 7:
                continue
            parent = self.nodes[node['parent']]
            goal = parent['link'][2] if 'link' in parent else next(link[2] for link in parent['links'] if link[0] == number)
            lines = self.condition(node['parent'], node['adaptor'])
            found[self.goals[goal][0]].append('IF ' + '\n   AND '.join(lines) + '\nTHEN ' + '\n     '.join(node['actions']))
        for name, start, end in self.goals.values():
            found[name] += [f'START {action}' for action in start] + [f'END {action}' for action in end]
        return found


def show(path):
    story = Story(path)
    print(f'{story.header} Story {story.version}, {len(story.goals)} goals, {len(story.functions)} functions, {story.unread} bytes unread')
    for name, rules in story.rules().items():
        print(f'\n=== {name}\n\n' + '\n\n'.join(rules))


def diff(old, new, chosen):
    old, new = Story(old), Story(new)
    for story in (old, new):
        print(f'{story.header} Story {story.version}, {len(story.goals)} goals, {len(story.functions)} functions, {story.unread} bytes unread')
    for what, a, b in (('objects', old.objects, new.objects), ('functions', [f[0] for f in old.functions], [f[0] for f in new.functions])):
        print(f'{what} gone: {sorted(set(a) - set(b))}\n{what} new: {sorted(set(b) - set(a))}')
    a, b = old.rules(), new.rules()
    for name in sorted(set(a) | set(b)):
        gone, come = collections.Counter(a.get(name, [])) - collections.Counter(b.get(name, [])), collections.Counter(b.get(name, [])) - collections.Counter(a.get(name, []))
        if not gone and not come:
            continue
        note = ' (new goal)' if name not in a else ' (goal gone)' if name not in b else ''
        print(f'{name}{note}: {sum(gone.values())} gone, {sum(come.values())} new')
        if name in chosen or '*' in chosen:
            for sign, rules in (('-', gone), ('+', come)):
                for rule in rules.elements():
                    print('\n'.join(f'  {sign} {line}' for line in rule.split('\n')) + '\n')


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    if len(sys.argv) == 3 and sys.argv[1] == 'show':
        show(sys.argv[2])
    elif len(sys.argv) >= 4 and sys.argv[1] == 'diff':
        diff(sys.argv[2], sys.argv[3], sys.argv[4:])
    else:
        sys.exit(__doc__)
