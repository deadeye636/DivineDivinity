# ADR 0001: Technical approach

Status: **accepted** on 2026-12-22. The maintainer had chosen option B on 2026-12-19 on the condition that the
renderer can recognise individual images (E1). The trace confirmed this.

**Evidence:** In the [trace](../original-engine.md#trace-in-the-running-game-measured), all floor tiles and 82 % of the
world sprites could be matched to a bank and index. The rest of the world is almost entirely roof tiles, which need their own method.

## Question

Where do we start in order to bring 4K textures, modern effects and a free zoom into the game?

## Options

| | A: existing wrapper | B: our own renderer as a plugin | C: build on OpenDivine |
|---|---|---|---|
| Idea | cnc-ddraw or dgVoodoo2 with shaders | our own 32-bit DLL in place of a `slash*.dll` | extend the engine in Go |
| Game fully playable | yes | yes, the logic stays in the original | no, combat, dialogues and saving are missing |
| 4K textures | no, the output is scaled | yes; figures need their own compositing of the layers | yes |
| Fixed view | yes, through the internal resolution | yes | yes |
| Zoom | only enlarging the finished image | yes; further out through a larger internal resolution, untested above 1600×1200 | yes, already present |
| Effects | only on the whole image | with the light and layers of the scene | free |
| Main risk | does not reach the goal | undocumented C++ interface, 32-bit address space | a great deal of missing game logic |
| License | depends on the wrapper | free to choose without GPL code | GPL-3.0 |
| Effort | low | high, mainly the analysis of the interface | highest until it is playable |

## Decision

Option B. It keeps the complete game and starts at a point that the original provides for interchangeable
renderers. Mods that only change game data should also keep working. Option A serves as a comparison and for
playing in the meantime.

The user interface remains open: only 22.5 % of its images have a bank and index, the game composes another 27 % from two
images, and half are unknown. This does not endanger the approach, because
unknown images can be drawn in the original resolution.

The HD textures are created in our own format by bank and index. They therefore fit both B and C, and the
work on them is not lost if the approach changes.

## Consequences of B

- The DLL must be 32-bit because `div.exe` is. Textures therefore belong in graphics memory and must
  not be held completely in the address space of the game.
- The renderer only receives image pointers. It looks up bank and index in the tables of the game; roofs and
  composed images need their own recognition.
- For some effects the game edits the frame buffer itself. The renderer probably has to provide it for that and carry the
  result over into the 4K image.
- Addresses and vtables depend on the game version. We recognise supported versions by their hash.
- Language and graphics API are still to be chosen. C++ and Direct3D 11 are the obvious choice, because the interface consists of
  C++ objects with vtables.
