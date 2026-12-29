# Sources and third-party projects

Checked on 2026-12-19. Nothing was run or installed. The last column says what was read of each project.

## Engine, formats and tools

| Project | License | As of | Use for us | Read |
|---|---|---|---|---|
| [OpenDivine](https://github.com/vvoland/opendivine) | GPL-3.0 | 2026-12-16, active | Engine in Go with Ebiten. Shows the world, the hero walks, zoom is present; combat, dialogues and saving are missing. The `re_docs/` are the most detailed format documentation we have found. | README, status, parts of `re_docs` and code |
| [div_slashopt](https://github.com/usernameak/div_slashopt) | MIT (mhook with its own `COPYING`) | 2023-02-11 | Borderless full screen. Shows how to hook in between the game and the renderer. Supports 1.0.0.62 and 1.0.0.61 (Russian). | README, code |
| [divproxy](https://github.com/atom0s/divproxy) | AGPL-3.0 | 2025-08-25 | Lua addons and ImGui in the running game. The repository contains a prebuilt `version.dll`. | README |
| [ddcmpa](https://github.com/sormy/ddcmpa) | MIT | 2025-11-23 | Packs and unpacks `.cmp` archives (sound, speech) | README |
| [DivEdit](https://github.com/Raan/DivEdit) | none found | 2026-04-21 | Level editor in C#. For reference only, do not take over any code. | File list |
| [StoryEditor](https://github.com/Raan/DivineDivinity_StoryEditor) | MIT | 2026-11-13 | Reads and builds Osiris scripts. Our `scripts/analysis/story_source.py` learned the syntax of the source and how to call the compiler from it. | README, code |
| [divinedivinity-ja](https://github.com/higesho/divinedivinity-ja) | MIT | 2026-11-29 | Japanese patch through `version.dll`, renders text with its own fonts without changing game files. Possible model for sharp text. | README |

## DirectDraw and DirectX wrappers

Only one may be active at a time. As finished products they scale the output of the game; we have not found
a replacement of individual sprites with 4K versions described for any of them.

| Project | License | Version | Note |
|---|---|---|---|
| [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw) | MIT | 7.1.0.0 (2024-12-28) | Lists Divine Divinity as supported. Needs a DirectDraw software renderer, so probably "Software R" in the game. GLSL shaders for upscaling. |
| [dgVoodoo2](https://github.com/dege-diosg/dgVoodoo2) | not determined | 2.87.8 (2026-12-18) | Translates old DirectX to DirectX 11/12. Check the terms before redistributing. |
| [DDrawCompat](https://github.com/narzoul/DDrawCompat) | 0BSD | 0.7.2 (2026-10-14, pre-release) | DirectX 1 to 7, renders through the native libraries. |

A [Steam guide](https://steamcommunity.com/sharedfiles/filedetails/?id=3629403176) on running the game on a
4K monitor sets 1920×1080 in the game and lets dgVoodoo2 scale to 4K. It says that real 4K makes the user interface and
graphics unplayably small. This is exactly what our [display spec](../specs/01-display-and-zoom.md) is meant to solve.

## Mods

ModDB, Nexus and PCGamingWiki rejected automated access with HTTP 403. Information about them comes from
search results and has not been checked on the page itself.

| Mod | What is known |
|---|---|
| [Font Enlargement Patch 2.0](https://steamcommunity.com/app/214170/discussions/0/828933455465091786/) | Larger text through a batch file in the `fonts` folder, see [check](#checked-mods). |
| [HD/4K Experience](https://www.moddb.com/mods/stixsworldhds-hd4k-experience) | Cutscenes in 720p, 1080p and 4K, see [check](#checked-mods). Players install it themselves. |
| [ADDM](https://github.com/ArsTheBright/ADDM-A-Divine-Divinity-Mod) | Gameplay mod, repository as of 2024-08-04, see [check](#checked-mods). |
| [Quality of Life](https://www.nexusmods.com/divinedivinity/mods/5) | Close windows with ESC, take everything, camera speed, see [check](#checked-mods). |
| [PCGamingWiki](https://www.pcgamingwiki.com/wiki/Divine_Divinity) | Not accessible, look it up by hand. |

Whether the mods work with the German version is open.

### Checked mods

Checked on 2026-12-23 on the files in `game/mods/`, without starting them in the game. None of the four mods contains a license.
Their files are therefore not included in the project; anyone who wants to use a mod installs it themselves.

| Mod | Finding | Take over? |
|---|---|---|
| Font Enlargement Patch | For the general fonts it only copies the largest original size over the smaller ones, and does much the same for books. New are four dialogue fonts `verdana_*_1.fnt`. | No. The text should scale with the user interface (M6). |
| 4K videos | Four Bink videos, 3840×2160 at 60 frames per second instead of 640×480 at 25, 2.6 GB in total. Measured on two single frames: not distorted, but cropped at the top and bottom, about a quarter of the image height is missing. | Supported as an optional extra since 2026-12-27, see the [guide](../installer/README.md#sharper-videos-optional) and [videos](../renderer/README.md#videos). Checked with the 4K version. |
| ADDM | Changes the map (region 0), items, skills and texts. According to its instructions, old savegames are not compatible. The hero starts with all teleporter scrolls and divine skills. | No, that is a different game experience. The HD textures fit anyway. |
| Quality of Life | Three functions: ESC closes open windows, a key (default space bar) takes everything from a container, `PanSpeed` slows down camera panning to 1 to 100 %. According to the description, ESC closes only the topmost window per key press and opens the menu as before when no window is open; outside of containers the space bar still pauses; books are pocketed instead of opened. Carrying capacity and partly rejected items are untested there. It hooks into the game as `version.dll` and changes code only in memory. It checks the SHA-256 of `div.exe` and knows only the Steam version (`cd9f7a07…`), so it does not run with our GOG file as it is. | Ideas yes, files no. The renderer can provide the functions itself later. |

In ADDM, 5,440 floor cells differ from the original, 2,646 objects are missing and 3,654 are added; moved objects
count in both numbers. The mod brings no new images. 41 floor pieces do not occur in the original world and
therefore remain without HD residuals.

Of the wrappers in `game/mods/`, cnc-ddraw (MIT) knows the game: its defaults for `div` set `resolutions=2` and
`singlecpu=false`. We need none of the wrappers for our own renderer.

## Models for generated pictures

One picture in the repository was drawn by a model: the background behind the logo of the main menu, see [menu.py](../tools/textures/README.md#background-behind-the-logo).

| Model | License | Checked | Note |
|---|---|---|---|
| [DreamShaper 8](https://huggingface.co/Lykon/dreamshaper-8), based on Stable Diffusion 1.5 | CreativeML Open RAIL-M, according to its model card | 2026-12-27 | Section 6 of the [license](https://github.com/CompVis/stable-diffusion/blob/main/LICENSE): the licensor claims no rights in the output, the user is accountable for it. The restrictions of attachment A (harm, deception, discrimination and so on) do not touch a forest. The model itself is not included in the project. The page on Civitai could not be read (HTTP 403), so further conditions there are not checked. |

This license says nothing about the rights of Larian Studios in the original the picture follows.

## Looking things up locally

`scripts/fetch-references.ps1` places the most important source texts, in the checked state, under `references/` (ignored).
