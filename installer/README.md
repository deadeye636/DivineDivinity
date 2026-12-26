# Setup

One program for the player: `DivineDivinityHD-Setup.exe`. It makes a copy of the installed game and puts the renderer into the copy.

```powershell
pwsh -NoProfile -File installer/build.ps1 -Version 0.1.1     # builds the renderer and build/installer/DivineDivinityHD-Setup.exe
```

## What it does

1. It looks for the game in the registry entries of GOG. Any other folder can be chosen.
2. It checks `div.exe` and `slash4.dll` by their SHA-256. Only the unchanged version 1.0.0.62 is accepted, because the renderer changes this one in memory.
3. It copies the game into a new folder, about 2.5 GB. The uninstaller and the shortcut of GOG are left out: both point to the installed game, and running that uninstaller would remove it.
4. In the copy it replaces `slash4.dll`, keeps the original as `slash_original.dll`, lets `div.exe` use 4 GB of addresses, and writes the configuration.
5. If wanted, it notes the folder with HD packs and puts a shortcut on the desktop.

The installed game is only read. A folder that is not empty is refused, unless this program made the copy in it. Then it updates the copy and keeps settings and saved games. If copying stops, the next
try continues in the same folder. Until it is done, the file `dd_setup.unfinished` marks the folder. To remove everything, delete the folder of the copy. The saved games of the copy are in there.

No rights of an administrator are needed. The program is not signed, so Windows may warn before the first start.

## Without the window

`DivineDivinityHD-Setup.exe /from <game> /to <copy> [/packs <folder>] [/noshortcut]` returns 0 if all went well, 1 with a message in the console if not. An update needs only `/to`.

## Tested on 2026-12-26

Installing, starting the copy, updating, going on after a stop. Refused as intended: a folder without the game, a target inside the game, a folder with other files, the CD version, one of our copies as source, a
folder without packs. The files of the installed game were the same before and after. Not tested: a computer where GOG has registered the game, a full disk, a user name with letters outside of the code page.
