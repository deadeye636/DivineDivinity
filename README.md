# Divine Divinity: modernization

This project runs *Divine Divinity* (Larian Studios, 2002) on current computers at full monitor resolution, with textures upscaled four times and an
adjustable zoom. The original program still runs the game. Only the part that puts the picture on the screen is replaced.

> **Hobby and test project, no liability.** Everything here is provided as is, without any warranty. Nobody is liable for damage, lost savegames or anything
> else that comes from using it. Keep a copy of your saved games. The code and the documentation were written with Claude Opus 5.6.

The original is on the left, HD on the right, both at 200 % zoom and 1920×1200:

![Mage in a cellar next to an archway](docs/images/cellar.jpg)
![Bed in a cellar](docs/images/bed.jpg)
![Figure next to a bare tree](docs/images/tree.jpg)

The effects, off on the left and on on the right, with HD textures on both sides and the usual strength of 50 %. Torches light up the wall around them and bring out its stones:

![Castle with torches at night](docs/images/effects-night.jpg)
![Torch from close up, with a spark](docs/images/effects-torch.jpg)

Rain with visible drops and drifting fog, and moving water in a pond:

![Garden behind a house in the rain](docs/images/effects-rain.jpg)
![Figure in a pond with frogs](docs/images/effects-pond.jpg)

The main menu fills the monitor, here at 16:9:

![Main menu](docs/images/menu.jpg)

So does the journal, on new stone:

![List of quests in the journal](docs/images/journal.jpg)

The window for trading shows several things side by side:

![Window for trading, two things side by side in the lists of player and merchant](docs/images/trade.jpg)

## Installing

You need Windows 11, a graphics card for Direct3D 11 and your own copy of the game from GOG, version 1.0.0.62. The renderer does not work with other versions. That includes the CD version from 2002, with or without a patch.

1. Download `DivineDivinityHD-Setup.exe` from the [releases](https://github.com/deadeye636/DivineDivinity/releases) and start it. It is not signed, so Windows may warn.
2. Press Install. If the setup does not find the game by itself, choose its folder.
3. Play. Ctrl+Z opens the settings.

![Setup with the folder of the game and the button Install](docs/images/setup.png)

Your saved games stay. Start the setup again to update or to remove the renderer; Remove puts the game back as it was ([details](installer/README.md)).

If you like, you can replace the videos of the game by [sharper ones](installer/README.md#sharper-videos-optional) in 720p, 1080p or 4K.

## HD textures

The download does not contain the HD textures shown above. Without them the game shows its original textures, with zoom and all effects.

Whether and how a finished texture pack may be distributed is not settled yet. Until then you can create the textures yourself from your own copy of the game, about 50 GB in all.
This takes many hours and can be paused at any time. The [guide](docs/create-hd-textures.md) explains the window step by step.

![Window for creating the textures while it works](docs/images/create-textures.png)

## What works

| Area | State on 2026-12-30 |
|---|---|
| Resolution | Full monitor resolution, or a window of 50 to 85 % of the monitor; the visible part of the world stays the same as in the original |
| Zoom | 50 to 200 % with Ctrl and the mouse wheel, or in the window that opens with Ctrl+Z |
| HD textures | Floor, objects, roofs, animations, player figures with their equipment, the images and the texts of the interface. Can be switched in the game, with adjustable detail |
| Interface | Bar, windows and texts from 60 to 125 % of the usual size |
| Trade | The window for trading, repair and identify is larger and shows about three times as many things at once. Its height can be set, and whether one, two or three things stand side by side |
| Wide screens | Main menu, loading screen, journal and the bar of the map fill the monitor; other pages such as the credits have soft sides instead of black bars |
| Videos | Fill the height of the monitor; larger ones in 720p, 1080p or 4K can be [added](installer/README.md#sharper-videos-optional) |
| Effects | Torches, candles and spells light up their surroundings, and that light flickers faintly; shadows have soft edges, the speed of flames is adjustable; fog drifts and rain is visible; ponds move, fires throw sparks, lamps bring out the relief of what they light, the colours follow the time of day, and dusk and dawn take three times as long. Each can be switched off |
| Motion | Pictures between the ticks of the game: 60 per second while walking instead of 40. The game keeps an even speed, which can be chosen; in the original it speeds up while the hero runs |
| Settings | Window with Ctrl+Z: picture, effects, keys, speed of the game, autosave, long dusk, a sign with the time of day. This window and the one for the cheats can be moved with the mouse |
| Autosave | Saves by itself every 1 to 999 minutes into three places of its own that take turns; during fights only if wanted. Off by default |
| Shortcuts | ESC closes the topmost window, the space bar empties an open container |
| Quests | Fixes of the last official patch that the GOG version does not have, such as for the final fight and the Merchants Guild, and repairs of 20 errors that were left in ([list](docs/quest-fixes.md)) |
| Cheats | Window with Ctrl+H: freeze values, no weight limit, attributes, points, level, gold, items, skills and spells, teleport, map, weather. Ctrl+T teleports to the mouse. Off by default |
| Languages | English and German. GOG also offers the game in French and Russian, but these have not been tried with the renderer |

The settings (Ctrl+Z), with the pages for the picture and the effects:

![Settings window](docs/images/settings.jpg)

The cheats (Ctrl+H), with the list of skills and spells on the right:

![Cheat window](docs/images/cheats.jpg)

## For developers

You need Visual Studio with C++ and the Windows SDK.

1. Copy the installed game to `game/original`, and make a second copy in `game/work`.
2. Run `pwsh -NoProfile -File renderer/build.ps1 -Install`; add `-Cheats` for the cheat window.
3. Start `div.exe` in `game/work`.

| Place | Content |
|---|---|
| [renderer/](renderer/README.md) | The renderer: building, use, settings, measurements, [German version](renderer/README.md#german-version) |
| [installer/](installer/README.md) | The setup program |
| [tools/textures/](tools/textures/README.md) | Upscaling textures and building packs |
| [docs/](docs/README.md) | What is known about the game, its formats and related projects |
| [specs/](specs/README.md) | Requirements and roadmap |
| [scripts/](scripts/README.md) | Helper scripts |

## License and rights

Code and documentation are free to use under the [MIT license](LICENSE).

The game and its graphics belong to Larian Studios. This is an unofficial project without any connection to them. The repository contains no game files and no
textures, with three exceptions that the MIT license does not cover: the screenshots on this page, the piece of forest behind the logo of the main menu (`renderer/src/menu-behind-logo.jpg` with its masks),
and the stone behind the journal (`renderer/src/journal-stone.jpg` with its masks). Forest and stone were drawn anew after the original. The logo, the parchment and all the rest come from your game.
