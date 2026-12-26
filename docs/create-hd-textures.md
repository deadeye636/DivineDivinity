# Creating the HD textures

The textures are enlarged four times from the graphics of your own copy of the game. Everything runs on your computer. The graphics belong to Larian Studios. Whether and how a finished texture pack may be distributed is not settled yet. So please keep the result to yourself.

The renderer works without these textures too. Then the game shows its original ones, with zoom and all effects.

## What you need

- *Divine Divinity* from GOG, version 1.0.0.62
- Windows with an Nvidia graphics card with at least 4 GB of memory
- About 45 GB of free space for the world, and roughly 120 GB with the player figures. When everything is finished, the folder `sheets` beside the packs can be deleted; about 50 GB stay
- [ComfyUI](https://docs.comfy.org/installation/comfyui_portable_windows), the portable version for Windows
- Two models, [Remacri](https://openmodeldb.info/models/4x-Remacri) and [NMKD Superscale](https://openmodeldb.info/models/4x-NMKD-Superscale)

It takes long. On a small card such as an RTX 3050 Ti the world runs for many hours and the player figures for several days. You can stop at any time and go on later.

## Step by step

1. **Get the tools.** Open the [main page of the project](https://github.com/deadeye636/DivineDivinity), press "Code", then "Download ZIP", and unpack the file.

2. **Open the window.** Start `create-hd-textures.cmd` in the unpacked folder. The first start takes a few minutes, because it fetches Python and a few packages with the tool [uv](https://docs.astral.sh/uv/). If uv is
   missing, it offers to install it.

3. **Fill in the four points.** Each one shows a green mark when it is right.

   ![Window for creating the textures while it works](images/create-textures.png)

   - *Installed game*: found by itself if GOG installed it, otherwise choose the folder.
   - *ComfyUI*: "Get it" opens the page. Download the portable version, unpack it, and choose the folder that contains `python_embeded`.
   - *Models*: "Open pages" opens the pages of both models. Download them, then choose the two files with "Add files". The window recognizes them and puts them where they belong.
   - *Folder for the textures*: any folder on a disk with enough space.

4. **Decide on the player figures.** The world alone is much quicker. The figures can be added later: set the mark and press Start again.

5. **Press Start.** Pause finishes the current sheet and stops. Start goes on from there, also after a restart of the computer. The computer does not go to standby while it works.

6. **Press "Use in the game"** when the packs are written. The renderer has to be [installed](../installer/README.md) for that, and the folder with the textures has to stay where it is. The world can be used as soon as it is
   finished, while the figures are still running.

In the game, Ctrl+Z switches between the original and the HD textures. A pack that is missing does no harm, those pictures stay original.

When everything is finished, `%LOCALAPPDATA%\DivineDivinityHD` with the packages of the window can be deleted as well.

## If something goes wrong

- **The work stops with a message.** It names the reason and the file with the details. Start tries again and keeps what is finished.
- **The first start fails.** A virus scanner may hold new files for a moment. Start `create-hd-textures.cmd` again.
- **ComfyUI does not start.** Start it once by itself with `run_nvidia_gpu.bat` in its folder; it says what is missing, often a newer driver for the graphics card.
- **"Use in the game" finds no renderer.** Install it with the setup first, then press the button again.

## In the console

The window runs the same tools. They can also be started by hand, in PowerShell 7 and in the folder of the repository, and go on where the window stopped if `DD_HD_DIR` names the same folder as the window. Without it they work in `assets/hd`, which is also what the window suggests. For this, copy the game to `game/original`, and put the models into
`ComfyUI/models/upscale_models` as `4x_foolhardy_Remacri.pth` and `4x_NMKD-Superscale-SP_178000_G.pth`.

```powershell
pwsh -NoProfile -File tools/textures/resume.ps1 -ComfyDir <comfyui>      # in the background; again: shows how far it is

$with = '--with','lzallright','--with','numpy','--with','pillow','--with','scipy','--with','etcpak','--with','texture2ddecoder'
uv run --no-project @with python tools/textures/full_run.py prepare heroes   # player figures, only if wanted
uv run --no-project @with python tools/textures/full_run.py upscale heroes
uv run --no-project @with python tools/textures/pack.py build
uv run --no-project @with python tools/textures/pack.py build heroes
```

`<comfyui>` is the folder that contains `python_embeded`. The packs are in `assets/hd/packs`; the setup takes this folder under "More options". `DD_GAME_DIR` names another folder for the game.

The finer map for the journal is not part of the window, see [Finer maps](../tools/textures/README.md#finer-maps).

More about the tools is in [tools/textures](../tools/textures/README.md).
