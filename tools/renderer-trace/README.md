# Renderer trace

Test DLL for milestone 1. It sits in front of the original renderer, passes on every call unchanged and counts
which images the game draws. For each image pointer it looks up bank and index in the tables of the game.

```powershell
pwsh -NoProfile -File tools/renderer-trace/build.ps1 -Install                            # build, 1024×768 in a window (wrong colors)
pwsh -NoProfile -File tools/renderer-trace/build.ps1 -Install -Width 1600 -Height 1200 -Fullscreen   # used for the measurement
pwsh -NoProfile -File tools/renderer-trace/run.ps1                                       # start the game
```

This requires a copy of `game/original` in `game/work`. Only `div.exe` 1.0.0.62 is supported.
If the game asks after a crash whether it should reset the configuration, choose "No".

Output in `game/work`, rewritten every 200 frames:

| File | Content |
|---|---|
| `trace_summary.txt` | Calls per vtable method and origin of the images |
| `trace_images.csv` | every recognised image with bank, index, size and number of draw calls |
| `trace_frame_<n>.csv` | all draw calls of a single frame, at most 40 files |

Origin: `bank` is matched directly, `composed` was built by the game from layers, `merged` from two images,
`unknown` could not be matched (with return address in `div.exe`), `none` means no image was passed.

`summarize_trace.py <folder> game/original` compares a trace with the index files and evaluates the unknown
images. The next start of the game overwrites the files in `game/work`; the trace from 2026-12-22 is therefore stored
locally under `local/traces/2026-12-22-gog-1600x1200` (not in Git).
