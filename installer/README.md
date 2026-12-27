# Setup

One program for the player: `DivineDivinityHD-Setup.exe`. It puts the renderer into the installed game, brings a new version, and takes the renderer out again.

![Setup with the folder of the game and the button Install](../docs/images/setup.png)

```powershell
pwsh -NoProfile -File installer/build.ps1     # builds the renderer and build/installer/DivineDivinityHD-Setup.exe
```

The version is in the file `VERSION` in the main folder. The setup carries it in its properties, and the renderer shows it in the main menu.

## What it does

1. It looks for the game in the registry entries of GOG. Any other folder can be chosen.
2. It checks `div.exe` and `slash4.dll` by their SHA-256. Only the unchanged version 1.0.0.62 is accepted, because the renderer changes this one in memory.
3. It saves the six files it changes in the folder `dd_backup` in the game: `div.exe`, `slash4.dll`, `config.div`, `init.cfg`, `slashed.cfg` and `slashed-software.cfg`.
4. It replaces `slash4.dll`, keeps the original as `slash_original.dll`, lets `div.exe` use 4 GB of addresses, and writes the configuration. In `sinfo.000` it notes that the last run ended well, else the game would ask.
5. Unless the mark is taken away, it adds the [quest fixes](../docs/quest-fixes.md) of the last official patch, which the GOG version does not have. They also work for games that are already saved.

Started again, it offers **Update** and **Remove**. An update keeps settings and saved games. Remove puts the six files and the quests back and deletes everything of ours, including the settings of the renderer.
Saved games stay. In `config.div` only the size of the picture is put back, so other settings of the game are kept. A `div.exe` or `slash4.dll` that GOG has updated in the meantime is left alone. Both are put
back only if their SHA-256 is right, and if something stops Remove, it can be pressed again.

If GOG repairs the game, the renderer may be gone. Then start the setup and press Update.

No rights of an administrator are needed. If Windows does not allow changes in the folder of the game, use a copy. The program is not signed, so Windows may warn before the first start.

### More options

- **Use a copy** and leave the installed game as it is. The copy takes about 2.5 GB. The uninstaller and the shortcut of GOG are left out, because both point to the installed game. If copying stops, the next
  try continues in the same folder; the file `dd_setup.unfinished` marks it until then. To remove a copy, delete its folder. Its saved games are in there.
- **Folder with the HD packs**, for those who have [created the HD textures](../docs/create-hd-textures.md).

## Without the window

| Command | |
|---|---|
| `DivineDivinityHD-Setup.exe /into <game> [/packs <folder>] [/quests \| /noquests]` | install or update |
| `DivineDivinityHD-Setup.exe /remove <game>` | remove |
| `DivineDivinityHD-Setup.exe /from <game> /to <copy> [/packs <folder>] [/quests \| /noquests] [/noshortcut]` | install into a copy; an update of it needs only `/to` |

Full paths are needed. The quest fixes are put in unless `/noquests` is given; an update keeps the last choice. It returns 0 if all went well, 1 with a message in the console if not, and 2 for an unknown option.

## Tested on 2026-12-26

Into the installed game: installing, updating, going on after a stop, removing. Afterwards every file was the same as before (`test/check_direct.py`). While the game runs, the setup refuses to change it.

Into a copy: installing, starting the copy, updating, going on after a stop. Refused as intended: a folder without the game, a target inside the game, a folder with other files, the CD version, one of our copies as source, a
folder without packs. Not tested: a computer where GOG has registered the game, a full disk, a user name with letters outside of the code page.
