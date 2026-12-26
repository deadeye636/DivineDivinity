"""Window for players: creates the HD textures from their game and hands them to the renderer.

Runs the same steps as the console: full_run.py prepare, full_run.py upscale, pack.py build. All of them go on where they stopped.
Started by create-hd-textures.cmd. For a short test, `window.py bank9 bank10` works on these groups only."""
import ctypes
import hashlib
import http.client
import json
import os
import pathlib
import queue
import re
import shutil
import subprocess
import sys
import threading
import time
import tkinter as tk
import urllib.request
import webbrowser
import winreg
from tkinter import filedialog, messagebox, ttk

import heroes
import images
from full_run import GROUPS, URL

HERE = pathlib.Path(__file__).resolve().parent
PYTHON = pathlib.Path(sys.executable).with_name('python.exe')
CHOICES = pathlib.Path(os.environ['LOCALAPPDATA']) / 'DivineDivinityHD' / 'textures.json'
GAME_HASH = '404c957666db7d63c8b9181f8b62b445478c607777641cc225d23474d8e9cbf5'     # div.exe 1.0.0.62 of GOG
MODELS = {      # file name, SHA-256, page
    'Remacri': ('4x_foolhardy_Remacri.pth', 'e1a73bd89c2da1ae494774746398689048b5a892bd9653e146713f9df8bca86a',
                'https://openmodeldb.info/models/4x-Remacri'),
    'NMKD Superscale': ('4x_NMKD-Superscale-SP_178000_G.pth', '1d1b0078fe71446e0469d8d4df59e96baa80d83cda600d68237d655830821bcc',
                        'https://openmodeldb.info/models/4x-NMKD-Superscale')}
COMFY_PAGE = 'https://docs.comfy.org/installation/comfyui_portable_windows'
SPACE_WORLD, SPACE_ALL, SPACE_LEAST = 45, 120, 5       # GB; the least to go on with work that has begun
PROGRESS = re.compile(r'\s(\d+)/\d+  \S+ \S+\.png  .* left ([\d.]+) h$')     # full_run.py, a finished sheet
HIDDEN = subprocess.CREATE_NO_WINDOW
kernel32 = ctypes.WinDLL('kernel32', use_last_error=True)
GERMAN = kernel32.GetUserDefaultUILanguage() & 0x3ff == 7


def tr(english, german):
    return german if GERMAN else english


# --- what is there ------------------------------------------------------------------------------------------------

def is_game(folder):
    try:
        data = bytearray((folder / 'div.exe').read_bytes())
    except OSError:
        return False
    header = int.from_bytes(data[0x3c:0x40], 'little')
    if header + 24 > len(data):
        return False
    data[header + 22] &= ~0x20      # the renderer lets the program use 4 GB, nothing else changes
    return hashlib.sha256(data).hexdigest() == GAME_HASH


def find_game():
    try:
        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r'SOFTWARE\GOG.com\Games', 0, winreg.KEY_READ | winreg.KEY_WOW64_32KEY) as games:
            for i in range(winreg.QueryInfoKey(games)[0]):
                try:
                    with winreg.OpenKey(games, winreg.EnumKey(games, i)) as game:
                        folder = pathlib.Path(winreg.QueryValueEx(game, 'path')[0])
                except OSError:
                    continue
                if is_game(folder):
                    return folder
    except OSError:
        pass
    return images.GAME if is_game(images.GAME) else None


def has_renderer(folder):
    return bool(folder) and (folder / 'slash_original.dll').exists() and (folder / 'dd_renderer.ini').exists()


def is_comfy(folder):
    return (folder / 'python_embeded' / 'python.exe').exists() and (folder / 'ComfyUI' / 'main.py').exists()


def model_folder(comfy):
    return comfy / 'ComfyUI' / 'models' / 'upscale_models'


def comfy_answers():
    try:
        with urllib.request.urlopen(URL + '/system_stats', timeout=3):
            return True
    except (OSError, http.client.HTTPException):
        return False


def server_models():
    """The models the running ComfyUI knows. It may be another one than that of the chosen folder."""
    with urllib.request.urlopen(URL + '/object_info/UpscaleModelLoader', timeout=30) as answer:
        return json.load(answer)['UpscaleModelLoader']['input']['required']['model_name']


def sheets(folder, groups):
    """(finished, all) sheets of the groups."""
    finished = count = 0
    for group in groups:
        names = {p.name for p in (folder / 'sheets' / group).glob('?????*.png')}
        inputs = [name for name in names if name.endswith('_input.png')]
        count += len(inputs)
        finished += sum(name.replace('_input', '') in names for name in inputs)
    return finished, count


# --- the work -----------------------------------------------------------------------------------------------------

class Stopped(Exception):
    pass


class Work(threading.Thread):
    """All steps one after the other. Tells the window about them through `say(kind, value)`."""

    def __init__(self, game, comfy, out, parts, say):
        super().__init__(daemon=True)
        self.comfy, self.out, self.parts, self.say = comfy, out, parts, say
        self.environment = {**os.environ, 'DD_GAME_DIR': str(game), 'DD_HD_DIR': str(out), 'PYTHONIOENCODING': 'utf-8'}
        self.stopping, self.child, self.server, self.gentle = False, None, None, False
        self.lock = threading.Lock()
        self.last = self.trouble = ''

    def stop(self):
        with self.lock:
            self.stopping = True
            child = self.child
            if child and not self.gentle:
                self.end(child)
                return
        # The sheet that is under way gets finished. The run removes an old mark when it starts, so it may take a second one.
        while child and child.poll() is None:
            try:
                (self.out / 'STOP').touch()
            except OSError:
                pass    # the run is just removing it, or a virus scanner holds it
            time.sleep(1)

    @staticmethod
    def end(process):
        """Ends a program we started, with the ones it started itself."""
        subprocess.run(['taskkill', '/T', '/F', '/PID', str(process.pid)], capture_output=True, creationflags=HIDDEN)

    def tool(self, *arguments, each=lambda line: None, gentle=False):
        with self.lock:
            if self.stopping:
                raise Stopped
            self.gentle = gentle
            self.child = subprocess.Popen([PYTHON, '-u', *arguments], cwd=HERE, env=self.environment, text=True, encoding='utf-8', errors='replace',
                                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, creationflags=HIDDEN)
        self.trouble = ''
        try:
            with open(self.out / 'logs' / 'window.log', 'a', encoding='utf-8') as log:
                for line in self.child.stdout:
                    log.write(line)
                    log.flush()
                    if line.strip():
                        self.last = line.strip()
                        if 'rror' in line or '.png: ' in line:
                            self.trouble = self.last
                        each(self.last)
            code = self.child.wait()
        finally:
            with self.lock:
                child, self.child = self.child, None
            if child.poll() is None:
                self.end(child)
        if self.stopping:
            raise Stopped
        if code:
            raise RuntimeError(self.trouble or self.last)

    def start_server(self):
        if comfy_answers():
            self.check_server()
            return
        self.say('step', tr('Starting ComfyUI', 'ComfyUI wird gestartet'))
        self.say('part', 0)
        with open(self.out / 'logs' / 'comfyui.log', 'w', encoding='utf-8') as log:
            self.server = subprocess.Popen([self.comfy / 'python_embeded' / 'python.exe', '-s', r'ComfyUI\main.py', '--windows-standalone-build', '--disable-auto-launch'],
                                           cwd=self.comfy, stdout=log, stderr=subprocess.STDOUT, creationflags=HIDDEN)
        limit = time.time() + 300
        while not comfy_answers():
            if self.stopping:
                raise Stopped
            if self.server.poll() is not None or time.time() > limit:
                raise RuntimeError(tr('ComfyUI does not start. The reason is in ', 'ComfyUI startet nicht. Der Grund steht in ') + str(self.out / 'logs' / 'comfyui.log'))
            time.sleep(2)
        self.check_server()

    @staticmethod
    def check_server():
        known = json.dumps(server_models())
        missing = [name for name, (file, *_) in MODELS.items() if file not in known]
        if missing:
            raise RuntimeError(tr('The ComfyUI that is running does not have these models: ', 'Das laufende ComfyUI hat diese Modelle nicht: ') + ', '.join(missing))

    def run(self):
        news = 'done', None
        try:
            (self.out / 'logs').mkdir(parents=True, exist_ok=True)
            for name, groups, packs in self.parts:
                self.part(name, groups, packs)
        except Stopped:
            news = 'paused', None
        except Exception as error:      # whatever it is, the window has to know that the work is over
            news = 'failed', str(error) or type(error).__name__
        # Before the news: the window may close right after them.
        if self.server and self.server.poll() is None:
            self.end(self.server)
        self.say(*news)

    def part(self, name, groups, packs):
        # Finished, and the sheets deleted to save space: nothing to do again.
        if not any((self.out / 'sheets' / group).exists() for group in groups) and all((self.out / 'packs' / f'{pack}.ddhd').exists() for pack in packs):
            return
        seen = 0

        def count(line):
            nonlocal seen
            seen += ':' in line
            self.say('part', min(1, seen / total))

        total = len(groups)
        self.say('step', f'{name}: ' + tr('1 of 3, reading the pictures of the game', '1 von 3, Bilder des Spiels werden gelesen'))
        self.tool('full_run.py', 'prepare', *groups, each=count)

        finished, whole = sheets(self.out, groups)
        if finished < whole:
            self.start_server()
            self.say('step', f'{name}: ' + tr('2 of 3, enlarging', '2 von 3, Bilder werden vergrößert'))
            self.say('part', finished / whole)

            def sheet(line):
                if found := PROGRESS.search(line):
                    self.say('part', min(1, (finished + int(found[1])) / whole))
                    self.say('left', float(found[2]))

            self.tool('full_run.py', 'upscale', *groups, each=sheet, gentle=True)

        seen, total = 0, len(packs)
        self.say('step', f'{name}: ' + tr('3 of 3, writing the packs', '3 von 3, Pakete werden geschrieben'))
        self.say('part', 0)
        self.tool('pack.py', 'build', *packs, each=count)


# --- the window ---------------------------------------------------------------------------------------------------

class Window:
    def __init__(self, only):
        self.only = only        # groups for a short test
        self.work, self.closing, self.news = None, False, queue.Queue()
        try:
            kept = json.loads(CHOICES.read_text('utf-8'))
        except (OSError, ValueError):
            kept = {}
        ctypes.windll.shcore.SetProcessDpiAwareness(1)
        self.root = root = tk.Tk()
        root.title('Divine Divinity HD: ' + tr('create the textures', 'Texturen erstellen'))
        root.resizable(False, False)
        root.protocol('WM_DELETE_WINDOW', self.close)
        frame = ttk.Frame(root, padding=18)
        frame.grid()

        self.game = tk.StringVar(value=kept.get('game') or str(find_game() or ''))
        self.comfy = tk.StringVar(value=kept.get('comfy', ''))
        self.out = tk.StringVar(value=kept.get('out') or str(images.HD))
        self.figures = tk.BooleanVar(value=kept.get('figures', False))
        self.notes, self.controls = {}, []
        ttk.Label(frame, text=tr('Creates the HD textures from your own copy of the game. Everything runs on this computer and can be paused at any time.',
                                 'Erstellt die HD-Texturen aus deinem eigenen Spiel. Alles läuft auf diesem PC und lässt sich jederzeit anhalten.'), wraplength=620).grid(columnspan=3, sticky='w')
        self.row(frame, 1, 'game', tr('1. Installed game', '1. Installiertes Spiel'), self.game)
        self.row(frame, 4, 'comfy', '2. ComfyUI (portable)', self.comfy, (tr('Get it…', 'Herunterladen…'), lambda: webbrowser.open(COMFY_PAGE)))
        self.row(frame, 7, 'models', tr('3. Models', '3. Modelle'), None, (tr('Open pages…', 'Seiten öffnen…'), self.open_models), (tr('Add files…', 'Dateien wählen…'), self.add_models))
        self.row(frame, 9, 'out', tr('4. Folder for the textures', '4. Ordner für die Texturen'), self.out)
        check = ttk.Checkbutton(frame, variable=self.figures, command=self.check,
                                text=tr('Player figures as well (takes several days on a small graphics card)', 'Auch die Spielfiguren (dauert auf einer kleinen Grafikkarte mehrere Tage)'))
        check.grid(row=12, columnspan=3, sticky='w', pady=(10, 0))
        self.controls.append(check)

        ttk.Separator(frame).grid(row=13, columnspan=3, sticky='ew', pady=14)
        self.step = ttk.Label(frame, wraplength=620)
        self.step.grid(row=14, columnspan=3, sticky='w')
        self.bar = ttk.Progressbar(frame, length=620, maximum=1000)
        self.bar.grid(row=15, columnspan=3, sticky='ew', pady=6)
        self.left = ttk.Label(frame)
        self.left.grid(row=16, columnspan=3, sticky='w')
        buttons = ttk.Frame(frame)
        buttons.grid(row=17, columnspan=3, sticky='e', pady=(12, 0))
        self.use = ttk.Button(buttons, text=tr('Use in the game', 'Im Spiel verwenden'), command=self.use_packs, width=22)
        self.use.grid(row=0, column=0, padx=8)
        self.go = ttk.Button(buttons, text='Start', command=self.start, width=16)
        self.go.grid(row=0, column=1)
        for variable in (self.game, self.comfy, self.out):
            variable.trace_add('write', lambda *_: self.later())
        self.timer = None
        self.check()
        self.listen()

    def row(self, frame, at, name, label, variable, *buttons):
        ttk.Label(frame, text=label).grid(row=at, columnspan=3, sticky='w', pady=(10, 0))
        side = ttk.Frame(frame)
        if variable is None:
            side.grid(row=at, column=2, sticky='e', pady=(10, 0))
        else:
            field = ttk.Entry(frame, textvariable=variable, width=62)
            field.grid(row=at + 1, column=0, columnspan=2, sticky='ew')
            side.grid(row=at + 1, column=2, sticky='e')
            self.controls.append(field)
            buttons = ((tr('Choose…', 'Wählen…'), lambda: self.choose(variable)), *buttons)
        for i, (text, command) in enumerate(buttons):
            button = ttk.Button(side, text=text, command=command)
            button.grid(row=0, column=i, padx=(6, 0))
            self.controls.append(button)
        self.notes[name] = ttk.Label(frame, wraplength=620)
        self.notes[name].grid(row=at + 2 if variable else at + 1, columnspan=3, sticky='w')

    def choose(self, variable):
        folder = filedialog.askdirectory(initialdir=variable.get() or None)
        if folder:
            variable.set(str(pathlib.Path(folder)))

    def later(self):
        if self.timer:
            self.root.after_cancel(self.timer)
        self.timer = self.root.after(400, self.check)

    def note(self, name, good, text):
        self.notes[name].config(text=('✓ ' if good else '✗ ') + text, foreground='#2c6e2c' if good else '#a03020')
        return good

    def models(self):
        """The models that are missing in the folder of ComfyUI."""
        folder = model_folder(pathlib.Path(self.comfy.get()))
        return [name for name, (file, *_) in MODELS.items() if not (folder / file).exists()]

    def check(self):
        self.timer = None
        if self.work:
            return
        game, comfy, out = (pathlib.Path(v.get().strip()) for v in (self.game, self.comfy, self.out))
        good = self.note('game', is_game(game), tr('Version 1.0.0.62 of GOG', 'Version 1.0.0.62 von GOG')) or self.note(
            'game', False, tr('Choose the folder with div.exe of the GOG version 1.0.0.62.', 'Wähle den Ordner mit der div.exe der GOG-Version 1.0.0.62.'))
        there = self.note('comfy', is_comfy(comfy), tr('Found', 'Gefunden')) or self.note(
            'comfy', False, tr('Download the portable version, unpack it, and choose the folder that contains "python_embeded".',
                               'Lade die portable Version herunter, entpacke sie und wähle den Ordner, in dem „python_embeded“ liegt.'))
        missing = self.models() if there else list(MODELS)
        full = self.note('models', not missing, 'Remacri, NMKD Superscale') or self.note('models', False, tr('Missing: ', 'Es fehlen: ') + ', '.join(missing) + '. ' + tr(
            'Download them from their pages, then choose the files here.', 'Lade sie von ihren Seiten herunter und wähle die Dateien dann hier.'))
        needed = SPACE_ALL if self.figures.get() else SPACE_WORLD
        room = self.room(out)
        if (out / 'sheets').exists() or (out / 'packs').exists():
            needed = SPACE_LEAST        # nobody knows how much of it is there already
        fits = room is not None and room >= needed
        self.note('out', fits, tr('Choose a folder that can be written.', 'Wähle einen Ordner, in den geschrieben werden kann.') if room is None else
                  tr(f'{room} GB free, at least {needed} GB are needed', f'{room} GB frei, gebraucht werden mindestens {needed} GB'))
        self.go.config(state='normal' if good and there and full and fits else 'disabled')
        self.offer()

    def offer(self):
        ready = (pathlib.Path(self.out.get().strip()) / 'packs' / 'floor.ddhd').exists()
        self.use.config(state='normal' if ready else 'disabled')

    @staticmethod
    def room(folder):
        if not folder.is_absolute():
            return None
        while not folder.exists():
            if folder == folder.parent:
                return None
            folder = folder.parent
        return shutil.disk_usage(folder).free // 10 ** 9

    def open_models(self):
        for *_, page in MODELS.values():
            webbrowser.open(page)

    def add_models(self):
        comfy = pathlib.Path(self.comfy.get().strip())
        if not is_comfy(comfy):
            messagebox.showinfo(self.root.title(), tr('Choose the folder of ComfyUI first.', 'Wähle zuerst den Ordner von ComfyUI.'))
            return
        unknown = []
        for path in filedialog.askopenfilenames(filetypes=[(tr('Models', 'Modelle'), '*.pth *.safetensors'), ('*.*', '*.*')]):
            with open(path, 'rb') as f:
                digest = hashlib.file_digest(f, 'sha256').hexdigest()
            file = next((file for file, known, _ in MODELS.values() if known == digest), None)
            if not file:
                unknown.append(pathlib.Path(path).name)
            elif not (model_folder(comfy) / file).exists():
                target = model_folder(comfy) / file
                try:
                    target.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copyfile(path, target.with_suffix('.part'))
                    os.replace(target.with_suffix('.part'), target)
                except OSError as error:
                    messagebox.showwarning(self.root.title(), str(error))
        if unknown:
            messagebox.showwarning(self.root.title(), tr('These files are other models or damaged:\n', 'Diese Dateien sind andere Modelle oder beschädigt:\n') + '\n'.join(unknown))
        self.check()

    def parts(self):
        if self.only:
            return [('Test', self.only, ['bank0' if group in ('objects', 'slanted') else group for group in self.only])]
        world = ['floor', 'bank0', 'roofs', *(group for group in GROUPS if group.startswith('bank'))]
        parts = [(tr('World', 'Welt'), GROUPS, world)]
        if self.figures.get():
            parts.append((tr('Figures', 'Figuren'), heroes.NAMES, heroes.NAMES))
        return parts

    def start(self):
        if self.work:
            self.go.config(state='disabled')
            self.step.config(text=tr('Pausing, the current sheet is finished first', 'Wird angehalten, der aktuelle Bogen wird noch fertig'))
            threading.Thread(target=self.work.stop, daemon=True).start()
            return
        try:
            CHOICES.parent.mkdir(parents=True, exist_ok=True)
            CHOICES.write_text(json.dumps({'game': self.game.get().strip(), 'comfy': self.comfy.get().strip(), 'out': self.out.get().strip(), 'figures': self.figures.get()}), 'utf-8')
        except OSError:
            pass    # only a convenience
        for control in self.controls:
            control.config(state='disabled')
        self.go.config(text=tr('Pause', 'Anhalten'))
        kernel32.SetThreadExecutionState(0x80000001)    # no standby while it works
        self.work = Work(*(pathlib.Path(v.get().strip()) for v in (self.game, self.comfy, self.out)), self.parts(), lambda *news: self.news.put(news))
        self.work.start()

    def ended(self, text):
        kernel32.SetThreadExecutionState(0x80000000)
        self.work = None
        for control in self.controls:
            control.config(state='normal')
        self.go.config(text='Start')
        self.step.config(text=text)
        self.left.config(text='')
        self.check()
        if self.closing:
            self.root.destroy()

    def listen(self):
        while not self.news.empty():
            kind, value = self.news.get()
            if kind == 'step':
                self.step.config(text=value)
                self.left.config(text='')
                self.offer()    # the world may be finished while the figures go on
            elif kind == 'part':
                self.bar.config(value=1000 * value)
            elif kind == 'left':
                self.left.config(text=tr('About {} left for this step', 'Noch etwa {} für diesen Schritt').format(
                    f'{value:.0f} h' if value >= 2 else f'{max(1, value * 60):.0f} min'))
            elif kind == 'done':
                self.bar.config(value=1000)
                self.ended(tr('Finished. "Use in the game" hands the textures to the renderer.', 'Fertig. „Im Spiel verwenden“ gibt die Texturen an den Renderer weiter.'))
            elif kind == 'paused':
                self.ended(tr('Paused. Start goes on where it stopped.', 'Angehalten. Mit Start geht es an dieser Stelle weiter.'))
            elif kind == 'failed':
                self.ended(tr('Stopped by a problem, Start tries again: ', 'Durch ein Problem beendet, Start versucht es noch einmal: ') + value + '\n' +
                           tr('Details: ', 'Einzelheiten: ') + str(pathlib.Path(self.out.get().strip()) / 'logs' / 'window.log'))
            if self.closing and not self.work:
                return
        self.root.after(200, self.listen)

    def use_packs(self):
        packs = pathlib.Path(self.out.get().strip()) / 'packs'
        copy = pathlib.Path.home() / 'Games' / 'Divine Divinity HD'       # where the setup puts a copy
        target = next((folder for folder in (pathlib.Path(self.game.get().strip()), copy) if has_renderer(folder)), None)
        title = self.root.title()
        if not target:
            messagebox.showinfo(title, tr('The renderer is not installed in this game yet. Install it with DivineDivinityHD-Setup.exe, then press this button again.',
                                          'In diesem Spiel ist der Renderer noch nicht installiert. Installiere ihn mit DivineDivinityHD-Setup.exe und drücke diesen Knopf dann noch einmal.'))
            return
        try:
            str(packs).encode('mbcs', 'strict')
        except UnicodeEncodeError:
            messagebox.showwarning(title, tr('The old game does not know some characters in this path:\n', 'Das alte Spiel kennt einige Zeichen in diesem Pfad nicht:\n') + str(packs))
            return
        settings = str(target / 'dd_renderer.ini')
        if kernel32.WritePrivateProfileStringW('display', 'hd_path', str(packs), settings) and kernel32.WritePrivateProfileStringW('display', 'hd', '1', settings):
            messagebox.showinfo(title, tr('Done. The game shows the HD textures from its next start. The folder has to stay where it is:\n',
                                          'Fertig. Ab dem nächsten Start zeigt das Spiel die HD-Texturen. Der Ordner muss an seinem Platz bleiben:\n') + str(packs))
        else:
            messagebox.showwarning(title, tr('This file cannot be written:\n', 'Diese Datei lässt sich nicht schreiben:\n') + settings)

    def close(self):
        if not self.work:
            self.root.destroy()
        elif not self.closing and messagebox.askokcancel(self.root.title(), tr('Pause the work and close? Next time it goes on from here.', 'Arbeit anhalten und schließen? Beim nächsten Mal geht es hier weiter.')):
            if not self.work:       # finished while the question was open
                self.root.destroy()
                return
            self.closing = True
            self.start()


if __name__ == '__main__':
    guard = kernel32.CreateMutexW(None, 0, 'DivineDivinityHD.textures')
    if ctypes.get_last_error() == 183:   # it exists already
        ctypes.windll.user32.MessageBoxW(None, tr('The window is already open.', 'Das Fenster ist schon offen.'), 'Divine Divinity HD', 0x40)
    else:
        Window(sys.argv[1:]).root.mainloop()
