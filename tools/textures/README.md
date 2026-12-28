# Texture tools

To create the textures for playing, follow the [guide](../../docs/create-hd-textures.md). This page describes the tools in detail.
`DD_GAME_DIR` and `DD_HD_DIR` name another folder for the game (instead of `game/original`) and for the results (instead of `assets/hd`).

| File | Purpose |
|---|---|
| `banks.py` | Reads images and animations from the image banks. It rejects the glow masks with `flags = 9`. |
| `heroes.py` | Reads the layers of the player characters from `static/heroes` and checks them (`check`) |
| `roofs.py` | Reads the roofs and assembles them from their tiles |
| `images.py` | Shared by probe and full run: margins, straightened slants, masks |
| `full_run.py` | Full run over all images |
| `cut.py` | Cuts the finished sheets into textures with an outline |
| `pack.py` | Writes the HD packs ([format](../../docs/hd-pack-format.md)) |
| `check_packs.py` | Checks finished packs: table, position and image content of a sample |
| `samples.py` | Samples: original next to the result from the pack |
| `resume.ps1` | Starts the full run or resumes it |
| `window.py` | Window for players that runs all steps, started by `create-hd-textures.cmd` in the main folder |
| `scene.py` | Rebuilds a traced frame from floor tiles and sprites |
| `world.py` | Reads the floor of the game world and finds the most typical surroundings for each floor piece |
| `walls.py` | Finds usual neighbors of wall parts and straightens slanted surfaces |
| `probe.py` | Texture probe: create sheets for ComfyUI, cut up and compare results |
| `menu.py` | Draws what lies behind the logo of the main menu |
| `journal.py` | Draws the stone behind the journal |
| `compare.html` | Template of the comparison page |

```powershell
$with = '--with','lzallright','--with','numpy','--with','pillow','--with','scipy'
uv run --no-project @with python tools/textures/probe.py prepare cellar
# upload assets/probe/cellar/work/dd_probe_*.png to ComfyUI, run the two workflow_*.json files,
# copy the outputs per model to assets/probe/cellar/raw/<model>/
uv run --no-project @with python tools/textures/probe.py finish cellar
```

Scenes: `house` (house wall with figure) and `cellar` (cellar). Then open `assets/probe/compare/index.html`. The probe needs the trace from
`local/traces/2026-12-22-gog-1600x1200`. Everything under `assets/` comes from the game and stays local.

## Full run

Start it, and resume it after any interruption (restart, crash, stopped), always with the same command:

```powershell
pwsh -NoProfile -File tools/textures/resume.ps1 -ComfyDir <comfyui>
```

It starts ComfyUI if it is not running, prepares missing sheets and computes everything that has no result yet, in the
background. If a run is already active, it only shows the status. At most the sheet being worked on is lost.

- Progress: last line of the newest file `assets/hd/logs/upscale-*.log`
- Stop after the current sheet: `New-Item assets/hd/STOP`

The computer does not go to standby while the run is computing. ComfyUI keeps running afterwards and must be stopped by
hand. Do not change margins, packing or slants during the run: finished results would no longer match
their sheets.

Anyone who changes the method checks it on finished sheets. The command recomputes them, reports the deviation and puts the new
image in `assets/hd/compare`; the finished sheets stay unchanged:

```powershell
uv run --no-project --with lzallright --with numpy --with pillow --with scipy python tools/textures/full_run.py compare bank1 1000 1050
```

### Figures on a second computer

The figure layers (`surfA` to `wizmE`) are only included when named; `heroes` stands for all of them. They were computed on 2026-12-24
under Linux on a Radeon RX 6950 XT. That computer holds a copy of `tools/textures` along with `game/original/static/heroes`, and everything
runs on that computer itself: `full_run.py` needs the output folder of ComfyUI, so it does not work over the network.

- ComfyUI 0.19.3 with PyTorch 2.11 for ROCm 7.2, the same model files as on the first computer. Two sheets from bank 1 deviate by 0.01 of 255
  on average from those of the first computer.
- Two ComfyUI instances (ports 8188 and 8189, only `127.0.0.1`) share the card, because one alone uses only about 60%
  of it. `COMFY_URL` selects the instance. Each run gets its own groups, otherwise both compute the same sheets.
- They are systemd user services: `dd-comfyui`, `dd-comfyui2`, `dd-figures1`, `dd-figures2`. They do not start by themselves after a restart
  of the computer:

```bash
systemctl --user start dd-figures1 dd-figures2     # start or resume, also starts ComfyUI
systemctl --user stop dd-figures1 dd-figures2 dd-comfyui dd-comfyui2     # stop immediately, frees the card
tail -n 1 assets/hd/logs/figures?.log              # progress
```

## Building and viewing packs

This needs no GPU and may run alongside the full run. Packs whose sheets, settings
and method have not changed are skipped; otherwise the whole pack is rebuilt. `pack.py` does not compare the code: anyone who changes something that alters the
textures raises the number of the affected packs in `METHODS`.

```powershell
$with = '--with','lzallright','--with','numpy','--with','pillow','--with','scipy','--with','etcpak','--with','texture2ddecoder'
uv run --no-project @with python tools/textures/pack.py build
uv run --no-project @with python tools/textures/check_packs.py
uv run --no-project @with python tools/textures/samples.py sheet bank0 worst
uv run --no-project @with python tools/textures/samples.py scene 5399 560 620 480 270
uv run --no-project @with python tools/textures/samples.py roof 73 780 840 360 220
```

`build bank5 floor` builds only the named packs; `heroes` stands for all figure layers, also next to other names. `stamp` declares existing packs up to date
without rebuilding them. This is only correct after a change to the comparison itself, most recently on 2026-12-25. The 30 figure packs on the
second computer still need this step once the new code is there. Next to each pack is a CSV with the color deviation per image; based on it,
`samples.py` picks the most conspicuous ones with `worst` (mean) or `local` (worst spot). The images are placed in
`assets/hd/samples/`.

## Finer maps

`maps.py` upscales the finest map of the journal, 4096×8192 pixels for each of the five maps, with the same models as the textures. It makes
levels with twice and four times the resolution for the [zoom of the map](../../renderer/README.md#map-in-the-journal). The run works in 1,063 blocks,
empty ones are left out. On 2026-12-25 all of them took
18 minutes on the RX 6950 XT with two runs side by side; the RTX 3050 Ti needs around 13 seconds per block, so about four hours. The finished blocks take 2.3 GB, the map
files 1.8 GB. ComfyUI must be running for `upscale`; a file `assets/hd/maps/stop` ends it after the current block, and the next start
continues. `upscale 0 1` works on these maps only, so two runs can share a card as described for the
[figures](#figures-on-a-second-computer). Another computer needs `tools/textures` and `game/original/dat/automap_*_4096.*`, and gives back `assets/hd/maps/blocks`.

```powershell
$with = '--with','lzallright','--with','numpy','--with','pillow','--with','scipy'
uv run --no-project @with python tools/textures/maps.py upscale
uv run --no-project @with python tools/textures/maps.py pack
uv run --no-project @with python tools/textures/maps.py install work
```

## Background behind the logo

On wide screens the renderer enlarges the picture of the main menu (`CPacked.12/1338`), but not its logo ([renderer](../../renderer/README.md#wide-screens)). `menu.py` draws the forest that shows where the logo was. It needs ComfyUI
with the checkpoint `DreamShaper8_pruned.safetensors` (Stable Diffusion 1.5) besides the two models for enlarging.

```powershell
uv run --no-project @with python tools/textures/menu.py mask        # what counts as logo and what is drawn anew, assets/hd/menu/mask.png
uv run --no-project @with python tools/textures/menu.py draw 6      # drafts 1 to 6: shown_*.png as in the game at 16:9, scene_*.png without the logo
uv run --no-project @with python tools/textures/menu.py finish 3    # enlarges draft 3 and writes both files to renderer/src
```

Between the letters the model has less freedom, so that trunks go on. The file in `renderer/src` holds only what the model has drawn. Its soft border resembles the original, because there it has to fit;
farther out there are smeared colours. `finish` needs the draft from `draw`, or a single one from `draft 3`.

## Stone behind the journal

On wide screens the journal (`CPacked.12/0`, `1` and `2`) and the bar of the map (`1381` to `1383`) lie on new stone ([renderer](../../renderer/README.md#wide-screens)). `journal.py` draws it. It needs ComfyUI with the same models as `menu.py`,
except for `mask`.

```powershell
uv run --no-project @with python tools/textures/journal.py mask        # writes journal-masks.png and prints the table for journal.cpp
uv run --no-project @with python tools/textures/journal.py draw 4      # drafts 1 to 4: shown_*.png with the parchment, in assets/hd/journal
uv run --no-project @with python tools/textures/journal.py finish 1    # enlarges draft 1 and writes journal-stone.jpg
```

The model starts from pieces of the old stone that are laid together anew, with 60 % freedom. Brightness and shadows follow the page. Stone that only went on beside the page was tried first: the model did not meet its structure, and the seam showed.
