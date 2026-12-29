"""Searches the quest logic for conditions nothing can meet and for switches of the conversations nothing sets. Read-only.

check_story.py <story.000> <dialogues>        the folder is localizations/english, or localizations/german/male or female

Every line is a candidate, not an error: cut content, tools of the developers and spare rules show up as well. docs/quest-errors.md has the result."""
import collections
import re
import sys

import read_dialogs
import read_story

DATABASE, PROCEDURE = 4, 5
SWITCH = 'DIALOG_EVENT_'
# These only name a switch, for the journal and for rewards, and do not set it.
MENTIONS = {'DialogEvent_QuestData', 'FiuNimbleCampfireMonologue', 'LoanData', 'DialogEvent_triggers_Attack'}
CALL = re.compile(r"(NOT )?(\w+)\((.*)\)$", re.S)
ARGUMENT = re.compile(r"""'[^']*'|"[^"]*"|[^,\s][^,]*""")


class Story(read_story.Story):
    def used(self):
        """{node of a database or procedure: goals whose conditions read it}"""
        found = collections.defaultdict(set)
        for number, node in self.nodes.items():
            if node['kind'] != 7:
                continue
            parent = self.nodes[node['parent']]
            goal = parent['link'][2] if 'link' in parent else next(link[2] for link in parent['links'] if link[0] == number)
            waiting = [node['parent']]
            while waiting:
                here = waiting.pop()
                one = self.nodes[here]
                if one['kind'] in (4, 5, 6):
                    waiting += [one[side] for side in ('left', 'right') if side in one]
                else:
                    found[here].add(self.goals[goal][0])
        return found


def check(path, folder):
    story, dialogs = Story(path), read_dialogs.Dialogs(folder)
    rules = [(goal, rule) for goal, found in story.rules().items() for rule in found]
    calls = collections.defaultdict(list)
    for goal, rule in rules:
        actions = rule.split('\nTHEN ')[1] if rule.startswith('IF ') else rule.split(' ', 1)[1]
        for action in actions.split('\n'):
            match = CALL.match(action.strip())
            if match:
                calls[match[2]].append((bool(match[1]), ARGUMENT.findall(match[3]), goal))
    forms = {(name, len(arguments)) for name, found in calls.items() for _, arguments, _ in found}

    print('Conditions on a form that no rule provides:')
    used = story.used()
    for (name, count), (kind, node) in sorted(story.forms.items()):
        if kind in (DATABASE, PROCEDURE) and node in used and (name, count) not in forms:
            print(f'  {name} with {count} arguments: {sorted(used[node])}')
    print('Actions in a form that no condition reads:')
    for name, count in sorted(forms):
        kind, node = story.forms.get((name, count), (0, 0))
        if kind in (DATABASE, PROCEDURE) and node not in used:
            print(f'  {name} with {count} arguments: {sorted({goal for _, arguments, goal in calls[name] if len(arguments) == count})}')

    switches = set()
    for name, found in calls.items():
        for negated, arguments, _ in found:
            off = negated or name in ('SetAndRememberDialogEvent', 'SetDialogEvent') and arguments[-1] == '0'
            if name not in MENTIONS and not off:
                switches |= {value[len(SWITCH):] for value in arguments if value.startswith(SWITCH)}
    needed = collections.defaultdict(set)
    for number, lines in dialogs.lines.items():
        for key, line in lines.items():
            switches |= {dialogs.switches.get(n, n) for n in line['on']}
            for n in line['need']:
                needed[dialogs.switches.get(n, n)].add(f'{dialogs.dialogues.get(number, number)}/{key & 0xffff:x}')
    for goal, rule in rules:
        for name in re.findall(r'(?<!NOT )DialogConditionTrue\(' + SWITCH + r'(\w+)\)', rule.split('\nTHEN ')[0]):
            needed[name].add(f'rule of {goal}')
    print('Switches that are needed and that nothing sets:')
    for name in sorted(set(needed) - switches, key=str):
        print(f'  {name}: {", ".join(sorted(needed[name]))}')


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    check(*sys.argv[1:])
