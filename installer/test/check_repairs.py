"""Plays the repairs of installer/quest_repairs.py (R6 and R8 are only read) with the rule engine of the game, but without the game: once with the logic before, where the error
has to show, and once with the present one, where it must not. Then the errors have happened in a saved game, and the game goes on with the present
logic. Needs build/analysis/play_story.exe, see scripts/README.md.

python installer/test/check_repairs.py rules <story.000 before> <story.000 now> [<ID> ...]       about a minute
python installer/test/check_repairs.py saved <story.000 before> <story.000 now> [<ID> ...]       several minutes, 20 seconds for each merge"""
import concurrent.futures
import pathlib
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'scripts' / 'analysis'))
from play_story import Play  # noqa: E402

GOLD = 'NPC_Hero', 'OBJECT_CLASS_Pile_of_gold'
FREE = 'InterfaceDisabled(ENGINE_GAME, 0)'


class Game(Play):
    """With what the tests need often"""
    def kill(self, npc, by=None):
        """by: the hero struck the last blow"""
        return self.event('NpcKilled', npc) + (self.event('NpcKilledBy', npc, by) if by else [])

    def switch(self, name, dialog='DIALOG_Marcus'):
        """A line of a conversation sets a switch"""
        name = 'DIALOG_EVENT_' + name
        return self.event('DialogEventSet', dialog, name) + self.event('DialogEventSet', dialog, name, 'NPC_Hero', 'NPC_Marcus')

    def talk(self, npc):
        """The hero speaks to someone. What the rules have switched for this conversation"""
        self.event('RequestDialog', 'NPC_Hero', npc)
        return self.log

    def ends(self, dialog, npc):
        return self.event('DialogEnds', dialog) + self.event('DialogEnds', dialog, 'NPC_Hero', npc)

    def timer(self, name):
        return self.event('TimerFinished', 'ENGINE_GAME', name)

    def launched(self, name):
        return any(call.startswith(f'LaunchTimer(ENGINE_GAME, {name},') for call in self.log)

    def on(self, name):
        return (f'DIALOG_EVENT_{name}',) in self.facts('DialogConditionTrue')

    def scenes(self):
        return {int(number) for number, in self.facts('SceneStarted')}

    def hour(self, count):
        for _ in range(count):
            self.clock = getattr(self, 'clock', 11) % 24 + 1
            self.event('NewHour', 'ENGINE_GAME', self.clock % 24)


def bees(game, enemy, friend):
    game.switch(f'Pocket_universe_pro_{friend}')
    game.kill('NPC_PocketWasp1' if enemy == 'Ragon' else 'NPC_PocketBee1', 'NPC_Hero')
    game.event('NpcEntersRegion', 'NPC_Hero', 'REGION_PU_Exit')
    game.timer('Pocket Universe decission timer')
    game.event('NpcScriptFrameFinished', f'NPC_{enemy}', f'{enemy} move')
    game.ends('DIALOG_Ragon' if enemy == 'Ragon' else 'DIALOG_Lysandra1', f'NPC_{enemy}')
    assert not game.scenes()
    game.kill(f'NPC_{enemy}')


def r1(game):
    bees(game, 'Ragon', 'Lysandra')
    return game.scenes() == {262}


def r1_ragon(game):
    bees(game, 'Lysandra', 'Ragon')
    return game.scenes() == {262}


def p2_dead(game):
    game.kill('NPC_Vradnir')
    game.switch('Slasher_player_gives_it_to_Smiruk')
    game.ends('DIALOG_Smiruk_orc_6', 'NPC_Smiruk')
    game.ends('DIALOG_Smiruk_Happy', 'NPC_Smiruk')
    return 'SetDialog(NPC_Smiruk, DIALOG_Smiruk_Happy)' in game.log and not game.scenes()


def p2_other(game):
    game.switch('Slasher_player_gives_it_to_Smiruk')
    game.ends('DIALOG_Smiruk_orc_6', 'NPC_Smiruk')
    game.event('NpcScriptFrameFinished', 'NPC_Smiruk', 'Smiruk move to Vradnir')
    game.kill('NPC_Vradnir')
    return 'SetDialog(NPC_Smiruk, DIALOG_Smiruk_Happy)' in game.log


def p2_attack(game):
    game.switch('Slasher_player_gives_it_to_Smiruk')
    game.ends('DIALOG_Smiruk_orc_6', 'NPC_Smiruk')
    game.event('AlignmentChanged', 'NPC_Grim', 'NPC_Hero', 0)
    return not game.scenes()


def p2_smiruk(game):
    game.switch('Slasher_player_gives_it_to_Smiruk')
    game.ends('DIALOG_Smiruk_orc_6', 'NPC_Smiruk')
    game.kill('NPC_Smiruk')
    return not game.scenes()


def p2_leaving(game):
    """Smiruk has the axe, his talk is over, and he dies on his way out"""
    game.switch('Slasher_player_gives_it_to_Smiruk')
    game.ends('DIALOG_Smiruk_orc_6', 'NPC_Smiruk')
    game.event('NpcScriptFrameFinished', 'NPC_Smiruk', 'Smiruk move to Vradnir')
    game.kill('NPC_Vradnir', 'NPC_Smiruk')
    game.ends('DIALOG_Smiruk_Happy', 'NPC_Smiruk')
    assert not game.scenes()
    game.kill('NPC_Smiruk')
    return [call for call in game.log if call.startswith('InterfaceDisabled')][-1:] == ['InterfaceDisabled(ENGINE_GAME, 0)']


def r4(game):
    game.switch('axe_player_gives_fake_one_to_Smiruk')
    game.ends('DIALOG_Smiruk_orc_6', 'NPC_Smiruk')
    assert game.scenes() == {50}
    game.event('AlignmentChanged', 'NPC_Grim', 'NPC_Hero', 0)
    return not game.scenes()


def p3(game):
    game.switch('gregor_is_arrested')
    game.talk('NPC_Kelp_Dunatrim')
    return game.on('dwarven_king_tells_hero_about_dragon_armor') and game.on('dragon_armor_player_knows_about_sir_patrick')


def p3_smith(game):
    game.switch('gregor_is_arrested')
    game.talk('NPC_Grischa')
    return game.on('dwarven_king_tells_hero_about_dragon_armor')


LOW, HIGH, ENOUGH = (f'thieves_guild_player_has_{end}' for end in ('to_pay_low_entrance_fee_for', 'to_pay_entrance_fee_for', 'enough_gold_to_pay_entrance_fee'))


def guild(game, gold, later=False):
    """Caught in the first test, then the bottle of the second one. True if the answer with the money is there"""
    game.inventory[GOLD] = gold
    game.switch('rob_player_gets_first_mission_from', 'DIALOG_Rob')
    game.event('NpcDetectsObjectTheft_Redhanded', 'NPC_Rob', 'NPC_Hero', 'OBJECT_necklace_test1', 1)
    game.ends('DIALOG_You_are_a_thief_Please_leave', 'NPC_Rob')
    game.talk('NPC_Rob')
    assert not later or not game.on(ENOUGH)
    game.switch('rob_second_mission_done', 'DIALOG_Rob')
    if later:
        game.ends('DIALOG_Rob', 'NPC_Rob')
        game.inventory[GOLD] = later
        game.talk('NPC_Rob')
    return game.on(LOW) and not game.on(HIGH) and game.on(ENOUGH)


def r2(game):
    if not guild(game, 12000):
        return False
    game.switch('thieves_guild_player_is_member_of', 'DIALOG_Rob')
    game.switch('thieves_guild_player_pays_low_entrance_fee', 'DIALOG_Rob')
    return game.inventory[GOLD] == 7000


def r2_later(game):
    """Without the money at first. He comes back and takes the line that sets no switch for the payment"""
    if not guild(game, 100, 5000):
        return False
    game.switch('thieves_guild_player_is_member_of', 'DIALOG_Rob')
    return game.inventory[GOLD] == 0


def r2_honest(game):
    """Has to be so before and after: with gold, but without a failed test, there is nothing to buy and nothing to pay"""
    game.inventory[GOLD] = 12000
    game.talk('NPC_Rob')
    fine = not game.on(ENOUGH)
    game.switch('rob_second_mission_done', 'DIALOG_Rob')
    game.switch('thieves_guild_player_is_member_of', 'DIALOG_Rob')
    return fine and not game.on(ENOUGH) and game.inventory[GOLD] == 12000


def tree(game, quest, thing):
    game.switch('Talking_Tree_Carried_Tea_Inside')
    game.event('ObjectClassUsedOnObject', 'OBJECT_CLASS_Broken_barrel7', 'OBJECT_Z_Talking_Tree')
    game.timer('Talking Tree has to die timer')
    game.switch(quest)
    game.event('NpcEntersRegion', 'NPC_Hero', 'REGION_Talking_Tree')
    return f'SetObjectVisibility({thing}, 1)' in game.log


def p5(game):
    return tree(game, 'summoner_hero_accepts_quest', 'OBJECT_Z_Summoner_Stick_True2')


def p5_plant(game):
    return tree(game, 'alchemy_hero_learns', 'OBJECT_Z_Alchemy_Plant7')


def r3(game):
    game.kill('NPC_Maria')
    game.switch('malcolm_wants_maria_dead')
    return game.on('maria_is_killed')


def written(game, goal, part):
    """Many goals lead to these places, so they are only read"""
    text = game.told.source()
    start = text.index(f').Title("{goal}");')
    return part in text[start:text.index('\n}\n\n', start)]


def r6(game):
    return written(game, 'Zandalor rescued', 'PROC_CompleteGoal("Patrol_Accusing")')


def r7(game):
    game.event('NpcGetsObject', 'NPC_Hero', 'OBJECT_Z_Summoner_Stick_True')
    game.inventory['NPC_Hero', 'OBJECT_Z_Summoner_Stick_True'] = 1
    game.talk('NPC_Gavanariel')
    return game.on('summoner_hero_has_stick')


def r8(game):
    return not written(game, 'Shrimpo', 'Triggered("Shrimpo attacks")')


def p16(game):
    game.event('NpcEntersRegion', 'NPC_Hero', 'REGION_Vampire_Cave')
    game.event('CameraEvent', 'ENGINE_GAME', 'Vampire Cave: Vampire')
    game.kill('NPC_Vampire')
    # The game locks control again when a talk ends that began without control, so the story has to unlock it after that.
    return not game.scenes() and FREE in game.ends('DIALOG_Vampire', 'NPC_Vampire')


def p16_boy(game):
    """He dies while the boy speaks"""
    game.event('NpcEntersRegion', 'NPC_Hero', 'REGION_Vampire_Cave')
    game.event('CameraEvent', 'ENGINE_GAME', 'Vampire Cave: Vampire')
    game.ends('DIALOG_Vampire', 'NPC_Vampire')
    game.event('NpcScriptFrameFinished', 'NPC_Vampire', 'Vampire kills boy')
    game.kill('NPC_Vampire')
    return not game.scenes() and FREE in game.event('MonologueEvent', 'ENGINE_GAME', 'MONO_Vampire_Boy Ends')


def p17(game):
    game.event('NpcEntersRegion', 'NPC_Hero', 'REGION_church')
    game.event('NpcScriptFrameFinished', 'NPC_ghost_church', 'ghost church appear')
    if not game.launched('Father Danos still lives') or 'Kill(NPC_Father_Danos)' not in game.timer('Father Danos still lives'):
        return False
    # No death to report here: the game does that only for deaths in a fight.
    game.event('NpcScriptFrameFinished', 'NPC_Father_Theofolus', 'theofolus run away')
    game.timer('theofolus to library')
    return not game.scenes()


def elrath(game):
    game.event('NpcSees', 'NPC_Hero', 'NPC_Dr_Elrath')
    assert game.scenes() == {71}
    game.event('MonologueEvent', 'ENGINE_GAME', 'Dr Elrath talks to Soldier Quarantined Area Ends')


def p18(game):
    elrath(game)
    started = game.launched('Dr Elrath still here')
    game.timer('Dr Elrath still here')
    return started and not game.scenes()


def p18_outside(game):
    elrath(game)
    game.event('ObjectOpened', 'OBJECT_door_elrath_house')
    return not game.scenes()


def p18_talk(game):
    """His goal is ended while he still talks"""
    game.event('NpcSees', 'NPC_Hero', 'NPC_Dr_Elrath')
    game.event('ObjectOpened', 'OBJECT_door_elrath_house')
    return not game.scenes() and FREE in game.event('MonologueEvent', 'ENGINE_GAME', 'Dr Elrath talks to Soldier Quarantined Area Ends')


def p18_soldier(game):
    elrath(game)
    game.event('AlignmentChanged', 'NPC_Soldier_Quarentined_Area', 'NPC_Hero', 0)
    return not game.scenes()


def p15(game):
    game.switch('george_player_knows_george_is_killed')
    game.kill('NPC_Tutamun_2')
    return game.on('george_murder_solved') and game.on('george_player_knows_he_was_a_drug_addict')


def p15_later(game):
    game.kill('NPC_Tutamun_2')
    game.switch('george_player_knows_george_is_killed')
    game.talk('NPC_Mardaneus')
    return game.on('george_murder_solved') and game.on('george_player_knows_he_was_a_drug_addict')


def p19(game):
    game.kill('NPC_Dragon_Worshipper_General')
    return 'Drop(NPC_Rak_Sheen, OBJECT_Z_Dragon_Armor_Heart)' in game.kill('NPC_Rak_Sheen')


def r9(game):
    calls = game.kill('NPC_Pedro')
    return calls[-1:] == ['Drop(NPC_Pedro, OBJECT_Z_Broken_Wheel_Scroll124)'] and 'PutObjectInInventory(NPC_Pedro, OBJECT_Z_Broken_Wheel_Scroll124)' in calls


def finished(game, number):
    return f'SetQuestLogState(ENGINE_GAME, {number}, 3)' in game.log


def p20(game):
    game.switch('caravan_has_clue1')
    game.switch('caravan_got_the_reward')
    game.switch('caravan_quest_end')
    return finished(game, 132) and finished(game, 134)


def p20_later(game):
    """The note from the cave comes after the end. A quest he does not have is not completed"""
    game.switch('caravan_quest_end')
    early = finished(game, 132)
    game.switch('caravan_has_clue1')
    return not early and finished(game, 132)


def p22(game):
    game.switch('elrath_player_knows_about_cellar')
    game.switch('elrath_is_arrested')
    return finished(game, 23)


def r10(game):
    game.switch('pierce_told_about_wine')
    game.kill('NPC_Mpenzak')
    game.event('NpcGetsObject', 'NPC_Hero', 'OBJECT_Z_Summoner_Wine')
    return finished(game, 185)


CHEST = 'SetObjectVisibility(OBJECT_Z_Verdistis_Hero_House_Chest, {})'


def rent(game):
    game.switch('trevor_hero_rents_a_house', 'DIALOG_Trevor')
    game.ends('DIALOG_Trevor', 'NPC_Trevor')


def leave(game):
    game.event('NpcEntersRegion', 'NPC_Hero', 'REGION_Verdistis_Hero_House')
    return game.event('NpcLeavesRegion', 'NPC_Hero', 'REGION_Verdistis_Hero_House')


def p27(game):
    rent(game)
    game.hour(725)
    leave(game)
    assert CHEST.format(0) in game.log, 'the first month has to end'
    rent(game)
    game.log.clear()
    game.hour(30)
    leave(game)
    return CHEST.format(0) not in game.log


def p27_pause(game):
    """He comes back for a second month long after the first one"""
    rent(game)
    game.hour(725)
    leave(game)
    game.hour(800)
    rent(game)
    game.log.clear()
    game.hour(700)
    leave(game)
    return CHEST.format(0) not in game.log


def p27_buys(game):
    """After a month he buys the house"""
    rent(game)
    game.hour(725)
    leave(game)
    game.switch('trevor_hero_buys_a_house', 'DIALOG_Trevor')
    game.ends('DIALOG_Trevor', 'NPC_Trevor')
    game.log.clear()
    game.hour(800)
    leave(game)
    return CHEST.format(0) not in game.log


def p27_ends(game):
    """The second month ends as well"""
    rent(game)
    game.hour(725)
    leave(game)
    rent(game)
    game.log.clear()
    game.hour(725)
    leave(game)
    return CHEST.format(0) in game.log


def p27_inn(game):
    """A room at the inn does not end the month in the house"""
    game.event('MonologueEvent', 'ENGINE_GAME', 'MONO_Iliana Ends')
    game.hour(600)
    rent(game)
    game.log.clear()
    game.hour(200)
    leave(game)
    return CHEST.format(0) not in game.log


def again(game, region):
    game.event('NpcEntersRegion', 'NPC_Hero', region)


# What has happened in the saved game, and what helps after that. For P27 the first part is only the month before, the error comes with the next rent.
SAVED = {
    'r1': (r1, lambda game: again(game, 'REGION_PU_Exit') or game.scenes() == {262}),
    'r1_ragon': (r1_ragon, lambda game: again(game, 'REGION_PU_Exit') or game.scenes() == {262}),
    'p3': (p3, lambda game: game.ends('DIALOG_Kelp_Dunatrim', 'NPC_Kelp_Dunatrim') and False or p3_smith(game)),
    'r2': (lambda game: guild(game, 12000) or game.ends('DIALOG_Rob', 'NPC_Rob') and False,
           lambda game: (game.talk('NPC_Rob') or True) and game.on(LOW) and game.on(ENOUGH) and not game.on(HIGH)),
    'p5': (p5, lambda game: again(game, 'REGION_Talking_Tree') or 'SetObjectVisibility(OBJECT_Z_Summoner_Stick_True2, 1)' in game.log),
    'p5_plant': (p5_plant, lambda game: again(game, 'REGION_Talking_Tree') or 'SetObjectVisibility(OBJECT_Z_Alchemy_Plant7, 1)' in game.log),
    'r3': (r3, lambda game: (game.talk('NPC_Malcolm') or True) and game.on('maria_is_killed')),
    'p15': (p15, lambda game: (game.talk('NPC_Mardaneus') or True) and game.on('george_murder_solved')),
    'p20': (p20, lambda game: (game.hour(1) or True) and finished(game, 132) and finished(game, 134)),
    'p22': (p22, lambda game: (game.hour(1) or True) and finished(game, 23)),
    'p27': (lambda game: rent(game) or game.hour(725) or leave(game),
            lambda game: rent(game) or game.log.clear() or game.hour(30) or leave(game) and False or CHEST.format(0) not in game.log),
    # A room at the inn, taken with the logic before, whose date the house uses as well
    'p27_inn': (lambda game: game.event('MonologueEvent', 'ENGINE_GAME', 'MONO_Iliana Ends') and False or game.hour(600),
                lambda game: rent(game) or game.log.clear() or game.hour(200) or leave(game) and False or CHEST.format(0) not in game.log)}
# These are right before as well and only must not get worse.
ALWAYS = {'r2_honest', 'p27_ends'}
TESTS = {name: test for name, test in list(globals().items()) if name[0] in 'rp' and name[1:2].isdigit() and callable(test)}


def play(name, path):
    game = Game(path)
    try:
        return bool(TESTS[name](game)) and not game.errors
    finally:
        game.close()


def play_saved(name, before, now):
    first, then = SAVED[name]
    with tempfile.TemporaryDirectory() as folder:
        file = pathlib.Path(folder) / 'story.000'
        old = Game(before)
        assert not first(old), 'the error did not show'
        old.save(file)
        old.close()
        game = Game(file)
        game.inventory, game.counters, game.clock = old.inventory, old.counters, getattr(old, 'clock', 11)
        game.merge(now)
        try:
            return bool(then(game)) and not game.errors
        finally:
            game.close()


def main():
    what, before, now, *chosen = sys.argv[1:]
    chosen = {name.lower() for name in chosen}
    names = [name for name in (SAVED if what == 'saved' else TESTS) if not chosen or name.split('_')[0] in chosen]
    bad = 0
    with concurrent.futures.ProcessPoolExecutor(6) as pool:
        if what == 'saved':
            runs = [(name, {'goes on in a saved game': pool.submit(play_saved, name, before, now)}) for name in names]
        else:
            runs = [(name, {'before': pool.submit(play, name, before), 'now': pool.submit(play, name, now)}) for name in names]
        for name, run in runs:
            found = {key: one.exception() or one.result() for key, one in run.items()}
            fine = all(value is (key != 'before' or name in ALWAYS) for key, value in found.items())
            bad += not fine
            print('ok  ' if fine else 'BAD ', name.ljust(14), ', '.join(f'{key}: {value!r}' for key, value in found.items()), flush=True)
    print(f'{len(names)} tests, {bad} bad')
    return bad


if __name__ == '__main__':
    sys.exit(__doc__ if len(sys.argv) < 4 or sys.argv[1] not in ('rules', 'saved') else main())
