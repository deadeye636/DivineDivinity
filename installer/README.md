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
5. Unless the marks are taken away, it adds the [quest fixes](../docs/quest-fixes.md) of the last official patch, which the GOG version does not have, and [repairs of our own](../docs/quest-fixes.md#our-own-repairs) for 20 errors the patch left in. The repairs have a mark of their own and need the fixes. Both also work for games that are already saved, but a game saved with them keeps them when they are taken out later. An update brings the quest fixes of earlier setups up to date.

Started again, it offers **Update** and **Remove**. An update keeps settings and saved games. Remove puts the six files and the quests back and deletes everything of ours, including the settings of the renderer.
Saved games stay. In `config.div` only the size of the picture is put back, so other settings of the game are kept. A `div.exe` or `slash4.dll` that GOG has updated in the meantime is left alone. Both are put
back only if their SHA-256 is right, and if something stops Remove, it can be pressed again.

If GOG repairs the game, the renderer may be gone. Then start the setup and press Update.

`configtool.exe`, which comes with the game, is not needed, and it is best left alone. The setup has already chosen the right renderer, the fourth one (`slash4.dll`). With another one the game loads a renderer of the original, without zoom, HD textures and effects.
The resolution there is only the size of the picture inside the game; the picture on the screen always has the size of the monitor or of the [window](../renderer/README.md#window). Change zoom and window in the game with Ctrl+Z.
If something was changed in `configtool.exe`, start the setup and press Update. It sets the renderer and the size again.

No rights of an administrator are needed. If Windows does not allow changes in the folder of the game, use a copy. The program is not signed, so Windows may warn before the first start.

### Sharper videos (optional)

The game has four videos with 640×480 pixels. The renderer enlarges them to the height of the monitor, and it plays larger ones as well. The mod [HD/4K Experience](https://www.moddb.com/mods/stixsworldhds-hd4k-experience) offers
the same four in 720p, 1080p and 4K. It is made by someone else and has no license, so it is not part of the setup.

1. Install the renderer first. Without it, larger videos may crash the game.
2. Open the folder of the game, and in it the folder `static`. Copy `larian.bik`, `kz.bik`, `scene1.bik` and `scene2.bik` to a safe place.
3. Download the mod in the size of your monitor and unpack it. The 4K version takes 2.6 GB.
4. Copy its four files into `static` and replace the old ones.

"View Intro" in the main menu shows whether it worked. To go back, copy the saved files into `static` again. Do this before you remove the renderer too, because Remove does not touch the videos.

The 4K version is made for 16:9 and shows about a quarter less at the top and bottom than the original. Its 60 pictures per second need a fairly quick processor. If the picture jerks, take a smaller size.

### More options

- **Use a copy** and leave the installed game as it is. The copy takes about 2.5 GB. The uninstaller and the shortcut of GOG are left out, because both point to the installed game. If copying stops, the next
  try continues in the same folder; the file `dd_setup.unfinished` marks it until then. To remove a copy, delete its folder. Its saved games are in there.
- **Folder with the HD packs**, for those who have [created the HD textures](../docs/create-hd-textures.md).

## Without the window

| Command | |
|---|---|
| `DivineDivinityHD-Setup.exe /into <game> [/packs <folder>] [/quests \| /noquests] [/repairs \| /norepairs]` | install or update |
| `DivineDivinityHD-Setup.exe /remove <game>` | remove |
| `DivineDivinityHD-Setup.exe /from <game> /to <copy> [/packs <folder>] [/quests \| /noquests] [/repairs \| /norepairs] [/noshortcut]` | install into a copy; an update of it needs only `/to` |

Full paths are needed. The quest fixes are put in unless `/noquests` is given, and our own repairs with them unless `/norepairs` is given; an update keeps the last choice. Without the fixes, `/repairs` does nothing. It returns 0 if all went well, 1 with a message in the console if not, and 2 for an unknown option.

## Tested

Into the installed game, English and German (2026-12-29): installing, updating, going on after a stop, removing. Afterwards every file was the same as before (`test/check_direct.py`), except `sinfo.000`, which the game itself writes. While the game runs, the setup refuses to change it.

Into a copy (2026-12-26): installing, starting the copy, updating, going on after a stop. Refused as intended: a folder without the game, a target inside the game, a folder with other files, the CD version, one of our copies as source, a
folder without packs. Not tested: a computer where GOG has registered the game, a full disk, a user name with letters outside of the code page.
