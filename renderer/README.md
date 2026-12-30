# Renderer

A custom 32-bit DLL for `div.exe` 1.0.0.62 that takes the place of `slash4.dll` in the game (milestone 3). It shows the game
image borderless at the full resolution of the monitor, or in a [window](#window), without enlarging the view.
This has been tested in a window at 1280×800, 1920×1200 and 3840×2400 and in full screen at 1920×1200.

For now the image is still drawn by the software renderer of the original. Instead of DirectDraw it gets our replica and
therefore writes to normal memory. Direct3D 11 scales the result up to the monitor. The compatibility mode for
16-bit colors, which the original needs on Windows 11, is no longer necessary.

| File | Content |
|---|---|
| `src/plugin.cpp` | entry point, window and conversion of the mouse position |
| `src/window_frame.cpp` | frame and place of the window, the question before it closes |
| `src/ddraw_shim.cpp` | the part of DirectDraw that `slash4.dll` uses |
| `src/layers.cpp` | zoom: draw world and interface separately |
| `src/text_images.cpp` | enlarge texts smoothly |
| `src/weather.cpp` | rain, time of day and water of the game |
| `src/dusk_light.cpp` | length of the dusk, storms during it, and the light of lamps, which is corrected |
| `src/motion.cpp` | even speed of the game, pictures between its ticks |
| `src/autosave.cpp` | saves the game every few minutes |
| `src/gpu_times.cpp` | test runs: time of the graphics card per step |
| `src/skin.cpp` | frames, buttons and letters of the game for our own windows |
| `src/main_menu.cpp` | main menu and loading screen on wide screens, version line |
| `src/saved_pictures.cpp` | pictures of saved games on the loading screen and in the list |
| `src/journal.cpp` | journal and bar of the map on wide screens |
| `src/trade_window.cpp` | larger window for trading |
| `src/pictures.cpp` | what they have in common: files built into the DLL, TGA files of the game, masks, the formats of the game and in HD |
| `src/videos.cpp` | takes the videos over from the Bink library |
| `src/map_zoom.cpp` | more zoom levels for the map in the journal |
| `src/window_parts.cpp` | notes what the game draws into the buffers of windows |
| `src/hd_images.cpp` | read HD packs, recognize images and figure layers of the game, load HD on demand |
| `src/hd_world.cpp` | draw the world with HD textures |
| `src/panel_window.cpp` | base of our own windows: frame, drawing, mouse and keyboard |
| `src/panel.cpp` | window for the settings: picture, effects, game |
| `src/cheat_panel.cpp` | window for the cheats |
| `src/cheats.cpp` | read and change values of the player character, wear, teleport, items |
| `src/landing.cpp` | finds a free place near the mouse for the teleport |
| `src/skills.cpp` | skills and spells of the player for the cheats |
| `src/game_windows.cpp` | shortcuts for the windows of the game: ESC, take everything |
| `src/flames.cpp` | slow down the pictures of flames |
| `src/patch.cpp` | redirect calls and methods in the running game |
| `src/presenter.cpp` | output with Direct3D 11 |
| `src/world.hlsl`, `src/screen.hlsl` | shaders for these two, translated by `build.ps1` if they are newer than the last result; delete `build/renderer/shaders` to translate all of them again |
| `src/settings.cpp` | `dd_renderer.ini`, log, calculation of the image size |
| `build.ps1` | builds and installs to `game/work` |
| `test/drive_game.py` | operates the running game for tests without taking over mouse and focus; the picture ignores the real mouse and keyboard meanwhile, the frame of the window still obeys them |
| `test/compare_hd.py` | measures how far the HD image deviates from the original |
| `test/loading_times.py` | measures start, loading and a change of the map, and what takes the time |
| `test/check_dusk_light.ps1` | compares the light of lamps at dusk and at night, without the game |

```powershell
pwsh -NoProfile -File renderer/build.ps1 -Install                  # window as chosen in the game, at first the whole monitor
game\work\div.exe                                                  # start in the folder game\work
pwsh -NoProfile -File renderer/build.ps1 -Install -WindowWidth 1280 -WindowHeight 800 -IntegratedGpu -TestInput
```

Requirements are Visual Studio with C++ and the Windows SDK, which brings `fxc` for the shaders, and a copy of `game/original` in `game/work`. The renderer reads the HD packs from
`assets/hd/packs`; without them the images of the original are enlarged and get the same light and effects.

### German version

GOG has the game in German too, with an installer of its own. Install it to `game/original_de` and copy that folder to `game/work_de`, then:

```powershell
pwsh -NoProfile -File renderer/build.ps1 -Install -Game work_de
```

The program is the same as in English, so zoom, HD textures and cheats work there as usual, and our own windows speak German. Checked on 2026-12-29: menu, choice of a character, a new game, the list of quests and the map
([comparison of both versions](../docs/original-engine.md#german-gog-version-verified-on-2026-12-29)). Earlier the German copy was made from the files of the German CD. Its saved games load in the GOG version.

## Zoom

Ctrl+Z opens the settings: the pages Picture, Effects and Game hold everything a player may want to change, and a button sets a page back. Ctrl+Z, Esc or × closes the window. The zoom has a slider there. Ctrl and the mouse wheel change the
zoom directly in steps of 0.1, and a small sign at the top right shows the value for a moment. The range is 50 to 200%, and the value is
saved.

The windows for the settings and the cheats can be moved: hold the left button on the frame or beside the title. The place is remembered. "Reset page" on the page Game puts both back.

"Show the time" on the page Game puts a small sign with the time of day in the game at the top left, in steps of ten minutes. Off by default. It is there while the bar of the game is there, so not on the map, in conversations or in
the menu, and it makes room for a window of the game that reaches into that corner. The [small map and the sign for the pause](../docs/original-engine.md#world-image-and-mouse-verified) are at the top right.

At zoom 1.0 the original renderer draws everything into one image. Otherwise three copies of it run:

1. The copy `world` draws only the world. Its image is larger or smaller than usual, so at zoom 0.5 it is twice as wide and high.
2. The main instance draws only the interface, on black.
3. The copy `white` repeats the interface on white. The difference shows how transparent each point is.

The names of things shown with Alt and the text over a character belong to the interface, but have their places in the world. `layers.cpp` moves these places along with the zoom; the size of the text stays the same.

Direct3D places the interface over the scaled world. While the world is being drawn, the DLL changes the image size and camera of the
game and restores them afterwards. This is done through redirected calls in `div.exe`, which are changed only in memory. If
the expected calls do not match, zoom stays off. The addresses are in [original-engine.md](../docs/original-engine.md#world-image-and-mouse-verified).

## HD textures

In the Ctrl+Z window the HD textures can be switched off and on, and the detail can be set from 0 to 100%. Both take effect
immediately and are saved. With HD, the three copies of the original renderer also run at zoom 1.0, because the world is needed separately from the
interface.

We do not recalculate the light, we take it from the image of the original:

1. After drawing, `hd_world.cpp` reads from the original renderer which floor pieces and sprites are where
   ([lists](../docs/original-engine.md#floor-and-sprite-lists-verified)).
2. The GPU draws them at original size with the original pixels, without light.
3. The comparison with the image of the original gives, per pixel, what light, shadow and effects contribute: darker as a factor, brighter
   as an addition.
4. The GPU draws the same scene at monitor resolution with the HD textures, first the floor, then the sprites. Each one gets factor and
   addition **before** it is blended over what is already there. The image from step 2 remembers the sprite for each pixel, so that each one takes only its
   own light and the shadow behind a figure does not slip onto its outline. Until 2026-12-24 the light was applied only
   to the finished image; in shadow, soft outlines therefore had a bright fringe.

If an HD image is missing, the original is drawn in its place. Things the renderer does not know at all, such as fog, fire or
labels, get into the image through the comparison. They keep the resolution of the original.

What the comparison adds, such as most spells, damage numbers and flames, is enlarged with cubic weights. Until 2026-12-29 it kept hard pixels, and at zoom 2.0 a spell
consisted of square blocks. The smoother weights used for the light would blur the damage numbers. Mostly nothing is added to the floor, so the GPU checks that first
and skips the sixteen accesses.

**Lightning and magic fire** are [lines of light](../docs/original-engine.md#spells) that the game has drawn piece by piece. With HD our renderer takes these lines and draws them at the
resolution of the output (`takeGlowLine` and `lineColour` in `hd_world.cpp`), so they are smooth at every zoom. They follow the color, width and brightness of the original and keep its place among the sprites, so what stands in front covers them.
For a screenshot or the picture of a saved game the original renderer draws them once more, on top of everything. Without HD they come from the original as before.
Lightning that strikes a figure is a mask that the game cuts to its shape at that moment. It stays as the original draws it.

A spell also brightens the wall behind it, so an edge that is already in the picture of the wall stands out. In the room where the character wakes up, this is the bright
column in `CPacked.0/4237` next to the pillar. The original shows it at the same place.

**Figures** with equipment are assembled by the game from up to five layers; the finished image is in no pack. The renderer hooks
into the place where this happens (`0x50abfa`) and remembers the layers and their positions for each image. The GPU stacks them
once per image in HD. Where the original has a closed surface, the HD image is made opaque too; otherwise the background would show through at the soft
edges between two layers. If a layer is missing in the packs, the whole figure stays in the original.

**Whatever is under the mouse** is colored red by the game. For this it draws a modified copy that is in no pack. At the two calls
of `0x4903a0` for the world, the renderer remembers which image the copy was made from and uses its HD version, provided the outline is the same. The coloring comes
from the comparison with the original, like the light.

A separate thread recognizes the images by the hash of their pixels and loads the HD textures. Until one is there, the original is shown briefly.
By default `div.exe` has 2 GB of address space. `build.ps1 -Install` sets a flag in the copy `game/work/div.exe` that raises this to
4 GB. Because that is finite too, the renderer releases images that have not been used for a long time as soon as the limit `hd_memory_mb`
is reached or less than 500 MB of address space is left. In normal play usage stays far below that; in the village it was at most 126 MB. On 2026-12-25,
as a test, the character jumped to another place every 1.5 seconds, across all maps at zoom 0.5. After 137 jumps the default of 1536 MB was
reached, the renderer released 402 of 1554 MB, and the game kept running. If HD is switched off, it releases everything after about 30 seconds.

In the village the HD image, compared in blocks of 8×8 output pixels, deviated from the original by 0.7 to 1.5 of 255 levels on average; unexplored areas stay black.
Until 2026-12-25, HD sometimes showed places that were still dark in the original. The world copy now takes over the switch for this from the main instance with every image
([switch](../docs/original-engine.md#darkness-of-undiscovered-places-verified)).
After the light was reworked on 2026-12-24 the deviation was 0.7 to 1.1.

Frames per second on the RTX 3050 Ti, measured on 2026-12-24 with VSync (59 Hz) on a meadow with trees:

| Output | Zoom 0.5 | Zoom 1.0 | Zoom 2.0 |
|---|---:|---:|---:|
| 1920×1200, full screen | 60 | 60 | not measured |
| 3840×2400, window larger than the screen | 30 | 36 (zoom 1.1) | 39 |

**What limits 3840×2400** (measured on 2026-12-25 in the forest, 31 frames per second without VSync, time stamps of the graphics card): the RTX 3050 Ti calculates only 6 to
7 ms per frame. The laptop drives its screen with the Intel graphics, so every finished picture of 37 MB is copied there, over a PCIe link that offers no more than
generation 1 with 8 lanes. Even with HD off, when the card has next to nothing to do, only 40 frames per second arrive. The copy alone thus takes around 20 ms. A computer whose
screen is connected to the card that draws does not have this step. Drawing on the Intel Iris Xe instead avoids the copy, but takes 64 ms per frame.

| Step | Before | After |
|---|---:|---:|
| Converting and uploading the pictures, processor | 7.0 ms | 1.3 ms |
| Light of the floor, graphics card | 2.6 ms | 0.9 ms |

- The interface with its opacity is now put together by the graphics card. The processor only copies the pictures.
- The light of the floor is read filtered, with a quarter of the accesses. Compared at zoom 50 and 100 %, the picture deviates by 0.01 of 255 on average.
- On this laptop the copy still limits 3840×2400, so the gain there is only one or two frames per second.

With `test_input=1` the log shows the time of each step (`gpu_times.cpp`). A warm card slows down to less than half its clock, so compare the steps with each
other and check the clock.

Two pitfalls in the output, both fixed on 2026-12-24:

- **Never read from a texture that is open for writing.** On a dedicated graphics card this memory is not cached. Entering
  the opacity read every color back and cost around 100 ms per frame; the game ran at 7 frames/s. On the Intel Iris Xe this went unnoticed.
- With only one frame of lead, processor and card work one after the other. At zoom 0.5 they missed every second refresh (30 instead of 60 frames/s).
  With two it runs smoothly; the delay rises by at most one frame.

### Interface

The bar at the bottom, icons, window parts and the pictures of the menus are drawn in HD too, from the same packs:

1. `layers.cpp` notes every image the game submits for the interface. They are sorted by depth like in the original.
2. The GPU draws them once at original size and once at monitor resolution with the HD images.
3. A pixel comes from the HD version only where the first drawing matches the picture of the original. Everything else keeps the original
   pixel, so nothing disappears if the renderer does not know it.

**Texts** are in no pack. `text_images.cpp` enlarges them without a model when they first appear, because the upscaling models make small
letters lumpy. It works for every font and language:

1. The renderer recognizes texts by the place in `div.exe` that draws them: `0x49456d` for a letter, `0x55ea3c` for a finished image of text.
2. Light letters have a black outline, those on paper one in the colour of the paper. The brightness of the border tells which kind it is.
3. The share of the core in each pixel follows from its colour. Core and outline are enlarged as separate masks, made steep again and
   coloured. The core takes its colour from the surroundings of each pixel, which keeps the shading of the golden letters in the menu.

A line takes 3 to 6 ms, a page of 400×200 pixels 130 ms (2026-12-25). Up to 10,000 pixels per frame are done at once, so that a changing number does
not flicker; the rest follows a moment later from the loading thread. The results are found again by their content.

**Windows with a buffer of their own**, such as inventory, save dialogue and the bar of the map, reach the renderer as one finished picture.
`window_parts.cpp` hooks into the function that draws images into such buffers (`0x556a80`) and notes what goes where. The renderer then draws
these images in HD over the picture of the window. The three action buttons show an image cut to the shape of their frame (`0x559340`); the
renderer notes the whole image and the rectangle that is left.

What still keeps the resolution of the original: tinted images and simple bars. The picture of the map is as fine as its file, see below. `hd_view=4` marks such
places: green for images that are in no pack, magenta where the picture differs from the known images. The game builds texts and some other images
anew all the time, so texts and images without an HD version are released 120 frames after their last use. In a test with open windows on 2026-12-25 this
kept 81 MB in memory. Frame rate at 1920×1200: 60 with and without open windows, limited by VSync. 3840×2400 has not been measured yet.

### Trade window

The window for trading, repair and identify is 454×362 pixels in the original, and each of its four lists shows five or six things. `trade_window.cpp` makes it larger. Two sliders on the page Picture set how
much, both count when the window is opened the next time:

- **Trade window height** goes from the original height (0 %) to that of the picture (100 %), where 16 rows stay free. The default is 40 %, which is 518 rows at an interface of 100 %.
- **Trade window columns** sets how many things the two outer lists show side by side, one to three. The default is two. Each column more makes both lists 90 pixels wider, so the window is 454, 634 or 814 pixels wide.
  If the picture is too narrow for that, there are fewer columns. The lists in the middle keep one, as they only hold what is being traded.

How it works:

- The renderer changes some numbers while the game reads the layout of the window: the places of buttons and portraits, and the edges of the lists. Scroll bars and clicks follow from that in the game itself.
- The game draws the things of a list in a loop, one below the other. The renderer steps into this loop and gives each thing its row and its part of the width. The prices of a row stand on one line.
- Frame, backgrounds and the red covers for repair and identify are made larger from the images of the game: the rows and columns between the ornaments are repeated, and each repetition fades into the next. In the lattice beside the
  portraits a repetition is exactly one pattern, 30 pixels. A wide cover shows its picture in the middle. With HD textures the same happens with the images of the HD pack.
- If only the places for the columns are unknown in `div.exe`, the height still works and the lists keep one column.
- With an unknown version of `div.exe` or an unknown image of the frame the window stays as it is. If a mod changes the background of a list, that list is black once, and from the next opening on the window is that of the original.
  An unknown cover keeps its height. The log names each of these cases.

### Map in the journal

The finest map of the game shows the world at 1/8. If the files made by [`maps.py`](../tools/textures/README.md#finer-maps) lie in `dat`, `map_zoom.cpp`
allows two more levels, 1/4 and 1/2. The game itself works out markers, explored areas and scrolling from the size of the file.

### Size of the interface

The Ctrl+Z window sets the size of bar, windows and texts from 60 to 125 %. It takes effect with the next start of the game, because the game lays out its
interface for the size of its picture. A smaller interface is a larger picture: 100 % is 768 lines, 80 % is 960. `layers.cpp` corrects the zoom by the
same factor, so the world keeps its size. Menus, journal and map are pages of fixed size; the presenter always enlarges them to
the height of the screen.

The value is `view_height` in `dd_renderer.ini`. The slider also writes `width` and `height` in `config.div`, and the renderer brings `slashed-software.cfg` in line
at the start.

### Window

"Play in a window" on the page Picture takes effect with the next start. The slider sets the size of the picture, 50 to 85 % of the main monitor, default 75 %. The frame lies around the picture, so the
picture has exactly the chosen size. The window opens in the middle of the monitor and remembers where it was put, in `window_x` and `window_y`. If that place is no longer on any monitor, or the window does not fit there, it opens in the middle again. The size
cannot be changed with the mouse.

The game stands still while the window is being moved, minimized or behind another one. Closing the window would end the game at once without saving, so the renderer asks first; Alt+F4 in the window does the same. Full screen has
no frame and no question.

A picture that does not fit on the monitor together with its frame gets none and lies at the top left. A window larger than the monitor becomes full screen, except in tests.

### Wide screens

The pages of the game are 1024×768 at most, so 104 columns are left on each side at 16:10 and 171 at 16:9. Layout, texts and click areas of the pages stay as they are.

- **Main menu and loading screen:** both show the same picture. `main_menu.cpp` enlarges it until it fills the screen: 1.2 times at 16:10, 1.33 times at 16:9. The upper edge stays, a sixth or a quarter is missing at the bottom.
  The logo keeps its size and place, else it would reach into the entries of the menu. With an interface above 100 % it is about 9 % smaller than in the original, whose smaller pictures have a larger logo.
  - What lies behind the logo is not in the game. It comes from `src/menu-behind-logo.jpg`, and `src/menu-logo-masks.png` says which pixels belong to the logo. Both are built into the DLL, made by [`menu.py`](../tools/textures/README.md#background-behind-the-logo).
  - Everything else comes from `static/backe.tga` of the game. The finished picture takes the place of that of the game when it is submitted, so the original draws it below all texts.
  - In HD there are three layers instead: the picture from the HD pack, the background behind the logo, and the logo from the HD pack.
  - The loading screen of the game takes the picture of 800×600 unless the screen is exactly 640 or 1024 wide. Bar and hint stay at the lower edge of the visible part.
- **Pictures of saved games:** the game stores a picture of the screen with every saved game, in the size it ran at. `saved_pictures.cpp` fits it while it is shown and changes no files, so it also helps games saved earlier.
  - While a game loads, its picture is scaled until it fills the screen, and what sticks out is cut off evenly. A picture of the same size stays as it is. A new game brings the picture of the main menu, which is enlarged like there.
  - The small picture in the list holds the whole screen, squeezed to 4:3. The renderer makes it anew from the middle of the large one, `shot.xxx`. If that file is missing or broken, the small picture of the game appears.
- **Journal and map:** `journal.cpp` puts new stone behind the parchment, wide enough for 16:9. On wider screens the stone goes on as its own mirror image.
  - The stone comes from `src/journal-stone.jpg`, and `src/journal-masks.png` says where parchment and buttons lie, for the pages of 1024, 800 and 640 pixels. Both are built into the DLL, made by
    [`journal.py`](../tools/textures/README.md#stone-behind-the-journal). Parchment and buttons come from the game or the HD pack.
  - The game knows the pages only as sprites, so they are recognised by a sum over some of their pixels. A changed picture, for example from a mod, stays as it is and gets soft sides.
  - The bar of the map is part of a window with a buffer of its own. What differs from its old stone are the buttons, they are copied in every picture. The black covers the game draws beside the bar go below it.
  - In HD the page from the pack lies at the bottom, and the stone with holes above it.
- **All other pages:** the presenter fills the rest with a mirrored, blurred and darkened copy of the page. Pages that are black at the edge keep black sides.

At 4:3 nothing changes.

### Videos

The game copies a video into the middle of its picture, without scaling it or checking its size. `videos.cpp` takes the place of `BinkCopyToBuffer` and has the Bink library write the picture into a buffer of our own, in the size of the
video. The presenter scales it to the monitor, keeps its shape and leaves the rest black. So a video may have any size with even width and height, and it does not matter that the game switches to 640×480 before some of them.

Bink delivers brightness and colour separately (YV12), and the graphics card calculates the colours. That makes 4K possible: copying a picture of 3840×2160 takes a
ninth of the time it takes as RGB, where it would be the slowest step. Tried with all four videos of the [4K mod](../docs/sources.md#checked-mods), Bink left no picture out (2026-12-27). The log notes this number at the end of each video.

### Version in the main menu

The game writes its version into the lower right corner. The renderer appends its own, so one glance tells whether it runs: `Divine Divinity-V1.0062a + HD Renderer 0.1.11`. Without HD packs the line ends with "no HD textures".
The number comes from the file `VERSION`. Only the memory of the running game is changed.

### Our own windows

The settings (Ctrl+Z) and the cheats (Ctrl+H) use the frame, buttons, input fields and cursor of the game. `skin.cpp` takes them from the HD pack of
bank 8 and the letters from `fonts` in the installed game, so no graphics are part of this project. The frame is put together from pieces for
any window size. Without the HD packs the windows are drawn plainly as before.

## Effects

In the Ctrl+Z window the effects can be switched on and off, all at once or one by one; when all are off, the world shows the image as before. They need the switch for HD textures to be on, but no HD packs. There are eleven:

**Glow of fire and magic**, adjustable from 0 to 100%, default 50. Torches, candles and spells brighten their surroundings. For this the renderer collects what is
bright, draws it softly at ever smaller sizes and uses the result to amplify the colors around it. Black
stays black, so unexplored areas stay hidden. What counts as light:

- **Lamps**: the game marks torches, candles, fires, lanterns and glowing crystals itself ([mark](../docs/original-engine.md#animated-objects-verified)). Everything bright on them glows, even the small flame of a candle.
- **Other objects and the floor** do not glow. Only what is drawn on top of them can, such as a spell.
- **Lightning and magic fire** add their light themselves, by the rule of the next point.
- **Everything else**, so spells and figures, glows if it is a bright, strongly colored area. Pale spells do not glow, and colored damage numbers can glow faintly. White text and the red under the mouse pointer do not.

The calculation uses world pixels, so the halo grows with the zoom.
The light follows a flame slowly, over about a third of a second. Without that it flashed with every new picture of the flame: near a torch the brightness varied by about 3 of 255
steps, now by 1.1. Where there was no light before, it appears at once, so a flying spell keeps its light.

Viewed on 2026-12-25: house with wall lamps by day, catacombs, castle, spells of a mage, zoom 100 and 200%. At one in the morning: a village street, a shop and an inn with many candles, lanterns and a hearth. The frame rate did not change measurably. At 1920×1200 without VSync
it was 53 to 56 frames/s in the village with and without the effect, and around 30 at zoom 0.5. More overlaps there than on the meadow from the table above.

**Speed of flames**, adjustable from 25 to 100%, default 50. The original shows a new picture of a flame with every tick of the game, so 40 per second at the default
[game speed](#game-speed). On current computers this looks hectic. At 50% there are 20 pictures per second. A calmer or faster game speed changes the flames along with everything else. It affects torches, fires, candles, lanterns and glowing crystals, and leaves
flags, water, figures and the glitter on items alone ([how it works](../docs/original-engine.md#animated-objects-verified)). 100% is the original.

**Soft shadows**, adjustable from 0 to 100 %, default 50. The original draws the outline of a thing on the floor, equally hard everywhere. Now a shadow is sharp where the thing stands and
becomes softer the higher the part is that throws it. The renderer reads which images throw a shadow and draws how high each point is above the floor. The light of the floor is then
averaged over a disc of matching size, up to 9 world pixels. Place, shape and darkness of the shadows stay as in the original, and 0 % is the original.
It takes around 0.3 ms at 3840×2400 on the RTX 3050 Ti. Shadows fall on the floor only, as in the original.

**Flicker of the light**, adjustable from 0 to 100 %, default 50, with its own On/Off button. The light around torches, candles, fires and lanterns becomes a little brighter and darker, slowly and
irregularly, every lamp at its own pace; candles are weaker and quicker. The renderer multiplies the finished world within 170 world pixels around a lamp, 110 for a small one. It follows each
lamp over time, because the pictures of a flame differ in size and place, and fades its share in and out when the lamp enters or leaves the view. Only coloured
light changes, because the light of lamps is coloured and daylight is white. Measured on 2026-12-25 next to a torch at 50 %: about 5 % up and down, further away on the floor below 1 %. Switched off, the light
is steady as in the original. The flame itself has its own slider, see above. Shadows do not move: a version in which they swayed with the light looked restless and wrong.

**Fog**, adjustable from 0 to 100 %, default 50, with its own On/Off button. Where fog lies, how dense it is and at which hours is still up to the game: there is some between 9 and 20 o'clock and none at night
([how it works](../docs/original-engine.md#weather-and-fog-verified)). The renderer takes the values per floor tile out of the original before it draws, sets them to 0 there and draws its own
fog in the resolution of the output: a layer of slowly drifting clouds, 30 to 130 world pixels high, so that legs disappear in it and treetops do not. It is as bright as its
surroundings, and unexplored land stays black. It takes 0.2 to 0.7 ms at 1920×1200. Switched off, the fog of the original is there again.

**Rain**, adjustable from 0 to 100 %, default 50, with its own On/Off button. When it rains, how much, the darker light, thunder and lightning come from the game. The drops of the original are hardly visible in
HD, so the renderer draws its own: streaks in three distances, which fall at a steeper angle the more it rains, and rings where drops reach the floor. If the hero is in a house, it stays dry
there, and always underground. It takes 0.2 ms at 1920×1200. Switched off, the drops of the original are there again.

At 0 % with the switch on, neither ours nor that of the original is drawn. In a storm the original showed no fog at the place of the test, ours stays.

**Water**, adjustable from 0 to 100 %, default 50, with its own On/Off button. The game has ponds and swamps, no sea. Their dark surface moves, with everything it mirrors, and flat streaks of light come and go;
grass and stones in the water stay still. Which floor tiles are water comes from the game, what is water within a tile from its brightness. It takes 0.2 to 0.3 ms at 1920×1200.

**Sparks**, adjustable from 0 to 100 %, default 50, with their own On/Off button. They rise from open fires, and a few from torches. Candles, lanterns and crystals have none.

**Colours of the day**, adjustable from 0 to 100 %, default 50, with their own On/Off button: cool at night, warm in the morning, neutral at noon, golden in the evening. Where lamps shine the change is weaker, and
underground there is none. How bright it is still comes from the game.

**Long dusk.** In the original it gets dark within one hour of the game, between 23 and 24 o'clock, and light between 5 and 6. At the usual speed that is 72 seconds, and most of the light goes in the last 12. "Long dusk" on the page Game stretches the evening to 21 to 24 o'clock
and the morning to 5 to 8, 3 minutes 36 seconds each. The colours are those of the game. On by default; it takes effect at once and also works without HD. The clock, the fog and what people do at which hour stay the same.

**Dusk in every session.** In the original the dusk is missing in some sessions: it stays day until midnight and is night at once ([error](../docs/original-engine.md#light)). What happened to be in the memory at the start decides about it. Now there is always a dusk, with "Long dusk" or without.

**Storms in the evening.** In the original the light stood still in rain or a storm between 23 and 24 o'clock and jumped when it ended, and at night a storm made it brighter ([error](../docs/original-engine.md#light)). Now a storm only ever makes it darker, and its darkness fades in about a second. Rain does the same. Between 6 and 17 o'clock
storms leave the light alone, as in the original. This has no switch.

**Light of lamps at dusk.** In the original the light around the hero and of many lamps jumped up at midnight and down again at 5 o'clock, because it was calculated too weak during the dusk
([error](../docs/original-engine.md#light)). It now comes up slowly during the evening and goes down during the morning. While rain or a storm darkens the day, lamps are brighter than in the original for the same reason. This belongs to no effect and has no switch; it also works without HD.
`test/check_dusk_light.ps1` calls the calculation of the original directly, without the game, and compares dusk and night before and after the correction.

**Relief in the light**, adjustable from 0 to 100 %, default 50, with its own On/Off button. Lamps light the side of a beam, a stone or a blanket that faces them. How high a surface is follows from the brightness of its
picture, and the direction from where the coloured light gets stronger, so there are no further files and no further memory. Daylight has no direction and changes nothing.

**Smooth motion**, with an On/Off button. While the hero moves, the game draws one picture per tick, 40 per second at the default [game speed](#game-speed), and waits in between. The renderer uses that time for pictures of its own, in which the camera, the
figures, their shadows and mirror images are on the way from the last tick to this one. The picture is therefore about one tick behind. Walking at 1920×1200 gave 60 pictures per second instead of 45 on 2026-12-26. The way from a tick starts halfway between the last picture without it and the first one with it: while the hero stands, a tick is seen later than while he runs. If there is no time left between two ticks, everything is as before. Animations, spells and arrows keep the pace of the game.

Water, sparks, colours, relief and motion were viewed on 2026-12-26 at a pond, in a swamp, in a hall with fire bowls and in the village at four times of day. All effects together take about 11 ms
at 3840×2400 on the RTX 3050 Ti, with its clock lowered by heat.

Fog and rain were viewed on 2026-12-25 in the village at the start, with zoom 50 to 130 %; for the rain the weather of the game was switched on in memory.

## Game speed

The original does not run at an even speed. It makes 40 ticks per second while the hero runs, but only 30 while he stands, at 60 pictures per second; other monitors give other values
([cause](../docs/original-engine.md#frame-rate-and-resolution)). The whole world goes by these ticks, so enemies got faster as soon as the hero ran towards them. The renderer keeps the ticks even.

"Game speed" on the page Game offers 30, 35, 40, 45 and 50 ticks per second. 40 is what the game was made for, and the default. It takes effect at once. The clock goes by the ticks as well: an hour of the game takes 96 seconds at 30, 72 at 40
and 58 at 50.

After a slow picture the game catches up by at most two ticks. A computer that manages fewer pictures than ticks still slows the game down.

Measured on 2026-12-30 at 170 to 250 pictures per second: 40.0 ticks while standing, running and in a fight on the spot, in a conversation and on another map; 30.0 while standing and running, and 50.0 in the fight. Held at 60 pictures: 39.8 and 40.0 while standing and running, 30.0 for both, and 50.0 while standing; running at 50 was measured without the limit. After a pause, the menu, loading and a
teleport the game goes on without racing. The length of a tick in `config.lcl` (`game rate`) no longer counts, the setting replaces it.

## Autosave

"Autosave" on the page Game has a switch and a field for the minutes in between: click it, type up to three digits, and press Enter or click elsewhere. A second switch allows it during a fight.

The saved games are called `autosave.1` to `autosave.3`; the oldest one is replaced, so do not use these names for games of your own. If a file there cannot be replaced, the next place is taken. The renderer uses the quick save of the game ([how it works](../docs/original-engine.md#quick-save)) under another name, so the game checks itself whether saving is
allowed, writes everything into a folder `.tmp` first and renames it at the end. Other saved games and the quick saves stay as they are.

- Only time of play counts, not pauses, the menu and the pages.
- It waits while a page, a conversation, trade or a question is open, during scenes of the story, and after death. Then it saves within a second.
- During a fight it waits until nobody within 1,000 pixels has been attacking for 5 seconds.
- With less than 500 MB free on the disk it does not save. If saving fails, the page Game says so, and the next try follows after the same time.

Tested on 2026-12-30: all three places in turn, checksums of the other saved games before and after, map, conversation, trade, a fight of over 100 seconds with both settings, a dead hero, a locked file in one place, and loading a game saved in a fight.
The game stood still for 0.5 to 1.0 seconds, up to 2.7 while other programs kept the computer busy. Not tested: scenes of the story and a disk that is really full.

## Loading times

Measured on 2026-12-30 with `test/loading_times.py`, one saved game in the first village and a teleport to another map. The computer was 33 to 54 % busy, the game included. Seconds, before the shaders were moved into the build (see below), each value is one run:

| | With HD | HD, files not in the cache of Windows | HD and effects off |
|---|---|---|---|
| Start until the menu | 5.7, 6.5, 7.0, 7.8 | 6.2, 6.3 | 5.6, 5.8, 6.3 |
| Loading a saved game | 2.2, 2.8, 2.8, 3.3 | 2.4, 2.5, 3.1, 3.2 | 2.1, 2.4, 2.9 |
| Changing the map | 1.3, 1.3, 1.4, 1.6 | 1.4, 1.5, 1.6, 2.1 | 0.7, 0.9, 1.0 |

Two more starts without the cache took 10.0 and 10.6 seconds while other programs kept the computer busy.

Where the time goes, in the main thread of the game:

- **Start:** 0.9 to 1.6 seconds were the renderer, which translated its shaders anew every time. 0.2 to 0.3 seconds go into the list of the HD packs, about as much into the pictures of the main menu (both looked up in the `.map` file of the build, `loading_times.py` shows them as "renderer: calculates"). The rest is the game: it reads 415 MB in 0.6 seconds, loads the
  story in about 1 second, and calculates.
- **Loading:** about 1 second is the story (`OsirisDLL.dll`), 0.5 to 1.0 reading 360 MB, the rest calculations of the game. The renderer takes up to 0.1.
- **Changing the map:** half a second reading 443 MB, 0.4 calculations of the game, 0.4 to 0.7 the renderer with HD.

Since then the shaders are translated when the renderer is built; the code is the same in every byte. Compared again on the same day, with the computer 30 to 53 % busy: 5.8, 6.1 and 7.1 seconds from the start until the menu before, 4.2, 4.8 and 5.0 after.

The original renderer could not be measured this way, because the game ends by itself when it is started with it in this set-up.

## Shortcuts for windows

- **ESC** closes the topmost window of the game with each press: an open book first, then inventory, containers, equipment and status. If none is open, the menu appears as before.
  With a conversation, trade, the map, a question, the save dialog or a special window such as the one for charms, both keys work as in the original.
- **Space bar** takes everything out of an open container. Before each item it asks the game whether the hero can carry it. If not, the hero says so and the rest stays in the container. It takes nothing
  while pickpocketing, where one item per attempt is the rule, or while choosing an item for a spell; the key pauses then as before. Equipment is not put on, and books are not opened. Without a container,
  or if it is empty, the space bar pauses as before. Another key can be set with `take_all`.

Tested on 2026-12-25: several windows at once, the save dialog, a conversation with the inventory open, and taking everything from a barrel. There potions, a book, a stack of 2,000 gold coins, a dagger and a helmet all arrived. With an
overloaded hero and in the state of pickpocketing, both set in memory for the test, everything stayed. Not tested are corpses, bags inside containers,
a real attempt at pickpocketing and trade.

## Cheats

Ctrl+H opens a window at the top right, provided `dd_renderer.ini` contains `cheats=1` (`build.ps1 -Install -Cheats` enters it). The default is off.

- **Freeze** for health, mana and stamina: the value no longer drops; potions and level-ups still raise it. Hits happen as usual
  but do not kill. After a restart of the game everything is unfrozen again.
- **Wear in combat** switched off: weapons and armor no longer lose durability. Broken things stay broken.
- **Weight limit** switched off: the character can carry any weight, without the warning, without losing stamina and without being refused. The status window still shows the real
  weight and the usual limit. Switched on again, or after a restart of the game, the usual limit holds at once, and whoever carries too much is overloaded.
- **Weather**: each press goes on from normal to rain to storm. Normal leaves the weather to the game, where only the story lets it rain. The choice ends with the game and
  does not get into saved games.
- **Teleport** to 1,826 named places on all five maps, with search. The names come from the game data and are in English; for a person's name you arrive at the starting place
  of that person. `up` and `down` denote stairs and ladders. Skipping parts of the story can confuse it, so save first.
- **Teleport to the mouse** with Ctrl+T, whether the cheat window is open or not, also into places not explored yet. If nobody can stand there, because of a wall, a thing, a person or the black outside of
  rooms, the character lands on the nearest free place with room to walk. If there is none within 320 pixels, nothing happens. A few rooms, such as the land of the dead, consist of things on black: while the character
  stands on black there, the black outside counts as floor as well. Nothing happens over a window or the bar, in a conversation, in the journal and in the menu.
- **Attributes** in steps of one. The game itself recalculates health, mana and the other derived values.
- **Level +1** grants the missing experience. The game performs the level-up, with points to distribute.
- **Gold +1000** and **Items**: the list contains around 850 portable things with search, with names in the language of the game. Each click gives one piece. Identical names with
  different numbers differ in appearance or values. Weapons and armor come in the basic version, without magical additions. Containers such as backpacks are missing, and so are the piles and coins that are
  [no money](../docs/original-engine.md#values-of-the-player-character-verified). Up to version 0.1.5 the button gave such coins; they stay in the inventory, but merchants ignore them.
- **Bonus points** (for attributes) and **skill points** can be given and taken away, in steps of one or five and down to 0. They are spent in the windows of the game as usual.
- **Reveal the map** makes the whole current map known, **Reveal nearby** everything within 2,048 pixels of the character. Each of the five maps has to be revealed on its own. It cannot be
  undone and gets into saved games. Inside a building or cave the game still shows only the room the character is in.
- **Skills**: all 96 skills and spells with search and their rank from 0 to 5. `+` learns a skill or raises it by one rank, without using up points. `−` lowers it, and at 0 it is
  forgotten. The usual conditions of the game, such as the level, do not apply. A second number such as `2 +1` shows ranks from equipment.

A teleport ends a pause, because the game does not uncover the new place while it is paused. After a teleport a conversation may start, because the character is standing on a person or a trigger of the story. This is normal.

Attributes, level, teleport, gold, items, points, skills and the map work only while the world is visible, not on the map.

Attributes, level, points, skills and the revealed map end up in the savegame when saving. Tested on 2026-12-25 with five orcs: with a
single, frozen health point the character survived 45 seconds under fire. Once unfrozen, health drops again. Verified on the same
day: gold and potions stack, a sword can be equipped, a potion heals, everything survives saving and loading. All
entries of the list arrived in the inventory without a crash; only the ones named were used.
On 2026-12-28 a merchant listed the 2,000 gold of two clicks, and a purchase for 848 left 1,232 of 2,080.
On 2026-12-26 a character of level 1 stood in an orc camp for 25 seconds with everything frozen: 174 hits, and health stayed at 60. A spell that costs mana left the frozen mana unchanged.
Learned in the list, Meteorstrike could be cast and was still there after saving and loading. Raising and lowering was tried with Bless,
Meteorstrike and Augment Damage; the other skills, and ranks from equipment, were not tried. On the same day, each time with a check without freezing:

| Case | free | frozen |
|---|---|---|
| Poison (the poison cloud cast on the own character) | 4 health per hit, four times | stays at 5 health after five hits |
| Spell of an enemy (necromancer) | 5 health, killed by one spell | stays at 5 |
| Stamina (special attack, 5 points each) | falls to 1 | back at 10 with the next picture |
| Stamina (running, 2026-12-29) | falls from the first steps on | stays at 10, looked at 48 times in about a minute of running to and fro |

The limit for the weight was tried on 2026-12-29 with a character carrying 4,781 of 1,900: switched off, there was no warning, stamina stayed and more could be taken out of a cupboard; switched on again, the warning, the loss of stamina and the refusal were back.

The addresses are in [original-engine.md](../docs/original-engine.md#values-of-the-player-character-verified) and apply only to the GOG version 1.0.0.62.

## Settings in `dd_renderer.ini`

| Key | Meaning |
|---|---|
| `view_height` | lines of the picture of the game, default 768; sets the [size of the interface](#size-of-the-interface) |
| `zoom_percent` | zoom in percent, 50 to 200 |
| `hd` | 1 shows the HD textures (default) |
| `hd_detail` | detail in percent, 0 to 100 |
| `effects` | 1 shows the effects (default) |
| `glow` | strength of the glow in percent, 0 to 100, default 50 |
| `flame_speed` | speed of flames in percent, 25 to 100, default 50 |
| `shadow_softness` | softness of shadows in percent, 0 to 100, default 50 |
| `flicker` | 1 lets the light around lamps flicker (default) |
| `light_flicker` | strength of that flicker in percent, 0 to 100, default 50 |
| `fog`, `rain` | 1 draws our own fog and rain (default), 0 leaves those of the original |
| `water`, `sparks`, `mood`, `relief`, `smooth_motion` | 1 shows moving water, sparks, the colours of the day, the relief and pictures between the ticks (default) |
| `water_strength`, `sparks_strength`, `mood_strength`, `relief_strength` | their strength in percent, 0 to 100, default 50 |
| `fog_strength`, `rain_strength` | how thick the fog and how visible the drops are in percent, 0 to 100, default 50 |
| `trade_height` | height of the [trade window](#trade-window) in percent, 0 for that of the original, default 40 |
| `trade_columns` | things side by side in its outer lists, 1 to 3, default 2 |
| `game_speed` | ticks per second, 30 to 50, default 40 ([game speed](#game-speed)) |
| `autosave` | 1 saves by itself, default 0 ([autosave](#autosave)) |
| `autosave_minutes` | time of play in between, 1 to 999, default 10 |
| `autosave_in_fight` | 1 saves during a fight as well, default 0 |
| `long_dusk` | 1 lets evening and morning take three hours of the game instead of one (default) |
| `clock` | 1 shows the time of day in the game, default 0 |
| `hd_memory_mb` | memory for images of the world, from 64, default 1536, at most 2560; without the 4 GB flag the maximum is 512 |
| `cheats` | 1 allows the cheat window, default 0 |
| `hd_path` | folder with the packs |
| `window_width`, `window_height` | size of the picture in a window; 0 means whole monitor |
| `window_x`, `window_y` | place of the window on the desktop; without them it opens in the middle |
| `esc_closes_windows` | 1 lets ESC close windows of the game first (default), 0 as in the original |
| `take_all` | key that empties a container, as a virtual key code; default 32 (space bar), 0 for none |
| `integrated_gpu` | 1 draws on the power-saving GPU, for example while the other one is computing textures |
| `settings_x`, `settings_y`, `cheats_x`, `cheats_y` | place of the windows in 1/10000 of the free room, -1 for the usual place |
| `vsync` | 1 waits for the monitor (default) |
| `capture_interval` | saves every nth frame as `dd_capture_<n>.bmp` |
| `capture_dir` | folder for these pictures and for those of `drive_game.py shot`. `build.ps1 -Install` sets `build/captures`; without the setting it is the folder of the game |
| `hd_view` | shows an intermediate step instead of the world: 1 HD without light, 2 factor, 3 addition. 4 marks the parts of the interface without HD |
| `high_memory` | blocks the free addresses below 2 GB and so tests the game with high addresses (`build.ps1 -HighMemory`) |
| `test_input` | accepts pointer positions from `drive_game.py` and keeps running without focus |

Not in the settings window: `hd_path`, which the [setup](../installer/README.md) writes, and the keys for tests from `capture_interval` on.

`view_height` and the window size must match `config.div`. Therefore change them only through the Ctrl+Z window or `build.ps1`, which keeps
`view_height` and the window unless `-ViewHeight` or `-WindowWidth` and `-WindowHeight` are given.
A log is written to `dd_renderer.log`.

The image width is rounded up to a multiple of 8, so at 3840×2400 it is 1232 instead of 1229. The output cuts off the excess
on both sides so that the pixels stay square.
Other sizes appear in full, with black borders. [Videos](#videos) are drawn on their own.

On exit the renderer does not release its textures one by one; Windows does that. On 2026-12-24 the game twice kept running for another 24 to 75 seconds after the
window was closed, stuck in memory management. This could not be reproduced later; that the individual releases were the cause is likely but not proven.
Since then the game ends after 0.4 to 1.3 seconds ([sequence](../docs/original-engine.md#program-exit-verified)).

The game never waits for the graphics. If Windows does not accept a frame within 20 ms, the frame is dropped, and the log keeps count.
Without this limit the game stood still for up to 46 seconds while loading, when ComfyUI was occupying the GPU.

Measured on 2026-12-23 in a window at 1280×800 on the Intel Iris Xe: 65 frames/s at zoom 0.5, 208 at 1.0 and 152 at 2.0. The game
needs 40. Alongside the texture run it was only 32 at zoom 0.5.
