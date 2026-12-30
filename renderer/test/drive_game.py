"""Drive the game in game/work from the command line, without taking the focus or the mouse. Needs build.ps1 -TestInput.
The environment variable DD_GAME names another folder in game/, work or work_de.

drive_game.py start                 start the game and wait for the main menu; the renderer ignores the real mouse and keyboard then, only the frame of the window obeys
drive_game.py click <x> <y>         left click at a pixel of the output
drive_game.py move <x> <y>          put the cursor there
drive_game.py drag <x> <y> <x> <y>    hold the left button from the first to the second place
drive_game.py key <virtual key>     press a key, for example 0x1B for escape
drive_game.py hold <virtual key>    press a key long enough to repeat
drive_game.py ctrl <letter>           press a letter together with Ctrl, for example T
drive_game.py zoom <steps>           Ctrl and mouse wheel, one step is 0.1, negative shows more of the world
drive_game.py panel                 open or close the settings window of the renderer
drive_game.py cheats                open or close the cheat window, needs build.ps1 -Cheats
drive_game.py type <text>             write into a field of our own windows, _ stands for a space, < for backspace
drive_game.py wheel <steps>           mouse wheel, positive is up
drive_game.py shot <file.png> [n]   save what the output shows, scaled by 1/n
drive_game.py stop                  close the game

Several commands can be chained with a comma as separate argument; "wait <seconds>" pauses between them."""
import ctypes
import ctypes.wintypes as w
import os
import pathlib
import subprocess
import sys
import time

WORK = pathlib.Path(__file__).resolve().parents[2] / 'game' / os.environ.get('DD_GAME', 'work')
LOG = WORK / 'dd_renderer.log'
PID = WORK / 'dd_test.pid'
if WORK.name not in ('work', 'work_de'):
    sys.exit('only the copies work and work_de may be started')
CURSOR, CAPTURE = 0x8000 + 0x3d1, 0x8000 + 0x3d2
user32 = ctypes.windll.user32
CALLBACK = ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)


def window():
    pid, found = int(PID.read_text()), []

    def check(handle, _):
        owner = w.DWORD()
        user32.GetWindowThreadProcessId(handle, ctypes.byref(owner))
        if owner.value == pid and user32.IsWindowVisible(handle) and not user32.GetWindow(handle, 4):   # not a question that belongs to it
            found.append(handle)
        return True
    user32.EnumWindows(CALLBACK(check), 0)
    return found[0] if found else None


def post(message, first, second):
    handle = window()
    if not handle:
        sys.exit('the game is not running')
    user32.PostMessageW(handle, message, first, second)


def captures():
    return [line.split(' saved as ')[1] for line in LOG.read_text().splitlines() if ' saved as ' in line] if LOG.exists() else []


def shot(limit):
    before = len(captures())
    post(CAPTURE, 0, 0)
    end = time.time() + limit
    while time.time() < end:
        done = captures()
        if len(done) > before:
            return WORK / done[-1]
        time.sleep(0.05)
    return None


def activate():
    post(0x1C, 1, 0)   # WM_ACTIVATEAPP
    post(0x06, 1, 0)   # WM_ACTIVATE


def start():
    # 1 in the second value means the last run crashed, and the game would ask what to do.
    (WORK / 'sinfo.000').write_bytes(bytes([1, 0, 0, 0, 2, 0, 0, 0]))
    LOG.unlink(missing_ok=True)
    PID.write_text(str(subprocess.Popen([str(WORK / 'div.exe')], cwd=WORK).pid))
    end, active = time.time() + 100, False
    while time.time() < end:
        time.sleep(1)
        if not window():
            continue
        if not active:   # once is enough
            activate()
            active = True
        # The menu redraws all the time, the loading screen only between two files.
        if all(shot(0.4) for _ in range(5)):
            print('ready')
            return
    print('not ready yet')


def place(x, y, buttons=0):
    position = int(y) << 16 | int(x)
    post(CURSOR, 1, position)
    time.sleep(0.15)
    post(0x200, buttons, position)
    return position


def click(x, y):
    position = place(x, y)
    time.sleep(0.15)
    post(0x201, 1, position)
    time.sleep(0.15)
    post(0x202, 0, position)


def drag(x, y, to_x, to_y):
    post(0x201, 1, place(x, y))
    for part in range(1, 11):
        time.sleep(0.1)
        position = place(int(x) + (int(to_x) - int(x)) * part // 10, int(y) + (int(to_y) - int(y)) * part // 10, 1)
    time.sleep(0.3)
    post(0x202, 0, position)


def key(code):
    post(0x100, int(code, 0), 1)
    time.sleep(0.1)
    post(0x101, int(code, 0), 1 | 3 << 30)


def hold(code):
    post(0x100, int(code, 0), 1)
    for _ in range(8):
        time.sleep(0.05)
        post(0x100, int(code, 0), 1 | 1 << 30)
    post(0x101, int(code, 0), 1 | 3 << 30)


def ctrl(letter):
    # A posted key does not change what GetKeyState says, so the game sees Ctrl held through a shared key state.
    ours, theirs = ctypes.windll.kernel32.GetCurrentThreadId(), user32.GetWindowThreadProcessId(window(), None)
    if not user32.AttachThreadInput(ours, theirs, True):
        sys.exit('no access to the keys of the game')
    before, held = (ctypes.c_ubyte * 256)(), (ctypes.c_ubyte * 256)()
    user32.GetKeyboardState(before)
    user32.GetKeyboardState(held)
    held[0x11] = 0x80
    user32.SetKeyboardState(held)
    code = ord(letter.upper())
    post(0x100, code, 1)
    post(0x102, code - 64, 1)
    time.sleep(0.3)
    post(0x101, code, 1 | 3 << 30)
    time.sleep(0.1)
    user32.SetKeyboardState(before)
    user32.AttachThreadInput(ours, theirs, False)


def zoom(steps):
    for _ in range(abs(int(steps))):
        post(0x20A, (120 if int(steps) > 0 else -120 & 0xffff) << 16 | 8, 0)
        time.sleep(0.1)


def write(text):
    for character in text.replace('_', ' ').replace('<', '\b'):
        key(str(ord(character.upper())))


def wheel(steps):
    for _ in range(abs(int(steps))):
        post(0x20A, (120 if int(steps) > 0 else -120 & 0xffff) << 16, 0)
        time.sleep(0.05)


def save(name, divisor='1'):
    from PIL import Image
    file = shot(20)
    if not file:
        sys.exit('no picture')
    with Image.open(file) as image:
        n = int(divisor)
        image.convert('RGB').resize((image.width // n, image.height // n), Image.LANCZOS).save(name)
    print(name)


def stop():
    post(0x10, 0, 0)
    for _ in range(60):
        if not window():
            print('closed')
            return
        time.sleep(0.25)
    print('still open')


COMMANDS = {'start': start, 'click': click, 'move': place, 'drag': drag, 'key': key, 'hold': hold, 'ctrl': ctrl, 'zoom': zoom, 'panel': lambda: post(0x8000 + 0x3d3, 0, 0), 'cheats': lambda: post(0x8000 + 0x3d3, 1, 0), 'type': write, 'wheel': wheel, 'shot': save, 'stop': stop,
            'wait': lambda seconds: time.sleep(float(seconds))}
arguments = sys.argv[1:]
if not arguments or arguments[0] not in COMMANDS:
    sys.exit(__doc__)
while arguments:
    end = arguments.index(',') if ',' in arguments else len(arguments)
    COMMANDS[arguments[0]](*arguments[1:end])
    arguments = arguments[end + 1:]
