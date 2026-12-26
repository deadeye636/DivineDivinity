# Creating the HD textures

The textures are enlarged four times from the graphics of your own copy of the game. Everything runs on your computer. The graphics belong to Larian Studios. Whether and how a finished texture pack may be distributed is not settled yet. So please keep the result to yourself.

The renderer works without these textures too. Then the game shows its original ones, with zoom and all effects.

## What you need

- *Divine Divinity* from GOG, version 1.0.0.62
- Windows with an Nvidia graphics card with at least 4 GB of memory
- About 45 GB of free space for the world, and roughly 120 GB with the player figures. When the packs are built, the folder `assets/hd/sheets` can be deleted; about 50 GB stay
- [PowerShell 7](https://learn.microsoft.com/powershell/scripting/install/installing-powershell-on-windows) and [uv](https://docs.astral.sh/uv/getting-started/installation/), which fetches Python and everything else by itself
- [ComfyUI](https://github.com/comfyanonymous/ComfyUI), the portable version for Windows
- Two models, put into `ComfyUI/models/upscale_models` with exactly these names:
  - `4x_foolhardy_Remacri.pth` ([Remacri](https://openmodeldb.info/models/4x-Remacri))
  - `4x_NMKD-Superscale-SP_178000_G.pth` ([NMKD Superscale](https://openmodeldb.info/models/4x-NMKD-Superscale))

It takes long. On a small card such as an RTX 3050 Ti the world runs for many hours and the player figures for several days. You can stop at any time and go on later.

## Steps

1. Download this repository and copy the installed game into the folder `game/original` in it, so that `game/original/div.exe` exists.

2. Open PowerShell 7 in the folder of the repository and start the run. `<comfyui>` is the folder that contains `python_embeded`:

   ```powershell
   pwsh -NoProfile -File tools/textures/resume.ps1 -ComfyDir <comfyui>
   ```

   It works in the background and names the file with the progress. After a restart of the computer, the same command goes on where it stopped. Run it again to see how far it is.

3. If you want the player figures as well, let the first run finish, keep ComfyUI running and start:

   ```powershell
   $with = '--with','lzallright','--with','numpy','--with','pillow','--with','scipy'
   uv run --no-project @with python tools/textures/full_run.py prepare heroes
   uv run --no-project @with python tools/textures/full_run.py upscale heroes
   ```

4. Build the texture packs. This needs no graphics card:

   ```powershell
   $with = '--with','lzallright','--with','numpy','--with','pillow','--with','scipy','--with','etcpak','--with','texture2ddecoder'
   uv run --no-project @with python tools/textures/pack.py build
   uv run --no-project @with python tools/textures/pack.py build heroes     # only after step 3
   ```

   The packs are in `assets/hd/packs`.

5. Start the [setup program](../installer/README.md), open "More options" and choose the folder `assets/hd/packs` as folder for the HD packs. This also works if the renderer is already installed: settings and saved games stay.

In the game, Ctrl+Z switches between the original and the HD textures. A pack that is missing does no harm, those pictures stay original.

More about the tools is in [tools/textures](../tools/textures/README.md).
