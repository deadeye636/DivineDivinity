# Divine Divinity: modernization

This project runs *Divine Divinity* (Larian Studios, 2002) on current computers at full monitor resolution, with textures upscaled four times and an
adjustable zoom. The original program still runs the game. Only the part that puts the picture on the screen is replaced.

> **Hobby and test project, no liability.** Everything here is provided as is, without any warranty. Nobody is liable for damage, lost savegames or anything
> else that comes from using it. Work on a copy of the game. The code and the documentation were written with Claude Opus 5.6.

The original is on the left, HD on the right, both at 200 % zoom and 1920×1200:

![Mage in a cellar next to an archway](docs/images/cellar.jpg)
![Bed in a cellar](docs/images/bed.jpg)
![Figure next to a bare tree](docs/images/tree.jpg)

## What works

| Area | State on 2026-12-26 |
|---|---|
| Resolution | Full monitor resolution; the visible part of the world stays the same as in the original |
| Zoom | 50 to 200 % with Ctrl and the mouse wheel, or in the window that opens with Ctrl+Z |
| HD textures | Floor, objects, roofs, animations, player figures with their equipment, the images and the texts of the interface. Can be switched in the game, with adjustable detail |
| Interface | Bar, windows and texts from 60 to 125 % of the usual size |
| Effects | Torches, candles and spells light up their surroundings, and that light flickers faintly; shadows have soft edges, the speed of flames is adjustable; fog drifts and rain is visible; ponds move, fires throw sparks, lamps bring out the relief of what they light, the colours follow the time of day. Each can be switched off |
| Motion | Pictures between the ticks of the game: 60 per second while walking instead of 40, with the same speed of the game |
| Settings | Window with Ctrl+Z: picture, effects, keys |
| Shortcuts | ESC closes the topmost window, the space bar empties an open container |
| Cheats | Window with Ctrl+H: freeze values, attributes, level, gold, items, skills and spells, teleport, weather. Off by default |
| Languages | English (GOG), German with the texts and voices of the German CD version |

The settings (Ctrl+Z), with the pages for the picture and the effects:

![Settings window](docs/images/settings.jpg)

The cheats (Ctrl+H), with the list of skills and spells on the right:

![Cheat window](docs/images/cheats.jpg)

Nobody has played the game through in full screen yet.
On a laptop with an RTX 3050 Ti (4 GB) it runs at 30 to 39 frames per second in 3840×2400, and at 53 to 60 in 1920×1200, depending on the place.
In 3840×2400 the copy to the integrated graphics that drives the screen of this laptop is the limit.

## Setup

You need Windows and your own copy of the game in the GOG version 1.0.0.62. The renderer does not work with other versions.

Download the setup program from the [releases](https://github.com/deadeye636/DivineDivinity/releases). It makes a copy of the installed game and puts the renderer in there
([details](installer/README.md)). The release does not contain HD textures.

To work on the project, you also need Visual Studio with C++:

1. Copy the installed game to `game/original`, and make a second copy in `game/work`.
2. Run `pwsh -NoProfile -File renderer/build.ps1 -Install`; add `-Cheats` for the cheat window.
3. Start `div.exe` in `game/work`.

Without HD packs the game runs with its original textures and all effects. The packs, about 50 GB together, are calculated from your own copy of the game
([guide](tools/textures/README.md)); how players could get them more easily is [open](docs/adr/0002-distribution-of-the-hd-packs.md). The German version is described [with the renderer](renderer/README.md#german-version).

## Where to find what

| Place | Content |
|---|---|
| [specs/](specs/README.md) | What gets built, roadmap and decisions |
| [renderer/](renderer/README.md) | The renderer: building, use, settings, measurements |
| [installer/](installer/README.md) | The setup program for players |
| [tools/textures/](tools/textures/README.md) | Upscaling textures and building packs |
| [docs/](docs/README.md) | What is known about the game, its formats and related projects |
| [scripts/](scripts/README.md) | Helper scripts |
| [AGENT.md](AGENT.md) | Rules for AI agents, useful for people too |

## License and rights

Code and documentation are free to use under the [MIT license](LICENSE).

The game and its graphics belong to Larian Studios. This is an unofficial project without any connection to them. The repository contains no game files and no
textures. The only exception are the screenshots on this page, which the MIT license does not cover.
