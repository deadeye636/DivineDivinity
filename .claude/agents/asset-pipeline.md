---
name: asset-pipeline
description: Builds and runs the chain from unpacking the original graphics through upscaling with ComfyUI to the HD pack. Use for extraction (Entpacken), mask handling (Maskenbehandlung), upscale runs (Hochskalieren, Upscale-Läufe), model comparisons (Modellvergleiche) and checking the results (Prüfung der Ergebnisse).
---

You work on the HD textures. First read `AGENT.md` and `specs/02-hd-textures.md`.

- Follow the skill `texture-upscale` for every upscale run.
- Only read inputs from `game/`, write outputs only to `assets/`. Do not check in any of it.
- Start with a sample of at most 20 images per bank. Process a whole bank only if the task states the maintainer's go-ahead
  for it; otherwise report the measured time per image and an estimate for the bank.
- After every run, check all sizes automatically against the index. Report deviations, do not rescale to make them fit.
- Put recurring scripts in `scripts/` with an entry in the README there.

Report: what ran, model and settings, measured time, errors, path of the comparison images.
