"""Installs into a throwaway copy of the game, updates, removes, and compares every file with the one before.

uv run --no-project python installer/test/check_direct.py <unchanged game> <empty folder for the test> [<story.000 of the setups 0.1.3 to 0.1.6>]
The setup has to be built already. The folder for the test stays and can be deleted afterwards."""
import hashlib
import pathlib
import shutil
import subprocess
import sys

SETUP = pathlib.Path(__file__).resolve().parents[2] / 'build' / 'installer' / 'DivineDivinityHD-Setup.exe'
CHANGED = {'div.exe', 'slash4.dll', 'config.div', 'slashed.cfg', 'slashed-software.cfg', 'init.cfg'}
STORY, OLD_STORY = 'main\\startup\\story.000', 'main\\startup\\story.dd_original'
FIXED = '52f193d36499280de3d933cddbf365e0532cb74a61c8f08cd9215a5e446a27f7'
PATCHED = '9e39303931fb1b5337d116d66a9b03bf24c060e28e6b7971662de5e6a7dd7df6'      # without our own repairs
EARLIER = '36b31655dda5c02323b4beca56ecf408726703c440ad9d79f7b38b5aace115a1'
STATE = 'sinfo.000'     # whether the last run ended well; the setup sets it


def hashes(folder):
    return {str(f.relative_to(folder)).lower(): hashlib.sha256(f.read_bytes()).hexdigest() for f in folder.rglob('*') if f.is_file()}


def setup(*arguments):
    return subprocess.run([SETUP, *map(str, arguments)]).returncode


def check(what, good):
    print('ok  ' if good else 'BAD ', what)
    check.failed |= not good


check.failed = False


def main():
    source, game = (pathlib.Path(p).resolve() for p in sys.argv[1:3])
    if not game.exists():
        shutil.copytree(source, game)
    before = hashes(game)

    def quests():
        return hashlib.sha256((game / STORY).read_bytes()).hexdigest()
    check('removing without an installation is refused', setup('/remove', game) == 1)
    check('install', setup('/into', game) == 0)
    after = hashes(game)
    check('only the expected files changed', {f for f in before if before[f] != after.get(f)} <= CHANGED | {STATE, STORY})
    check('quest fixes are in, the old file is kept', after[STORY] == FIXED and after.get(OLD_STORY) == before[STORY])
    check('taken out and put in again', setup('/into', game, '/noquests') == 0 and hashes(game / 'main')['startup\\story.000'] == before[STORY]
          and not (game / OLD_STORY).exists() and setup('/into', game, '/quests') == 0 and hashes(game / 'main')['startup\\story.000'] == FIXED)
    check('without our own repairs, an update keeps that, and with them again', setup('/into', game, '/norepairs') == 0 and setup('/into', game) == 0
          and quests() == PATCHED and hashes(game / 'main')['startup\\story.dd_original'] == before[STORY] and setup('/into', game, '/repairs') == 0 and quests() == FIXED)
    setup('/into', game, '/noquests')
    check('put in without our own repairs at once', setup('/into', game, '/quests', '/norepairs') == 0 and quests() == PATCHED and setup('/into', game, '/noquests') == 0
          and quests() == before[STORY] and setup('/into', game, '/quests', '/repairs') == 0 and quests() == FIXED)
    check('the backup holds the old files', all(after.get(f'dd_backup\\{f}') == before[f] for f in CHANGED if f in before))
    save = game / 'savegames' / 'test.sav'
    save.parent.mkdir(exist_ok=True)
    save.write_bytes(b'saved')
    settings = game / 'dd_renderer.ini'
    settings.write_text('[display]\nzoom_percent=130\n')
    check('update', setup('/into', game) == 0 and 'zoom_percent=130' in settings.read_text())
    # A game that was never started has no init.cfg yet. Then the backup notes that it was not there.
    check('the backup is still the old one', hashes(game / 'dd_backup') == {f: before[f] for f in CHANGED if f in before}
          | {f'{f}.absent': hashlib.sha256(b'').hexdigest() for f in CHANGED if f not in before})
    check('a copy of a changed game is refused', setup('/from', game, '/to', game.with_name(game.name + '_copy'), '/noshortcut') == 1)
    with open(game / 'div.exe', 'rb+'):     # stands for a running game
        check('refused while the game is in use', setup('/remove', game) == 1 and settings.exists())
    # An installation that stopped in the middle: our renderer is there, the settings are not.
    settings.unlink()
    check('going on after a stop', setup('/into', game) == 0 and hashes(game / 'dd_backup')['slash4.dll'] == before['slash4.dll'])
    # What a virus scanner or a stop may leave behind.
    (game / 'dd_backup' / 'div.exe').unlink()
    (game / 'dd_backup' / 'slash4.dll').write_bytes(b'')
    (game / 'dd_backup.old').mkdir()
    (game / 'dd_backup.old' / 'div.exe').write_bytes(b'half')
    (game / 'dd_backup.old' / 'of others.txt').write_bytes(b'stays')
    (game / 'dd_backup' / 'init.cfg').unlink(missing_ok=True)
    (game / 'config.div').unlink()
    check('remove, with a damaged backup and without config.div', setup('/remove', game) == 0)
    check('the programs are the old ones', all(hashlib.sha256((game / f).read_bytes()).hexdigest() == before[f] for f in ('div.exe', 'slash4.dll')))
    check('a copy onto the game itself is refused', setup('/from', game, '/to', game, '/noshortcut') == 1 and not (game / 'dd_backup').exists())
    (game / 'dd_backup.old' / 'of others.txt').unlink()
    (game / 'dd_backup.old').rmdir()
    if 'init.cfg' in before:
        shutil.copy(source / 'init.cfg', game)
    (game / 'config.div').rename(game / 'config.away')
    now = hashes(game)
    check('refused without config.div, nothing changed', setup('/into', game) == 1 and hashes(game) == now)
    (game / 'config.away').rename(game / 'config.div')
    story = (game / STORY).read_bytes()
    (game / STORY).write_bytes(story + b'mod')
    check('quests of a mod stay as they are', setup('/into', game) == 0 and (game / STORY).read_bytes() == story + b'mod' and setup('/remove', game) == 0
          and (game / STORY).read_bytes() == story + b'mod')
    (game / STORY).write_bytes(story)
    setup('/into', game, '/noquests')
    check('an update keeps the choice against the quest fixes', setup('/into', game) == 0 and (game / STORY).read_bytes() == story and setup('/remove', game) == 0)
    setup('/into', game)
    (game / OLD_STORY).write_bytes(b'damaged')
    check('the old quests come back without the saved file', setup('/remove', game) == 0 and (game / STORY).read_bytes() == story and not (game / OLD_STORY).exists())
    setup('/into', game, '/norepairs')
    (game / OLD_STORY).unlink()
    check('also if only the fixes of the patch are in', quests() == PATCHED and setup('/remove', game) == 0 and quests() == before[STORY])
    setup('/into', game)
    (game / STORY).unlink()
    check('and if the file of the quests is missing', setup('/remove', game) == 0 and (game / STORY).read_bytes() == story)
    setup('/into', game)
    (game / STORY).write_bytes(story)
    check('a repair by GOG in between does no harm', setup('/into', game) == 0 and hashes(game / 'main')['startup\\story.000'] == FIXED and setup('/remove', game) == 0)
    if len(sys.argv) > 3:
        earlier = pathlib.Path(sys.argv[3]).read_bytes()
        check('the earlier quest logic is the right one', hashlib.sha256(earlier).hexdigest() == EARLIER)

        def as_before(saved=story):
            setup('/into', game)
            (game / STORY).write_bytes(earlier)
            (game / OLD_STORY).write_bytes(saved)
        as_before()
        check('an update brings the earlier quest fixes up', setup('/into', game) == 0 and hashes(game / 'main')['startup\\story.000'] == FIXED
              and (game / OLD_STORY).read_bytes() == story and setup('/remove', game) == 0 and (game / STORY).read_bytes() == story)
        as_before()
        check('or only to those of the patch', setup('/into', game, '/norepairs') == 0 and quests() == PATCHED and setup('/remove', game) == 0 and quests() == before[STORY])
        as_before()
        check('remove takes the earlier ones out', setup('/remove', game) == 0 and (game / STORY).read_bytes() == story and not (game / OLD_STORY).exists())
        as_before(b'damaged')
        check('also with a damaged saved file', setup('/remove', game) == 0 and (game / STORY).read_bytes() == story)
        as_before()
        (game / OLD_STORY).unlink()
        check('an update without the saved file can still be removed', setup('/into', game) == 0 and hashes(game / 'main')['startup\\story.000'] == FIXED
              and setup('/remove', game) == 0 and (game / STORY).read_bytes() == story)
        as_before()
        check('an update can take the earlier ones out', setup('/into', game, '/noquests') == 0 and (game / STORY).read_bytes() == story and setup('/remove', game) == 0)
    check('install and remove once more', setup('/into', game) == 0 and setup('/remove', game) == 0)
    check('the saved game is still there', save.exists())
    save.unlink()
    last = hashes(game)
    for state in last, before:
        state.pop(STATE, None)      # the setup does not put it back, the game writes it at every start
    check('every file as before', last == before)
    for f in sorted(set(last) ^ set(before) | {f for f in before if before[f] != last.get(f)}):
        print('     differs:', f)
    sys.exit(check.failed)


main()
