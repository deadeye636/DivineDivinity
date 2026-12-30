# Documentation

| File | Content |
|---|---|
| [create-hd-textures.md](create-hd-textures.md) | Guide: create the HD textures from your own copy of the game |
| [sources.md](sources.md) | Third-party projects, wrappers and mods with license and use |
| [original-engine.md](original-engine.md) | Renderer, graphics formats and lighting of the original |
| [quest-fixes.md](quest-fixes.md) | Quest fixes in the setup: those of the patch from 2003 that the GOG version does not have, and our own repairs |
| [quest-errors.md](quest-errors.md) | Quest errors the last patch left in, their causes, and which of them we repair |
| [hd-pack-format.md](hd-pack-format.md) | File format of the HD packs |
| [images/](images/) | Screenshots for the README |
| [adr/0001-technical-approach.md](adr/0001-technical-approach.md) | Decision: original engine with our own renderer |

## Terms

- **World pixel**: a pixel of the original graphics. Game logic, sprite anchors and collision use it.
- **Output pixel**: a pixel of the monitor.
- **View**: the visible area of the world in world pixels.
- **Zoom**: factor of the player on the view; 1.0 is the original view.
- **Asset factor**: resolution of an HD image compared to the original, for example 4×. Never changes the size in the world.

This folder holds what is known. What is to be built is in [specs/](../specs/README.md).
