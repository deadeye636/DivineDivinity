"""Our own repairs of the quest logic, on top of the last patch. The IDs are those of docs/quest-errors.md.

quest_repairs.py <old source> <new source>      changes a source written by scripts/analysis/story_source.py

A repair has to work without START parts: these have run already, in the delivered file and in every saved game. Rules that end a goal come last,
because a goal that has ended runs none of its rules any more."""
import pathlib
import sys

VERSION = '2.7.70', '2.7.71'


class Source:
    def __init__(self, text):
        self.text = text

    def goal(self, name):
        start = self.text.index(f').Title("{name}");\n')
        return start, self.text.index('\n}\n\n', start)

    def replace(self, goal, old, new, times=1):
        start, end = self.goal(goal)
        part = self.text[start:end]
        assert part.count(old) == times, f'{goal}: {part.count(old)} times instead of {times}: {old}'
        self.text = self.text[:start] + part.replace(old, new) + self.text[end:]

    def first(self, goal, rules):
        """In front of all rules of the goal"""
        self.replace(goal, '\nKB {\n', '\nKB {\n' + rules.strip('\n') + '\n\n')

    def last(self, goal, rules):
        self.replace(goal, '\n}\nEXIT {\n', rules.strip('\n') + '\n\n}\nEXIT {\n')


def r1(s):
    """Garden of the bees: count every death of Ragon and Lysandra, not only a last blow by the hero"""
    for enemy, friend, mark, talk in (('Ragon', 'Lysandra', 'Ragon is dead_3', 'Ragon talk2 ends_3'), ('Lysandra', 'Ragon', 'Lysandra is dead_1', 'Lysandra talk3 ends_1')):
        s.replace('Arakand', f'NpcKilledBy(NPC_{enemy}, NPC_Hero)', f'NpcKilled(NPC_{enemy})')
        # For saved games in which this has happened already: at the exit the friend comes after all.
        s.last('Arakand', f"""
IF
NpcEntersRegion(NPC_Hero, REGION_PU_Exit)
AND
Dead(NPC_{enemy})
AND
DialogConditionTrue(DIALOG_EVENT_Pocket_universe_pro_{friend})
AND NOT
Triggered("{mark}")
AND
Triggered("{talk}")
THEN
InterfaceDisabled(ENGINE_GAME, 1);
SetStoryNpc(NPC_Hero, 1);
SetStoryNpc(NPC_{friend}, 1);
StartScene(262);
""")


def p2_r4(s):
    """The orcs who look for the axe Slasher: no scene may stay without an end"""
    s.replace('Slasher', 'DoStartScene(104)\nTHEN', 'DoStartScene(104)\nAND NOT\nDead(NPC_Vradnir)\nTHEN')
    s.replace('Slasher', 'NpcKilledBy(NPC_Vradnir, NPC_Smiruk)', 'NpcKilled(NPC_Vradnir)\nAND\nSceneStarted(104)')
    s.replace('Slasher', 'NpcHitpointsCritical(NPC_Vradnir)', 'NpcHitpointsCritical(NPC_Vradnir)\nAND\nSceneStarted(50)')
    s.replace('Slasher', 'SceneRunning(50)', 'SceneStarted(50)')
    s.first('Slasher', """
PROC
DoStartScene(104)
AND
Dead(NPC_Vradnir)
THEN
Triggered("Player gives real axe to Smiruk");
SetAndStartDialog(NPC_Smiruk, DIALOG_Smiruk_Happy);

PROC
SmirukTeamAttack(1)
AND
SceneStarted(104)
THEN
InterfaceDisabled(ENGINE_GAME, 0);
EndScene(104);

IF
Dead(NPC_Smiruk)
AND
SceneStarted(104)
THEN
InterfaceDisabled(ENGINE_GAME, 0);
EndScene(104);
ShiftToNpc(NPC_Hero);

IF
Dead(NPC_Smiruk)
AND
Triggered("Player gives real axe to Smiruk")
THEN
InterfaceDisabled(ENGINE_GAME, 0);

IF
Dead(NPC_Smiruk)
AND
SceneStarted(50)
THEN
InterfaceDisabled(ENGINE_GAME, 0);
EndScene(50);
ShiftToNpc(NPC_Hero);
""")


def p3(s):
    """Dragon armor: after Gregor's arrest the king and the smith know about it, whoever got the letter"""
    for goal, npc in (('Kelp Dunatrim', 'NPC_Kelp_Dunatrim'), ('Grischa', 'NPC_Grischa')):
        s.last(goal, f"""
PROC
PreStartDialog({npc}, (DIALOG)_)
AND
DialogConditionTrue(DIALOG_EVENT_gregor_is_arrested)
AND NOT
DialogConditionTrue(DIALOG_EVENT_dwarven_king_tells_hero_about_dragon_armor)
THEN
SetAndRememberDialogEvent(DIALOG_EVENT_dwarven_king_tells_hero_about_dragon_armor, 1);
SetAndRememberDialogEvent(DIALOG_EVENT_dragon_armor_player_knows_about_sir_patrick, 1);
""")


def r2(s):
    """Thieves' Guild: who was caught in the first test pays 5,000 gold, once, and is a member"""
    fee, failed = 'DIALOG_EVENT_thieves_guild_player_has_', 'DialogConditionTrue(DIALOG_EVENT_rob_player_fails_to_solve_first_mission_for)'
    # Before, "has to pay" was set by the gold he carries, and "has enough" by nothing.
    s.replace('Rob', 'CheckMoneySetsDialogEvent(DIALOG_Rob);\n', f"""\
SetAndRememberDialogEvent({fee}to_pay_low_entrance_fee_for, 0);
SetAndRememberDialogEvent({fee}to_pay_entrance_fee_for, 0);
SetAndRememberDialogEvent({fee}enough_gold_to_pay_entrance_fee, 0);

PROC
PreStartDialog((NPC)_, DIALOG_Rob)
AND
{failed}
THEN
SetAndRememberDialogEvent({fee}to_pay_low_entrance_fee_for, 1);
""")
    done = 'DialogConditionTrue(DIALOG_EVENT_rob_second_mission_done)'
    enough = f"""\
AND
AmountInInventory(NPC_Hero, OBJECT_CLASS_Pile_of_gold, _Var2)
AND
_Var2 >= 5000
THEN
SetAndRememberDialogEvent({fee}enough_gold_to_pay_entrance_fee, 1);
"""
    s.last('Rob', f"""
PROC
PreStartDialog((NPC)_, DIALOG_Rob)
AND
{done}
AND
{failed}
{enough}
IF
{done}
AND
{failed}
{enough}
IF
DialogConditionTrue(DIALOG_EVENT_thieves_guild_player_is_member_of)
AND
{failed}
AND NOT
Triggered("Thieves Guild Player Paid")
THEN
Triggered("Thieves Guild Player Paid");
RemoveFromInventory(NPC_Hero, OBJECT_CLASS_Pile_of_gold, 5000);
""")
    s.replace('Thieves Guild', 'RemoveFromInventory(NPC_Hero, OBJECT_CLASS_Pile_of_gold, _Var2);\n', '')


def p5(s):
    """Wood for Corinna and plant for the alchemist: also when the talking tree is dead, which has ended its goal"""
    for goal, quest, mark, thing in (('Corinna', 'summoner_hero_accepts_quest', 'Stick', 'OBJECT_Z_Summoner_Stick_True2'),
                                     ('Alchemy', 'alchemy_hero_learns', 'Plant', 'OBJECT_Z_Alchemy_Plant7')):
        s.last(goal, f"""
IF
NpcEntersRegion(NPC_Hero, REGION_Talking_Tree)
AND
DialogConditionTrue(DIALOG_EVENT_{quest})
AND
DialogConditionTrue(DIALOG_EVENT_talking_tree_dies)
AND NOT
Triggered("Talking Tree {mark} becomes visible")
THEN
Triggered("Talking Tree {mark} becomes visible");
SetObjectVisibility({thing}, 1);
""")


def r3(s):
    """Maria dead before Malcolm asks for it"""
    s.replace('Malcolm', 'SetAndRememberDialogEvent(NPC_Maria, DIALOG_EVENT_maria_is_killed, 1)', 'SetAndRememberDialogEvent(DIALOG_EVENT_maria_is_killed, 1)')
    s.last('Malcolm', """
PROC
PreStartDialog(NPC_Malcolm, (DIALOG)_)
AND
DialogConditionTrue(DIALOG_EVENT_malcolm_wants_maria_dead)
AND
Dead(NPC_Maria)
THEN
SetAndRememberDialogEvent(DIALOG_EVENT_maria_is_killed, 1);
""")


def r6_r7_r8(s):
    """Names and counts that did not fit"""
    s.replace('Zandalor rescued', 'PROC_CompleteGoal("Patrol Accusing")', 'PROC_CompleteGoal("Patrol_Accusing")')
    s.replace('Gavanariel', 'ObjectInInventory(NPC_Hero, OBJECT_Z_Summoner_Stick_True2)', 'ObjectInInventory(NPC_Hero, OBJECT_Z_Summoner_Stick_True2, 1)')
    s.replace('Gavanariel', 'ObjectInInventory(NPC_Hero, OBJECT_Z_Summoner_Stick_True)', 'ObjectInInventory(NPC_Hero, OBJECT_Z_Summoner_Stick_True, 1)')
    s.replace('Shrimpo', 'Triggered("Shrimpo attacks")', 'Triggered("Shrimpo attacked")', 2)


def released_after(s, event, condition=''):
    """Gives control back once a talk is over whose scene has ended before. A talk that began without control takes it away
    again at its end, whatever the story has done meanwhile."""
    s.last('Diary', f"""
IF
{event}
AND NOT
SceneRunning(1)
{condition}THEN
InterfaceDisabled(ENGINE_GAME, 0);
""")


def p16(s):
    """The vampire dies during his scene"""
    for event in ('DialogEnds(DIALOG_Vampire)', 'MonologueEvent(ENGINE_GAME, "MONO_Vampire_Boy Ends")',
                  'MonologueEvent(ENGINE_GAME, "MONO_Vampire_drained_Hero Ends")'):
        released_after(s, event, 'AND\nDead(NPC_Vampire)\n')
    s.first('Vampire_Cave', """
IF
Dead(NPC_Vampire)
AND
IsStoryNpc(NPC_Marty)
THEN
SetStoryNpc(NPC_Marty, 0);

IF
Dead(NPC_Vampire)
AND
SceneStarted(97)
THEN
InterfaceDisabled(ENGINE_GAME, 0);
SetStoryNpc(NPC_Hero, 0);
SetImmortal(NPC_Hero, 0);
EndScene(97);
ShiftToNpc(NPC_Hero);
""")


def p17(s):
    """Father Danos survives the ghost, or the ghost does not come to his spell. The game reports only deaths in a fight, so Dead is set here"""
    s.replace('Church', 'StartScriptFrame(NPC_Father_Danos, "danos ghost appear");\n',
              'StartScriptFrame(NPC_Father_Danos, "danos ghost appear");\nLaunchTimer(ENGINE_GAME, "Father Danos still lives", 600);\n')
    s.last('Church', """
IF
TimerFinished(ENGINE_GAME, "Father Danos still lives")
AND NOT
Dead(NPC_Father_Danos)
THEN
Kill(NPC_Father_Danos);
Dead(NPC_Father_Danos);
""")


def p18(s):
    """Doctor Elrath in the quarantined area: the scene ends also when he gets stuck or his goal is ended from outside"""
    released_after(s, 'MonologueEvent(ENGINE_GAME, "Dr Elrath talks to Soldier Quarantined Area Ends")')
    s.replace('Elrath Poor Village', 'StartScriptFrame(NPC_Dr_Elrath, "Dr Elrath leave quarentined area");\n',
              'StartScriptFrame(NPC_Dr_Elrath, "Dr Elrath leave quarentined area");\nLaunchTimer(ENGINE_GAME, "Dr Elrath still here", 600);\n')
    end = """\
AND
SceneStarted(71)
THEN
Unlock(OBJECT_door_elrath_house);
ShiftToNpc(NPC_Hero);
SetLineOfSightClipping(ENGINE_GAME, 1);
EndScene(71);
"""
    s.first('Elrath Poor Village', f"""
IF
TimerFinished(ENGINE_GAME, "Dr Elrath still here")
{end}GoalCompleted;

PROC
SetNpcTemporarilyHostile(NPC_Soldier_Quarentined_Area)
{end}
PROC
PROC_CompleteGoal("Elrath Poor Village")
{end}""")


def p15(s):
    """George's murder: Mardaneus takes the report from everyone who has killed Tutamun and knows that George is dead"""
    known = 'DialogConditionTrue(DIALOG_EVENT_george_player_knows_george_is_killed)'
    both = """\
THEN
SetAndRememberDialogEvent(DIALOG_EVENT_george_player_knows_he_was_a_drug_addict, 1);
SetAndRememberDialogEvent(DIALOG_EVENT_george_murder_solved, 1);
"""
    s.first('Tutamun', f'IF\nDead(NPC_Tutamun_2)\nAND\n{known}\n{both}')
    # For those who learn of George's death later, and for saved games
    for dialog in 'DIALOG_Mardaneus', 'DIALOG_Mardaneus_COS':
        s.last('Diary', f"""
PROC
PreStartDialog((NPC)_, {dialog})
AND
Dead(NPC_Tutamun_2)
AND
{known}
AND NOT
DialogConditionTrue(DIALOG_EVENT_mardaneus_player_explains_tutamun_killed_george)
{both}""")


def p19(s):
    """The heart lies on the ground, so it stays when the body is taken away"""
    s.first('Rak_Sheen', """
IF
Dead(NPC_Rak_Sheen)
AND NOT
ObjectInInventory(NPC_Hero, OBJECT_Z_Dragon_Armor_Heart, 1)
THEN
Drop(NPC_Rak_Sheen, OBJECT_Z_Dragon_Armor_Heart);
""")


def r9(s):
    """Pedro's note: he has it also if he dies before he has talked, and it lies on the ground"""
    s.first('Pedro_Sewers', """
IF
Dead(NPC_Pedro)
AND NOT
Triggered("Hero spoke to Pedro")
AND NOT
Triggered("Pedro talked once check")
THEN
PutObjectInInventory(NPC_Pedro, OBJECT_Z_Broken_Wheel_Scroll124);
PutObjectInInventory(NPC_Pedro, OBJECT_Z_The_Singing_Blade);

IF
Dead(NPC_Pedro)
AND NOT
ObjectInInventory(NPC_Hero, OBJECT_Z_Broken_Wheel_Scroll124, 1)
THEN
Drop(NPC_Pedro, OBJECT_Z_Broken_Wheel_Scroll124);
""")


def p20_p22_r10(s):
    """Quests that stayed open. The goal Diary never ends."""
    for switch, quest in ('caravan_quest_end', 132), ('caravan_quest_end', 134), ('elrath_is_arrested', 23):
        both = f'DialogConditionTrue(DIALOG_EVENT_{switch})\nAND\nQuestAccepted({quest})\n'
        s.last('Diary', f'IF\n{both}THEN\nSetQuestCompleted({quest});')
        # For saved games: nothing there sets the switch again.
        s.last('Diary', f'IF\nNewHour(ENGINE_GAME, _)\nAND\n{both}AND NOT\nQuestCompleted({quest})\nTHEN\nSetQuestCompleted({quest});')
    wine = 'IF\nNpcGetsObject(NPC_Hero, OBJECT_Z_Summoner_Wine)\nTHEN\nSetAndRememberDialogEvent(DIALOG_EVENT_pierce_wine_quest_solved, 1);\n'
    s.replace('Anthrabert', wine + '\n', '')
    s.last('Diary', wine)


def p27(s):
    """Two rents, two dates, and each rent starts with its own. RentStartedAt stays with Trevor, so a saved game keeps his rent.

    The rule for Trevor's date runs again as soon as the mark for it is taken away. So the date of the next month was that on which the last one ended,
    and the first date stayed as well."""
    s.replace('Iliana', 'RentStartedAt(', 'IlianaRentStartedAt(', 2)
    s.first('Iliana', """
IF
MonologueEvent(ENGINE_GAME, "MONO_Iliana Ends")
AND
IlianaRentStartedAt(_Var3)
THEN
NOT IlianaRentStartedAt(_Var3);
""")
    rents = """
IF
DialogEnds(DIALOG_Trevor)
AND
DialogConditionTrue(DIALOG_EVENT_trevor_hero_rents_a_house)
AND NOT
Triggered("Hero rents a house in Verdistis")
AND
"""
    s.first('Trevor', rents + 'RentStartedAt(_Var2)\nTHEN\nNOT RentStartedAt(_Var2);\n' + rents + """Time(_, _, _Var4)
THEN
Triggered("Trevor rent timer");
NOT Triggered("Month rent times up");
RentStartedAt(_Var4);
""")
    s.last('Trevor', """
IF
Triggered("Hero buys a house in Verdistis")
AND
RentStartedAt(_Var2)
THEN
NOT RentStartedAt(_Var2);
NOT Triggered("Month rent times up");
""")


REPAIRS = r1, p2_r4, p3, r2, p5, r3, r6_r7_r8, p16, p17, p18, p15, p19, r9, p20_p22_r10, p27


def repaired(text):
    source = Source(text)
    assert text.count(f'version "{VERSION[0]}"') == 1, 'another version'
    source.text = text.replace(f'version "{VERSION[0]}"', f'version "{VERSION[1]}"')
    for repair in REPAIRS:
        repair(source)
    return source.text


if __name__ == '__main__':
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    old = pathlib.Path(sys.argv[1]).read_bytes().decode('latin1').replace('\r\n', '\n')
    pathlib.Path(sys.argv[2]).write_bytes(repaired(old).replace('\n', '\r\n').encode('latin1'))
