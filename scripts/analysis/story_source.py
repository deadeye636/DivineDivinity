"""Turns a compiled quest logic (story.000) back into source text the compiler in OsirisDLL.dll of the game accepts.

story_source.py <story.000> <source.div>

It has to be a story as it is delivered. In a saved game the game has filled up the lists of arguments, so their length is lost.
The syntax was learned from StoryEditor (MIT, see docs/sources.md)."""
import pathlib
import struct
import sys

import read_story

TYPES = {1: 'INTEGER', 2: 'REAL', 3: 'STRING', 4: 'NPC', 5: 'OBJECT', 6: 'DIALOG', 7: 'REGION', 8: 'LOCATION', 9: 'NPC_CLASS', 10: 'OBJECT_CLASS',
         11: 'DIALOG_EVENT', 12: 'ENGINE', 13: 'FUNCTION', 15: 'SREGION'}
IN_RULES = {**TYPES, 12: 'ENGINE_GAME', 13: 'FUNCTION_Math'}
KINDS = {3: 'call', 1: 'event', 2: 'query', 7: 'syscall', 6: 'sysquery'}
EVENT, DATABASE, PROCEDURE = 1, 4, 5
DIALOG = 6


def quoted(text):
    return '"' + text.replace('\\', '\\\\').replace('"', '\\"') + '"'


class Source(read_story.Story):
    def __init__(self, path):
        self.declared, self.of_node = [], {}
        super().__init__(path)

    # --- reading, with what the text needs
    def object(self):
        name, mark = self.text(), self.byte()
        return name, mark, self.numbers(4)

    def value(self):
        """The value as it stands in the source. self.kind: number of its type"""
        start = self.at
        self.kind = struct.unpack_from('<I', self.data, start + 1)[0]
        found = super().value()
        if self.data[start] == 0x30 and self.kind == 3:
            self.at = start + 5
            return quoted(self.text() if self.byte() else '')
        if self.data[start] == 0x30 and self.kind == 2:
            number = struct.unpack_from('<f', self.data, start + 5)[0]
            # As short as possible, and without exponent, which the compiler does not know.
            return next(text for digits in range(1, 60) if struct.pack('<f', float(text := f'{number:.{digits}f}')) == struct.pack('<f', number))
        return found

    def function(self):
        start = self.at
        name, types = super().function()
        node, kind = struct.unpack_from('<IB', self.data, start + 12)
        numbers = struct.unpack_from('<4I', self.data, start + 17)
        mark = self.data.index(bytes([self.key]), start + 33) + 1
        size = struct.unpack_from('<I', self.data, mark)[0]
        given_back = self.data[mark + 4] if size else 0
        self.declared.append((name, types, kind, numbers, given_back))
        self.of_node.setdefault(node, (kind, types))
        return name, types

    def actions(self):
        """Each action as (NOT, name, [(number of the variable or None, text, type)]) or as the text of a command"""
        found = []
        for _ in range(self.number()):
            name, values, negated = self.text(), [], 0
            if name:
                if self.byte():
                    for _ in range(self.byte()):
                        variable, value = self.byte(), self.value()
                        kind, extra = self.kind, self.data[self.at:self.at + (6 if variable else 3)]
                        self.skip(len(extra))
                        values.append((extra[3] if variable else None, value, kind))
                negated = self.byte()
            special = struct.unpack('<i', struct.pack('<I', self.number()))[0]
            if name:
                found.append((negated, name, values))
            elif special:
                found.append('GoalCompleted;' if special > 0 else f'!{-special};')
        return found

    def adaptor(self):
        key = self.number()
        fixed = {self.byte(): self.value() for _ in range(self.byte())}
        count = self.byte()
        variables = self.data[self.at:self.at + count]
        self.skip(count)
        bound = [self.byte() for _ in range(2 * self.byte())]
        return key, (variables, fixed, set(bound[::2]))

    # --- writing
    def call(self, number, adaptor, known, head=False):
        """One condition. known: variables a procedure gets. head: the first line of a procedure"""
        variables, fixed, _ = self.adaptors[adaptor]
        kind, types = self.of_node.get(number, (0, ()))
        found = []
        for i, variable in enumerate(variables):
            text = f'_Var{variable + 1}'
            typed = head or kind == EVENT or kind == DATABASE and i < len(types) and types[i] == DIALOG and variable not in known
            if variable != 255:
                found.append(f'({IN_RULES[types[i]]}){text}' if typed and i < len(types) else text)
            elif i in fixed:
                found.append(fixed[i])
            else:   # the compiler wants the type of a parameter also where the rule ignores the value
                found.append(f'({IN_RULES[types[i]]})_' if head else '_')
        return f"{self.nodes[number]['name']}({', '.join(found)})"

    def first(self, number, adaptor):
        """The condition a rule starts with"""
        while self.nodes[number]['kind'] in (4, 5, 6):
            number, adaptor = self.nodes[number]['left'], self.nodes[number]['left_adaptor']
        return number, adaptor

    def lines(self, number, adaptor, known):
        node = self.nodes[number]
        if node['kind'] in (4, 5):
            right = self.lines(node['right'], node['right_adaptor'], known)
            return self.lines(node['left'], node['left_adaptor'], known) + ['AND' if node['kind'] == 4 else 'AND NOT', *right]
        if node['kind'] == 6:
            sides = [f'_Var{v + 1}' if v != 255 else value for v, value in zip(node['variables'], node['values'])]
            return self.lines(node['left'], node['left_adaptor'], known) + ['AND', f"{sides[0]} {read_story.OPERATORS[node['operator']]} {sides[1]}"]
        return [self.call(number, adaptor, known)]

    def action(self, action, known=frozenset()):
        if isinstance(action, str):
            return action
        negated, name, values = action
        found = []
        for variable, value, kind in values:
            text = value if variable is None else f'_Var{variable + 1}'
            found.append(f'(DIALOG){text}' if negated and variable is not None and kind == DIALOG and variable not in known else text)
        return f"{'NOT ' if negated else ''}{name}({', '.join(found)});"

    def rule(self, node):
        number, adaptor = self.first(node['parent'], node['adaptor'])
        procedure = self.of_node.get(number, (0,))[0] == PROCEDURE
        known = frozenset(self.adaptors[adaptor][2]) if procedure else frozenset()
        lines = self.lines(node['parent'], node['adaptor'], known)
        if procedure:
            lines[0] = self.call(number, adaptor, known, True)
        return '\n'.join(['PROC' if procedure else 'IF', *lines, 'THEN', *(self.action(a, known) for a in node['actions'])])

    def goal_of(self, number, node):
        parent = self.nodes[node['parent']]
        return parent['link'][2] if 'link' in parent else next(link[2] for link in parent['links'] if link[0] == number)

    def source(self):
        found = [f'type {{ {name}, {number} }}' for number, name in TYPES.items() if number > 3]
        found += [f"object {{ {name}, {mark}, ( {', '.join(map(str, numbers))} ) }}" for name, mark, numbers in self.objects]
        for kind, word in KINDS.items():
            for name, types, own, numbers, back in self.declared:
                if own == kind:
                    arguments = ', '.join(f"[{'out' if back & 0x80 >> i else 'in'}]({TYPES[t]})_Arg{i}" for i, t in enumerate(types))
                    found.append(f"{word} {name}({arguments}) ({', '.join(map(str, numbers))})")
        found.append(f'\nversion {quoted(self.version)}\n')
        rules = {}
        for number, node in sorted(self.nodes.items(), key=lambda item: item[1].get('line', 0)):
            if node['kind'] == 7:
                rules.setdefault(self.goal_of(number, node), []).append(self.rule(node))
        for number, (name, start, end) in sorted(self.goals.items()):
            found += [f'Goal({number}).Title({quoted(name)});', f'Goal({number}) {{', 'INIT {', *map(self.action, start), '}', 'KB {',
                      *(rule + '\n' for rule in rules.get(number, [])), '}', 'EXIT {', *map(self.action, end), '}', '}\n']
        for number, (all_needed, below) in sorted(self.tree.items()):
            found.append(f"Goal({number}).SubGoals({'AND' if all_needed else 'OR'});")
            found += [f'Goal({number}).SubGoal({n});' for n in below]
        return '\n'.join(found) + '\n'


if __name__ == '__main__':
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    story = Source(sys.argv[1])
    assert not story.unread and not story.last, 'not read completely'
    pathlib.Path(sys.argv[2]).write_bytes(story.source().replace('\n', '\r\n').encode('latin1'))
