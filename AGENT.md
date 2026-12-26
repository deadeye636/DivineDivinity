# AGENT.md: Divine Divinity, modernization

Shared instructions for all AI agents. `CLAUDE.md` includes this file; maintain the rules only here.

## Goal

*Divine Divinity* (Larian, 2002) on current hardware, with 4K textures and modern effects.

Fixed requirements:

1. The visible part of the world stays the same size. A higher resolution brings more pixels, not more world.
2. The player sets the zoom, for example in a menu, closer and further away.
3. Textures are upscaled for 4K, locally with ComfyUI.
4. Modern effects are added.

## State

Our own renderer (`renderer/`) shows the picture of the original at monitor resolution; nobody has played it by hand in full screen yet. Zoom and HD textures for
floor, objects, roofs, animations, player figures, the interface and the map in the journal are there, and so are all planned effects, a settings window and a [setup](installer/README.md). The chosen way is the original
engine with our own renderer as a plugin (`docs/adr/0001-technical-approach.md`), accepted on 2026-12-22. Every milestone needs its own go from the maintainer.
Decisions and roadmap: `specs/README.md`.

## Where to find what

| Question | File |
|---|---|
| What gets built, in which order? | `specs/README.md` and the specs there |
| How does the original work (renderer, formats)? | `docs/original-engine.md` |
| How is the renderer built and tested? | `renderer/README.md` |
| How are the HD packs structured? | `docs/hd-pack-format.md` |
| How does a player install it? | `installer/README.md` |
| Which related projects exist, and what may be used? | `docs/sources.md` |
| Why was something decided this way? | `docs/adr/` |

## Hard rules

- **No game files in the repository**, not even unpacked or upscaled images, or images as test data. The only exception are a few screenshots for the README in
  `docs/images/`. The game lives in `game/`, everything derived from it in `assets/`; both are ignored.
- **`game/original/` (GOG) and `game/original_cd/` (CD, German) are read-only**, and so is `game/mods/`.
  Start, patch and test only in the copies `game/work/` (English) and `game/work_de/` (German).
- **Do not copy code from other projects** without checking the license in `docs/sources.md`. OpenDivine is GPL-3.0, divproxy AGPL-3.0; no license was found for
  DivEdit and ADDM. This project uses the MIT license and stays free of GPL code (E3).
- **Do not download or start other people's binaries without asking** (wrappers, mods, patches).
- **No new ComfyUI models or nodes** without a go from the maintainer.
- **No personal data**: no names, mail addresses, host names or absolute local paths in files, commits and issues. Use placeholders such as `<project-root>`.

## Knowledge

- Statements from the OpenDivine `re_docs` are findings of others from disassembly. Until checked against our own version of the game, mark them as "according to OpenDivine".
  Verified findings get the version and the SHA-256 of the file.
- Addresses in `div.exe` hold for exactly one version. They do not hold for the CD version (0.9.9.989).
- New findings go into `docs/original-engine.md` in the same step. Correct what is wrong there.

## Terms

- **World pixel**: a pixel of the original graphics. Game logic, sprite anchors and collision use it.
- **Output pixel**: a pixel of the monitor.
- **View**: the visible area of the world in world pixels.
- **Zoom**: factor of the player on the view; 1.0 is the original view.
- **Asset factor**: resolution of an HD image compared to the original, for example 4×. Never changes the size in the world.

## Conventions

- Everything in the repository is English: code, comments, output, file names, documentation, commits and issues.
- Texts of our own windows exist in English and German (`tr` in `panel_window.h`). German appears in the German game.
- Conventional Commits, only when the maintainer asks for a commit.
- Open points keep their ID (E1, E2 …). Check off what is done, do not delete it.
- An image is always named by **bank and index** (`CPacked.2/17`), never by a name alone.

## Test environment

- Windows 11, 16:10 monitor with 3840×2400, so not the usual 16:9.
- Laptop with an integrated GPU and an RTX 3050 Ti with 4 GB of memory. That limits upscaling.
- **The laptop is not the measure for performance** (2026-12-25): it copies every picture to the graphics that drives the screen, over a slow link, and throttles when
  warm. Compare steps with each other (`gpu_times`, see `renderer/README.md`), and do not lower quality because of its frame rate.
- ComfyUI in `<comfyui>`, with Remacri, UltraSharp and NMKD Superscale (4× each).
- Game version: GOG 1.0.0.62, English. Hashes are in `docs/original-engine.md`.
