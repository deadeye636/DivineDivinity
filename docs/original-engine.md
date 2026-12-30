# Technology of the original

Statements marked **verified** or **measured** were established by us on 2026-12-22 on the GOG version, by
reading the code and the files or with a trace in the running game. Everything else comes from OpenDivine
`re_docs` at commit `1ddac13`.

## Examined version (verified)

GOG, file version 1.0.0.62, only English under `localizations`.

| File | SHA-256 |
|---|---|
| `div.exe` | `404c957666db7d63c8b9181f8b62b445478c607777641cc225d23474d8e9cbf5` |
| `slash1.dll` | `b2590bfe86956f142560558691bebc489c4f3c0d761c3cefcd8f75debd2ef3a5` |
| `slash4.dll` | `88bc3af009f37f3f0ac9994da18cf1d92a4244560928cd7bf10626d45ff2f51a` |

OpenDivine worked with the Steam version (`div.exe` `cd9f7a07…`). The hash is different, but the function addresses
we looked up match.

### German GOG version (verified on 2026-12-29)

GOG has an installer of its own for German (`setup_divine_divinity_german_2.0.0.21.exe`), with texts and voices. Compared with the English one of the same number:

- **Program:** `div.exe`, `slash4.dll` and the quest logic `main/startup/story.000` are the same files. All addresses hold, and the setup accepts the game and adds the quest fixes.
- **Language:** `config.lcl` holds `language 2`. Only the folder of its own language is there, `localizations/german` and `dat/German`. Voices, `mono.cmp` and `itemgen.cmp` are those of the CD.
- **Conversations:** newer than those of the CD. Conditions, effects and links are the same as in English in all 490 (`scripts/analysis/read_dialogs.py diff`), so the errors of the CD listed below are not in there. It shares the two errors of the
  English version instead, at Lain and Magdalena. SHA-256 of `dialogs.div`: `08705ad7…` (male), `d0cae299…` (female). A second set in `dlg.v2` differs in four lines; no text in `div.exe` names this folder.
- **Hints:** `hints.txt` is German, in Windows-1252.
- **Not there before the first start:** `init.cfg`, `sinfo.000` and `dynamic/`.
- **In the game:** menu, choice of a character, new game, and a game saved in the German copy made from the CD, which loads.

### German CD version (verified on 2026-12-23)

Only for comparison since the GOG version is there in German.

Three CDs, `div.exe` file version 0.9.9.989 of 2002-07-05. The unmodified copies are in
`game/original_cd/disc1/` to `disc3/`, the checksums next to them in `disc1.sha256` to `disc3.sha256`.
`game/original_cd/installed/` holds all 17 unpacked RAR archives together with the loose folders `static` and
`localizations` from disc 3. This folder was assembled by hand, the installer was not run.

| File | SHA-256 |
|---|---|
| `div.exe` | `ea65cfd3727b8b38e6d5f9d6db75d0f23fa9bc1d7f004f7954a19e86d456a136` |
| `slash1.dll` | `59ec7c1435fe1d00de62450438e7973f4d5a16411b396f805d5fd1cca5f97556` |
| `slash4.dll` | `d5458a57b6304df85e9f103982f3d37d80aa17c3200b7ef86d5766732ac4dead` |

- **Copy protection:** `div.exe` carries the SafeDisc markers `BoG_ *90.0&!!`, `stxt774` and `stxt371`. The code is
  probably encrypted on disk. The addresses in this document do not apply to this file.
- **Comparison with the English GOG version:** Of 338 files, 166 are identical, 156 differ and 16 exist only on the CD. Among those that
  differ are `div.exe`, `slash1.dll` to `slash4.dll`, all fonts and almost all start data in `main/startup`.
- **Not in the English GOG version:** German texts and speech (`localizations/german`), `dat/German/itemgen.cmp`,
  `dat/props.dat`, `dat/skillcosts.txt`, `dat/skillprops.dat`, `static/cdv.bik` and `Osiris.dll`.
- **Graphics banks** (`static/imagelists`, from disc 1): 50 of 55 files are identical to GOG, including all
  `CPacked` banks except bank 1. `CPackedb.1c`, `CPackedi.1c`, `APackedb.0`, `Collide.1` and
  `roofs.000` differ. Which images differ has not been examined.
- **Hero graphics** (`static/heroes/*.bic`): The 25 files from disc 2 (`surf`, `surm`, `warf`, `warm`, `wizm`, A to
  E each) are identical to GOG. For `wizf` from disc 3, several files differ.
- **Patches** (`DivPatch_English.exe` and `DivPatch_French.exe`, unpacked on 2026-12-25, not started): There is no German one. Both contain
  the same `div.exe` 1.0.0.34 of 2003-05-02 (`e5664343da564bf015cd0136e50fd1a79fc1af1b84eafe4d9a8760c17e427639`) without copy protection, plus dialogues and
  start data in their language. Our addresses do not apply to this file either.
- **The quest logic of GOG is older than that patch** (read on 2026-12-26): the program of GOG was built in 2013, but its `main/startup/story.000` dates from 2002-08-19, that of the patch from 2003-04-16, and
  that of the CD from 2002-07-04. 19 parts of the logic differ, see [quest-fixes.md](quest-fixes.md), which also tells how the game brings saved games up to a newer logic and how our repairs get in. `tar` of Windows unpacks the archive in the patch wrongly without saying so for each file
  (zeros after 640 KB); 7-Zip unpacks it with correct checksums.
- **German with the GOG version:** It understands `language 2` in `config.lcl` and accepts `localizations/german` and `dat/German` from the CD. If `dat/German` is missing, it exits
  at startup with `0xC0000417`. All 490 speakers and 1,453 of 1,455 dialogue switches match, including their numbers; the CD lacks `player_in_prison` and
  `mpenzak_wants_to_trade`. The start data is language-neutral in both versions; the CD also has English books there.
- **Where the German files lie:** all on disc 3 (checked on 2026-12-29). `localizations/german/voice.cmp` is there as it is, the other texts and dialogues are in `localizations.rar`, `dat/German/itemgen.cmp` is in `dat.rar`. Both archives are
  RAR 2.9; `tar.exe` of Windows 11 (libarchive 3.8.9) unpacks them, all ten files equal those of the installed version.
- **Saved games in the other language:** a game saved in English loads and runs in the German copy (tried on 2026-12-29). Names that the game has saved with it stay as they were: of figures, items and spells in `data.000` and `items.000`, of places in
  `mapflags.000`. Saves made in the German copy hold some English names as well.
- **The two missing switches** (numbers 4224 and 4225, compared on 2026-12-25, checked with the DLL of the game on 2026-12-29): In the English dialogues, `player_in_prison` is needed by two lines of
  the cattle thief Dorian in prison (dialogue 4162, lines 4 and 7). The German dialogues have both without this condition, so a visitor could also talk about the lockpick that only a prisoner has.
  The German GOG version has the condition. The quest logic of GOG sets the switch by its number when the hero is locked up. `mpenzak_wants_to_trade` does not occur as a condition in any dialogue.
- **When Dorian is in prison at all:** with the quest logic of GOG or of the CD, and with that of our setup since 2.7.70. The logic of the last patch no longer sends him there ([quest-fixes.md](quest-fixes.md#the-arrest-of-dorian)).
- **Other differences of the German dialogues** (2026-12-29, `scripts/analysis/read_dialogs.py diff`): conditions, effects or links differ in eight more conversations. The German GOG version has none of
  these differences. Six of them:

  | Conversation | In the files of the CD | Effect with the program and the quest logic of GOG |
  |---|---|---|
  | Rob (111), line 2f | also needs `rob_player_solves_second_mission_for`, which only the logic of the CD sets | the second test cannot be handed in, the hero never joins the thieves guild |
  | Kelp Dunatrim (80), line 1b | does not set `dragon_armor_player_knows_about_sir_patrick` | Sir Patrick cannot be asked about the breastplate of the dragon armor |
  | Lain (85), lines 23 and 24 | the answer to "can you still get in?" is not linked | the conversation stops, the key to the quarantined area is only offered when he is asked again |
  | Lieutenant Robin (8045), line 9 | sets `lieutenant_robin_leaves` as soon as Pedro is reported | he may leave before the hero has told him about Tingalf |
  | Dorian at home (33), lines 4, b, c | the accusation stays | he can be accused again after he was exposed |
  | Yoram (159), line 1 | a question stays after Mardaneus was cured | harmless |

  In the English and the German GOG version, one of Lain's own lines is offered as an answer of the hero, and declining takes the question away for good. The other two: on the CD, the statue of the mad philosopher (8027) has more lines for the same endings, and at Magdalena
  (8071) the English version is wrong. Its line for women needs and forbids `player_is_female`, so it never appears.
- **Books:** `dat/global.cmp` contains the 250 texts several times, for GOG in English, French and German, on the CD without French. Both GOG versions have the same file.
- **Dialogue files:** `dialogtxt.dat` starts with two numbers (1 each) and the count. Then follow position and length for each text, then the texts in UTF-16, each character increased by 1.
  `dialogids.dat` contains length, name and number for each switch, then the same for the 490 conversations. The game never reads this file, it only knows the numbers.
- **`dialogs.div`** holds the branches (read completely in both languages on 2026-12-29, order of the fields from `0x10002f90` in `DivDialogSystem.dll`, SHA-256 `aa1ed27b…3a87`). All values are 32-bit numbers. It starts with 1, 6, 11
  and the count of conversations. Each conversation has its number, the count of its lines and the lines:

  | Field | Meaning |
  |---|---|
  | number | conversation × 65536 + line |
  | text | index in `dialogtxt.dat` |
  | first | 1 for a line that can open the conversation |
  | name | length and characters, always empty |
  | two numbers | not used by the DLL, according to OpenDivine |
  | four lists | each a count and the numbers of switches: must be on, must be off, are switched on, are switched off by this line |
  | ends | not clear: of the 1,741 lines with a 1, nothing follows after 1,176, but 357 still offer answers. So it does not simply end the conversation; perhaps it takes away the earlier answers |
  | once | presumably 1 if the line is said only once |
  | order | rank among several lines, 0 counts as 1,000,000 |
  | one number | not known |
  | active | the line only appears if this is 1 |
  | links | a count, then kind and number of each following line; 2 offers an answer of the hero, 3 is what the other one says, 5 makes an inactive line active (all 294 inactive lines have such a link, no active one has). 1 and 6 seem to take a line away, for now or for good |

  A switch the DLL does not know counts as off (`0x100040a0`).
- **Only in GOG:** the folder `dynamic`, the English texts and some configuration and additional files. Under
  `static` the CD version lacks nothing.

## Renderer as a replaceable DLL

At startup, `div.exe` loads one of four DLLs with `LoadLibraryA` and gets 15 functions via
`GetProcAddress`. The game therefore already has a separation point for a new renderer.

| DLL | Identification | Technology | Configuration |
|---|---|---|---|
| `slash1.dll` | Direct3D 6 R | Direct3D 6 | `slashed-d3d6.cfg` |
| `slash2.dll` | Glide 3.x R | 3dfx Glide | `slashed-glide.cfg` |
| `slash3.dll` | DirectX R | newer DirectX | `slashed-directx.cfg` |
| `slash4.dll` | Software R | DirectDraw | `slashed-software.cfg` |

The exports are `Init`, `Shutdown`, `InternalApplyConfiguration`, `GetIdentification`, `GetInfo`,
`GetDate`, `GetMajorVersion`, `GetMinorVersion`, `GetResolutions`, `StartFrame`, `EndFrame`,
`GlowDrawLine`, `GlowDrawRect`, `GlowDrawSquare` and `GlowDrawQuad`, all with the prefix `DllSlashed`.

The exports alone are not enough. `DllSlashedGetInfo(type)` returns C++ objects that the game calls through their
vtables. A custom renderer must reproduce them. `div.exe` gets them at `0x557b40` (verified; class names from
div_slashopt `ref.txt`):

| Type | Stored in `div.exe` at | Class |
|---:|---|---|
| 0 | `0x746a58` | `CSpriteContainer`, draws floor and sprites |
| 1 | `0x746a50` | `CTextureCacheWrapper` |
| 2 | `0x746a54` | initialisation status |
| 3 | `0x746a5c` | `CVideoMem` |
| 4 | `0x746a60` | unresolved |
| 5 | not stored | configuration; width and height at `+0xc` and `+0x10`. The game also writes to it (`+0x2c`). |

`lighting.md` calls `0x746a58` type 5. That is wrong, it is type 0.

### Images arrive individually in the renderer (verified)

This was the open core question for [ADR 0001](adr/0001-technical-approach.md). The path of an image:

1. `0x4e9850(index, bank)` on the image manager `0x658bd8` returns the loaded entry. The pointer to the pixel data is
   at `+8`. If the entry has the flag `0x10`, the function first composes it from several images on the first request
   (`0x4e97e0`, `0x50ac10`, `0x557dd0`), replaces the pointer and clears the flag.
2. The floor (`0x59d9d0`) gets each tile from bank 2 and passes this pointer to `CSpriteContainer`, vtable `+0x1c`.
   An overlay is passed as a second image in the same call.
3. Sorted sprites of the world draw themselves through their own method `0x5468a0`. It passes the pixel pointer with
   position and depth to vtable `+0x20`. If the field `+0x24` is set on the object, this pointer goes to the renderer
   instead of the bank image. Who sets the field is open.

So the renderer sees the pointer, not bank and index. A pure plugin DLL is not readily sufficient for the mapping.
Possible ways:

- Observe `0x4e9850` in `div.exe`. For composed images, `0x4e97e0` and the individual images must be observed as
  well. Some drawing sites get their pointers from their own tables, for example `0x4c505c` and `0x538315`.
- Recognise the image content by hash. **This is what `renderer/` does**, with the unpacked pixels. A hash over the whole block fails: on loading, `0x558290` inserts absolute
  addresses, and depending on the setting, `0x5592f0` converts the pixels from RGB565 to RGB555. Only the pixel block
  may be compared, taking the color format into account.

The [trace](#trace-in-the-running-game-measured) uses a third, simpler way: searching for the pointer in the tables.

Not every image comes unchanged from a bank:

- The game composes figures from up to five layers (`static\heroes`, 872 MB) in RAM and draws the result.
  How is described under [Figure layers](#figure-layers-staticheroes-verified).
- `0x559340` builds a new image from two images at six sites.
- **Effects on individual images** (verified on 2026-12-24): `0x4903a0` (`thiscall`, five arguments, four call sites, of which `0x44a614` and `0x59e730` for the world) sends an image through a
  chain of effects and returns a modified copy, or 0 without an effect. One of them is `0x490c90`: it copies the image into its own
  buffer and tints it pulsating red when the mouse points at it. The buffer keeps its address and is refilled continuously. The outline
  stays the same.
- `0x556a80` copies an image by CPU into a 16-bit buffer in RAM (more than 70 call sites). It does not occur in the two
  drawing paths for floor and sprites named above; what the buffers are used for in detail is open.
- At least one effect (poison, `screen-effects.md`) locks the frame buffer and writes back recolored pixels. A
  custom renderer probably needs a readable and writable buffer for this.

### vtable of `CSpriteContainer`

Offsets and the number of call sites found are verified (`scripts/analysis/count_renderer_calls.py`, the script could
not assign 97 of 317 sites). The purposes are interpreted.

| Offset | Sites | Purpose |
|---|---:|---|
| `+0x18` | 10 | scroll offset |
| `+0x1c` | 9 | floor tile, 8 arguments |
| `+0x20` | 16 | sprite with position, depth and flags |
| `+0x28` | 43 | image at screen position, 8 arguments, presumably user interface |
| `+0x44` | 11 | one floating-point number, set before each floor tile |
| `+0x7c`, `+0x94` | 3, 4 respectively | ambient light (according to `lighting.md`) |

Other offsets in use: `0x2c` to `0x40`, `0x48` to `0x64`, `0x6c`, `0xac`, `0xc4` to `0xe8`, `0x114`.

### Trace in the running game (measured)

Measured on 2026-12-22 with `tools/renderer-trace`: main menu and a few minutes of the game world, 11,200 frames,
software renderer, 1600×1200. All calls went unchanged to the original, the game ran normally.

| Call | Images | Bank and index found | Rest |
|---|---:|---:|---|
| Floor `+0x1c` | 4.94 million | 100 %, all bank 2 | none |
| World sprites `+0x20` | 1.55 million | 82.3 % (banks 0, 1 and 14) | 17.7 %, almost only roof tiles |
| User interface `+0x28` | 0.37 million | 22.5 % (banks 3, 8 and 12) | 27.0 % composed by `0x559340`, 50.5 % unknown |

- The DLL finds bank and index by searching for the image pointer in the tables of the image manager `0x658bd8`. This
  needs no change to `div.exe`. Only to recognise composed images does it redirect two functions in memory
  (`0x4e97e0`, `0x559340`); the file stays unchanged.
- 854 recognised sprites have the same dimensions in the game as in the index, none deviates.
- **Roofs** come through the field `+0x24` and are therefore missing from the tables. In the 18 individually recorded frames,
  512 of 517 unknown world sprites were tiles of up to 64×64 in a fixed grid. By position and size, 378 of them match
  exactly one roof in `roofs.000` (no. 0, 1 and 8), the others match several. Roofs can therefore be recognised by their tile
  pattern, or more simply by content ([lists](#floor-and-sprite-lists-verified)). Where the remaining five individual images come from is open.
- **Bank 14** is only created in the game. All 674 images seen are built from layers, mostly around 36×97 pixels. Each
  individually recorded world frame contains exactly one of them, in the centre of the frame: the player character. Other figures
  presumably come from bank 1.
- Floor and sprites fill the full 1600×1200. The game almost always omits what lies completely outside. A larger
  view therefore needs a larger internal resolution.
- The measurement used an earlier state of the DLL that wrongly marked individual images of banks 0, 1, 2 and 12 as
  composed. This does not affect the mapping of bank and index.
- The sorter takes at most 1,023 sprites per frame (`0x54704a`). The trace had up to 338.
- The unknown images of the user interface come from ten sites, three quarters of them from `0x49456d`: single letters, see
  [Interface images](#interface-images).

### Startup under Windows 11 (verified)

- `slash1.dll` (Direct3D 6) crashes on the Intel Iris Xe in the driver `igc32.dll`, even without our DLL.
- In windowed mode, `slash4.dll` shows an image squeezed to half width in wrong colors, because it writes 16-bit pixels
  to a 32-bit desktop. In full screen this was no longer noticed.
- `slash4.dll` (software) exits right after startup if the compatibility mode `DWM8And16BitMitigation`
  is missing. With it, the game runs in a window. Windows records the mode per file path; after moving the file it is missing.
- In the files `slashed-*.cfg`, width is at `0x0c`, height at `0x10`, full screen at `0x14`. `slashed.cfg` selects the
  DLL, counted from 0.

### Output of `slash4.dll` (verified)

Read in the code on 2026-12-23 and confirmed in the game with `renderer/`.

- From DirectDraw the DLL needs only `DirectDrawCreate` and `DirectDrawEnumerateA`, plus a few methods of the first
  interface version. It sets the brightness through `IDirectDrawGammaControl` (`0x10024040`); it asks for `IDirectDraw4` only
  for the capabilities. It never releases the back surface itself. It writes its image by CPU to an RGB565 surface. `EndFrame` shows it with `Flip` in full screen,
  with `Blt` in a window.
- Full screen works only with a resolution from `EnumDisplayModes`, at least 640×400 and 16 bit. The DLL and the game accept
  widths such as 1232.
- The DLL creates the window, `div.exe` supplies the window procedure `0x40c890`. If the window loses focus, the
  game sets `0x658d00` and stands still. On every activation it briefly switches to 640×480 and back,
  or to 800×600 instead if the image width is 640 or 1024 (`0x40cb72`). If the field `+0x28` of the settings is set, the
  switch is skipped. In a cutscene the world stays black after such a switch until the conversation
  ends; only the conversation is drawn (seen on 2026-12-25 in Aleroth, in front of the healer's house). Our renderer needs no
  switch and jumps from `0x40cb4a` to `0x40cc2e` (`game_windows.cpp`).
- Around the switch the game saves the fog over unexplored land to `shroud.tmp` (`0x40c110`) and loads it again (`0x40c120`), which
  uses the position of the hero. The black world is probably fog around the camera, which is elsewhere in a cutscene; not measured.
  Videos save, switch and load the same way (`0x40d1d0`), and that is unchanged.
- The game reads the mouse position at three sites with `GetCursorPos` and `ScreenToClient` (`0x4a224b`, `0x4a265c`,
  `0x4a30bc`).
- For `WM_ACTIVATE` the game compares the whole `wParam` with 0 (`0x40caad`). A window that is minimized sends a number other than 0, so the original takes it for active and goes on. Our renderer passes 0 on.
- Clicks reach the game only as messages of its window. It asks `GetAsyncKeyState` for Ctrl, Shift, Alt and Caps Lock only, so a click on a frame around the picture does nothing in the game. It hides the pointer of Windows once
  with `ShowCursor` (`0x40d9e2`). The class of the window has `CS_NOCLOSE`, so Alt+F4 does nothing. `WM_CLOSE` goes on to Windows, which destroys the window, and `WM_DESTROY` ends the game without a question (`0x40cc88`).
- The game evaluates keys on release (`0x40cd4c`). `0x6496dc` discards a release that was not preceded by a press. Anyone
  intercepting a key must therefore also intercept repeats and the release.
- `sinfo.000` contains the value 2 at `0x04` after a clean exit and 1 while the game is running. If it is 1 at startup, the game asks
  whether to reset the configuration.
- World and user interface are separate: the floor comes through `+0x1c`, world sprites with positive depth through `+0x20`, the user interface
  through `+0x28` with negative depth from −1000 (mouse pointer −32766). The game draws part of the user interface before the sprites; the two
  therefore cannot be separated by time.

### Floor and sprite lists (verified)

Read on 2026-12-24 with Ghidra (`scripts/analysis/DumpDecompiled.java`) in `slash4.dll` (hash above) and confirmed in the game with the HD textures in
`renderer/src/hd_world.cpp`. After drawing (`+0x3c`), the container still holds the finished lists, in the order of the original.

- **Floor:** object at container `+0x10`. Image width and height at `+0x14` and `+0x18`, camera at `+0x2c` and `+0x30`, the same rounded down
  to 64 at `+0x34` and `+0x38`. `+0x3c` points to pointers to the cells, row by row; if `+0x58` is set, each row has one
  more cell. Cell: `+0x58` base tile (raw pixels), `+0x5c` overlay (sprite), `+0x6c` not equal to 0 means empty.
- **Sprites:** object at container `+0x18`. `+0x40` points to pointers to the entries, `+0x7c` is their count. A second list of the same
  kind is at `+0xb0` and `+0xac`; its entries start directly with the parameters. Sorting is by descending depth.
- **Entry:** `+8` not equal to 0 means it comes from an earlier frame. The parameters follow from `+0xc`: image, x, y, then flags at `+0x10`,
  depth at `+0x24`, opacity at `+0x28` (all relative to `+0xc`). The lit image is at `+0x78` or `+0x7c` of the entry.
- **Opacity** has four levels: opaque from 0xe0, three quarters from 0xa0, half from 0x60, one quarter from 0x20, nothing below that.
- **Flags:** `0x20` mirrored horizontally and `0x40` vertically, `0x200000` additive, `0x4000`, `0x8000` and `0x800000` single-colored or
  blended with its own color, `0x2000` without `2` floor overlay, `8` casts a shadow
  (the image itself is drawn normally), `0x10000` and `0x80000` only shadow, `0x100` highlight under the mouse (interpretation).
- **Shadows** (read in `slash4.dll` at `0x25d70` and `0x26640`, seen in the game on 2026-12-25): outdoors an image with flag `8` gets a second entry with flag `0x10000`, depth 100000 and
  opacity 0x80. Otherwise, for example the player in a house, the image draws its shadow itself. Upright things have flag `0x80`, their shadow entry `0x20000`: the outline
  at half the height, whose upper edge is moved to the right by a quarter of the height. Others show the plain outline. Both are moved by a quarter (x) and half (y) of the value at `+0x20`
  of the parameters, presumably the height above the floor.
- **Sprite in memory:** width at `+8`, height at `+0xa`, from `+0xc` for each row the number of runs (2 bytes), pointer to the pixels, for each run
  start and length, then 2 bytes. This is the file format with addresses instead of offsets.
- The pixels in memory are the same as in the banks and in `roofs.000`. A hash over the content therefore finds floor pieces,
  objects and roofs without bank and index; in the packs, only 286 of 44,236 image contents occur more than once.
- `div.exe` is not marked for more than 2 GB of address space. In the village, around 800 to 1000 MB of it are in use. With the
  flag set (`IMAGE_FILE_LARGE_ADDRESS_AWARE`, byte `0x126` from `0x03` to `0x23`) it gets 4 GB
  (SHA-256 then `4b4f0f2a84e5e1236953ea9f8f0d7018d72b701788439cac223d58b93b0b85bc`). On 2026-12-24 it also ran with this when the
  entire free range below 2 GB was blocked: loading, walking, inventory, map. Combat and changing location have not been tested this way.

### World image and mouse (verified)

Read in the code on 2026-12-23 and confirmed in the game with the zoom in `renderer/src/layers.cpp`.

- `0x4ab4a0` is the loop for one frame. `0x4a9df0` draws the world (call at `0x4ab561`). The camera is in the object
  `0x658c04` at `+0x4a0` and `+0x4a4`; the object's first field points to the mouse (position at `+0x20` and `+0x24`).
- In the middle of this, `0x4a3fd0` calls the user interface at `0x4a40d5` (`0x526f10`, depth from −1000).
- **Names of things while Alt is held** (read on 2026-12-29): `0x4a5190`, called while the world is drawn (`0x4a9ee4`), works out each place as position minus camera and puts the text into a list at `0x6e00f0`. The list is drawn only later,
  by `0x4f1c30` (called at `0x4ab5f3`), on top of the interface. The function also looks for the mouse in the area of each text; the thing found goes to `+0x540` of the game object. `0x4f1b10` keeps the shown text inside the picture, the area for the mouse stays where it was, so a name held at the edge cannot be clicked there. **Text over a character** (class
  `CNPCTextPlate`, drawing at `0x530a00`) is a part of the interface and uses position minus camera as well. `0x530ab0` puts its picture together in memory: black, the text, and the frame on top, which covers the rim of the text.
  At another zoom than 1.0 our renderer converts the places of both (`addName` and `drawPlate` in `renderer/src/layers.cpp`), and leaves out the names of things that are completely outside of the screen.
- After that follow the sorted sprites (`0x547000`) and further parts related to the camera: `0x4c72b0`, `0x4ccc20`, `0x4a9f50`,
  `0x4a9d60`, `0x4f5540`.
- `0x75182c` describes the loaded part of the world: size in cells of 64 pixels at `+4` and `+8`, origin at `+0x3c` and
  `+0x40`. 4096×4096 pixels were measured. Zoom 0.5 therefore fits inside.
- The game remembers which object is under the mouse while drawing. To do so it compares a rectangle in `0x658be4` from `+0x30`
  (left, right, top, bottom) with the image positions of the sprites. Mouse and camera are added by `0x4a25e0`,
  `0x4a8320`, `0x505bc0`, `0x4a6360`, `0x4a81d0`, `0x4a7480` and `0x4cd5a0`. The list comes from the code and one measurement; it is not
  proven to be complete.
- The renderer stores discovered places in the container: object at `+0x1c`, memory block of 0x80601 bytes at `+0x4054`. The methods
  `+0xd4` to `+0xec` read and change it.
- `+0x48` to `+0x5c` of the container register lights for one frame and receive pointers to light objects of the game. `+0x6c` registers a
  function with a depth that the renderer calls back while drawing (`+0x3c`), before the first sprite that is nearer; lightning is drawn this way, see [Spells](#spells).
- `0x4a9600` writes screenshots from the video memory (`CVideoMem`). `0x4a9350` and `0x4a9690` also read it;
  they create `dynamic\shot.xxx`.
- `+0x3c` and `+0x40` of the container receive the video memory (`CVideoMem`) as an argument.
- **Pause** (2026-12-29, read in the running game): the clock `0x658c44` counts the steps of 25 ms, done at `+0x00` and due at `+0x04`. `+0x18` is 1 while the game is paused, by the space bar or after
  saving through the menu. Then no steps happen, but pictures are still drawn. Explored places are only uncovered in such a step. So a teleport during a pause to a place not explored before shows
  a black world until the pause ends. `0x5327f0` sets the pause and `0x505b20` ends it, but not while the counter `0x744790` is above 0. `0x505b40` tells whether the flag or the counter is set.
- `0x4a9be0`, called at `0x4a9f1c` during the drawing of the world, writes the sign for the pause into the upper right corner of the picture, at x = image width minus its own width and y = 0.
  It asks `0x505b40`, and stays away if `+0x108` of the settings (`[0x65b3d0]`) is not 0.
- The small map (`CMinimapPlate`, vtable `0x60d19c`, 200×200 pixels) opens at x = image width minus 232 and y = 32 (`0x44e850`, read on 2026-12-29). It can be moved with the mouse. The size of a window is at `+0x08` and `+0x0c`.
- **Scenes of the story** (2026-12-29, read in the code and in the quest logic, the first one seen in the game) block saving: a command of the story sets `+0x4ec` of the object `0x658c04` to 0 (`0x4a6c30`). They also switch off the darkness over unexplored places. The first visit to map 2 is
  such a scene, too: it hides items of quests, and ends when the last one is in its place.

### Values of the player character (verified)

Read on 2026-12-24 in `div.exe` 1.0.0.62 and confirmed in the game with `renderer/src/cheats.cpp`. The starting point was the OpenDivine notes
`stats.md` and `progression.md`.

- `0x658d50` points to the manager of all characters: array of pointers at `+0xc`, count at `+0x10`. The player character is the first, its
  vtable is at `0x6098cc`. Its values are attached at `+0x2c` (vtable `0x61ce98`). In `+0x220`, `0x180` means dead or dying.

| Value | current | maximum |
|---|---:|---:|
| Health | `+0x04` | `+0x0c` |
| Mana | `+0x08` | `+0x10` |
| Stamina | `+0x8c` | `+0x90` |

| Attribute | base value | with equipment and spells |
|---|---:|---:|
| Strength | `+0xa4` | `+0x80` |
| Agility | `+0xa8` | `+0x84` |
| Intelligence | `+0xac` | `+0x88` |
| Constitution | `+0xb4` | `+0x90` |

Constitution with equipment and maximum stamina are the same field; the game calls it `MaxStamina`.

- Stamina has a finer store in the character itself, at `+0x354`: 300 for each point. Running takes 5 of it at a time (`0x442285`), a special attack 1,500, and at 0 the character stops running (`0x441797`). `0x42af30` limits
  the store to the maximum and writes a 300th of it to `+0x8c` of the values (`0x42b12e`). So a change of `+0x8c` alone does not last (read on 2026-12-29).
- **Carried weight** is in the character itself, at `+0x1a4`. The limit is not stored: it is (strength + 80) · 20, with the strength at `+0x80`, and where things are picked up or moved 1,000,000 for everyone whose number at `+0x28` is not 0. Eight places calculate it
  anew: `0x41c291` (may the hero pick this up?), `0x41cfb2`, `0x41d165`, `0x41de0c`, `0x41e15f` and `0x422d06` (something was added or taken, the last one only knows 75 % of the limit), `0x42b00b` (once per tick) and `0x52de87`
  (the status window). Above 75 % the bit `0x40000000` at `+0x220` is set and a warning appears; above the limit the lowest bit at `+0x224` is set as well, the change of the finer stamina per tick is set to −10, and nothing more can be picked up. The query
  `PlayerWeight` of the story exists, but no rule uses it (read on 2026-12-29).
  Things given by our cheat window count only after the next thing is picked up or moved. The cheat for the limit replaces the multiplication in all of these places but `0x52de87` (`kWeightSites` in `renderer/src/cheats.cpp`).
- Level at `+0x1c`, experience at `+0x94`. Level L requires `1000 · (L³ − L) / 3` experience.
- The game calculates the maximum values from the base values, with the method `+0x04` of the values (`0x55b9b0`). Anyone changing a base value must
  call it afterwards. `0x508440`, where the game enters distributed points, does the same.
- Experience is awarded by `0x42aaf0(amount, enemy)`, method `+0x50` of the character; enemy −1 means without an enemy. The function raises the level, grants
  points and fills life, mana and stamina up to the previous maximum values.
- Hits go through three methods of the character: `+0x20` (`0x418550`), `+0x24` (`0x417550`) and `+0x28` (`0x417b40`, one more argument). All of them subtract the life
  **and** check for death immediately.
  Refilling life afterwards would be too late for a fatal hit. In the middle of a hit the game can recalculate the values (`0x55b9b0`) and limit
  life to the maximum.
- The drain of life (`0x4d7cd0`, write at `0x4d7f08`) takes life without these three methods and leaves at least 1. Methods of the values take life, too (`0x55ae2d` to `0x55ded7`,
  nine places); presumably they are called from the three methods, which was not followed. Mana is taken at `0x415a67`, `0x421f5b` and `0x4d6c9c`,
  stamina at `0x442ea1` and `0x443232` (search for writes in the disassembly, 2026-12-26).
- **Points for attributes** ("bonus points") are kept outside the character, by its number (16 bit at `+0x214`). `0x52b7e0(number)` returns them, `0x52b820(number, change)` adds or
  takes. The highlighted button in the bar is set by `0x5207f0`, method of the status window from `0x51f8f0`. When saving they go to `+0x41c` of the character.
- **Wear** arises in combat at three sites, each of which first calls the random function `0x5e5dec`: `0x55a637` and `0x55cbf3` (attack, 1 in 50 per piece) and
  `0x55a8a3` (hit, 1 in 20). The equipped pieces are in the values from `+0xf0` (eleven pointers), their durability at `+0x1c`, the maximum at `+0x18`.
- **Teleport:** method `+0x0c` of the character (`0x4409b0`) with cell x, cell y and map (0 to 4, −1 for the same one). World pixels convert to cell x = (x + y) / 32 and
  cell y = y / 32. For a different map, `0x57d200` loads it. The current map is at `+0x284`, the position at `+0x04` and `+0x08`
  (plus `+0x1c` and `+0x20`).
  The camera stays where it was, unless the game has to load another part of the map. `0x4a3d20(x, y)` with `this` = `[0x658c04]` moves it. To center the hero, `0x49aa11` passes
  x = `[+0x04] + [+0x1c]` minus half the image width and y = `[+0x08] + [+0x20] − [+0x14]` minus half the image height.
- **Where a character can stand** (read and measured on 2026-12-30): the teleport does not check its target. `0x428f40`, which does the work, reads no flags of the cell, so walls and the black are possible, too. The cells for walking are in the
  object `[0x74eca0]`, at `+8`: 8 bytes each, number = cell y × 1024 + cell x, with the diagonal cell x from above. Flags are at `+2`: 1 blocked, 2 blocked for the player, 4 closed door, 0x10 somebody stands there (meaning according
  to OpenDivine; in the game the cell of the hero always had 0x10). The height of the ground is 4 × (byte `+6` + byte `+7`) and gets into `+0x14` of the character, who is drawn that much further up.
  A step onto a cell with flag 0x400 is refused by `0x56f3c0` if byte `+6` + byte `+7` there exceed byte `+6` of the start by more than 80. Cells share edges at (cell x ± 1, cell y) and (cell x, cell y ± 1).
  A character stands at x = 32 × (cell x − cell y), y = 32 × cell y + 16. The black outside of rooms (picture 274 of bank 2) is mostly not blocked, and nine named places lie on it, in rooms made of things.
- **Rules of the quest logic** (2026-12-29, tried with the `OsirisDLL.dll` of the game through `scripts/analysis/play_story.py`): a rule whose condition `NOT fact` becomes true because the fact is taken away runs again at that moment,
  if its other conditions are facts too. A rule that starts with an event does not. A goal that has ended runs none of its rules any more, so the rule that ends it has to be the last one for its event. Merging a saved game with a newer logic runs no
  rules, so a new rule on facts that are there already needs an event of its own. `Drop` (`0x51511c`) takes the item out of the inventory of the character and puts it on the ground where he is; it does not ask whether he is alive, and if he does
  not have the item, it only writes a line to the log.
- **Deaths, talks and control in the story** (2026-12-29, read in `div.exe` 1.0.0.62 and seen in the game):
  - `NpcKilled` comes only from the functions for hits (`0x510100`, called at `0x41773f`, `0x417f55`, `0x418708`, `0x4d035b` and `0x4dd170`; the first two only if there is a killer). The command `Kill` does not report the death, so the story itself has to write `Dead(…)` after it, as it does in many of its own scenes.
  - A character on another map gets nothing from `PutObjectInInventory`, and `Drop` then finds nothing to drop. An item dropped stays on the ground when the hero leaves the map and comes back, while the game takes the body away.
  - A timer of the story counts ticks of the game, about 40 per second.
  - `InterfaceDisabled` is a switch at `[0x658c04] + 0x47c`: 0 free, 1 locked, 2 a talk is open. While it is locked, the menu does not offer to save. While a talk is open the command only changes what its window restores (`+0x54`, for a monologue `+0x40`).
    But a talk that began while the switch was 1 sets it to 1 again at its end (`0x4724eb` and `0x4726bc`, for a monologue `0x4fb947` and `0x4fb7e7`), whatever the story has done meanwhile. So the story has to free the control after
    `DialogEnds` or after the last event of the monologue.
- **Named places** are in `global/location.000` (1,602, story), `.001` (225, stairways up and down) and `.002` (464, enemies). Each entry has four numbers
  (x, y, map, length of the name) and the name.
- **Items** are put into the inventory by the script command `add # instances of object # to inventory` from `0x434819` (confirmed in the game on 2026-12-25). The character's inventory is a pair
  of number (`+0x240`) and manager (`+0x244`, array at `0x658c0c`). `0x4afb70` opens it, `0x4b0cd0(x, y, object, values, −1, 0, 0)` places the item, `0x4aee90(1)` closes it
  and reports whether the inventory object is to be released (`0x4af2a0`, `0x4fa540`). The function stacks identical items up to 50,000 pieces.
- The values are the first 20 bytes of the object in the catalog (`static/objects.000`, in memory at `[0x658bdc] + 0x1c`): four bytes of flags, then their
  numbers. `0x5918b0` reads a number, `0x5919e0` writes it. Bit 3 is the quantity, bit 18 means movable, bit 19 own values such as damage and durability, bit 30
  container.
- A piece of equipment gets damage, durability and the like only with `0x57a970(object, values, 1, 1)`, `this` = `0x750cfc`; a last argument of 0 instead creates a
  random piece according to the character's level (only read). The game stacks pieces without own values, even swords.
- **Gold** is an item with a quantity, but only object 773 is money (read in `div.exe` 1.0.0.62 and confirmed in the game on 2026-12-28). `0x41c380` adds up the gold of a character and skips every
  other object, `0x4b1d60` pays out sold items as object 773. Most objects from 774 to 810 also belong to the gold class (`0x22` at `+0x18` of the object in the catalog) and look like piles or single coins. In the
  inventory they do not count as money: the trade window did not even list 12,000 pieces of object 797.
- **Names of the objects** in the game language are returned by `0x504cf0(10, object)` with `this` = `0x744784`. If a text is missing, the pointer from `0x650fc8` is returned.
- `set hitpoints # #` and similar texts in `div.exe` belong to the reader of the class files (`agentclass.cpp`), not to a console.

### Skills and spells of the player character (verified)

Read on 2026-12-26 in `div.exe` 1.0.0.62 and confirmed in the game with `renderer/src/skills.cpp`, for three skills. Spells are skills, too.

- `0x7467fc` points to the manager: array of pointers to the skills at `+0x04`, their number (96) at `+0x08`, points not spent yet at `+0x20`.

| Field of a skill | Offset |
|---|---:|
| Name in the language of the game | `+0x04` |
| Value, 20 per rank; a learned skill has rank value / 20 + 1 | `+0x20` |
| Number, for `0x544140` | `+0x2c` |
| Id, for `0x5443c0` | `+0x30` |
| Learned | `+0x34` |
| Bought with points, 20 per rank, at most 100 | `+0x4c` |

- `0x5421f0(count)` gives points, or takes them if the count is negative. `0x5443c0(id)` raises a skill by one rank or learns it, and takes one point.
- `0x544140(number, −20)` lowers a skill when equipment is taken off. It does not go below what was bought. After lowering `+0x4c` by 20 first, it also takes back a bought rank and
  forgets the skill at 0. All three are methods of the manager.
- Some skills change the values of the character, so the game has to calculate them again (`0x55b9b0`).

### Darkness of undiscovered places (verified)

Read on 2026-12-25 in `slash4.dll` and `div.exe` 1.0.0.62. The object for the darkness is attached to the renderer's container at `+0x1c`. At `+0x4054` is the
pointer to the map of discovered places, at `+0x14068` a switch for whether undiscovered areas stay dark at all. The method `+0xac` sets it; the game calls it at
`0x511f50`, among other places, when a conversation reveals the surroundings.

Read on 2026-12-26 and confirmed in the game with `discover` in `cheats.cpp`: the map of discovered places has 1025 rows of 513 bytes, one for each corner of the cells of 64 pixels. The game
gets it with method `+0xdc` of the container (`[0x746a58]`).

- Bits 0 to 3 are the darkness, bit 4 is set together with them; both are 0 where the player has been. `0x53f0b0(x, y, 1)` clears both for one corner.
- From y = 0x4000 on, `0x53f260` keeps a copy of bit 4 in bit 6 and of the darkness in bit 5, and then the game sets bits 0 to 4 and bit 7 for what it hides: everything outside the
  room of the character (`0x53f2b0`), or in the open 128 rows from y = 0x8000 (`0x53f740`). `0x53f190` restores bits 0 to 4 from the copy. So bits 5 and 6 have to be cleared where
  bit 7 is set.

Zoom and HD draw the world with a copy of the renderer. The switch applies per copy. In the game it was
1 for the main instance and 0 for the copies, so HD showed places that were black in the original. Presumably a change of the image size re-creates only the main
instance, and its constructor sets 1. `layers.cpp` therefore transfers the switch for every frame.

### Program exit (verified)

Read on 2026-12-25 in `div.exe` 1.0.0.62. `DllSlashedShutdown` is stored as a pointer at `0x746a18` and is called at two sites: at the end of `WinMain` at `0x40e3ac`
(return address `0x40e3b2`) and at `0x557beb`, when the game reloads the renderer. After that, `WinMain` cleans up a few more objects and returns, `exit` writes open files,
and Windows notifies the DLLs of the end.

Our renderer recognises the first case by the return address, leaves its textures in place and ends the process with `TerminateProcess` as soon as it is notified of the end
in `DllMain`. Compared: on exit the game writes the same files as before. The exit code is therefore always 0.

### Animated objects (verified)

Read in `div.exe` 1.0.0.62 on 2026-12-25 and confirmed in the game with `renderer/src/flames.cpp`.

- The objects of the world are records of 0x6c bytes, reachable through `[0x658bdc] + 0x20`, their number at `+0x28`. A record holds the number of the object in the catalog at `+0x24`,
  flags at `+0x30`, the number of the current picture at `+0x44` (16 bit) and the animation at `+0x48` (−1 for none, index into `APackedi.1`).
- At `+0x1c` and `+0x20` is the position in the world. It is that of the current picture and moves with it, so it is no fixed point of an animated object; x equals the x drawn,
  y is about 100 larger for lamps on a wall (seen in the game on 2026-12-25). At `+0x60` is the address of the pixels drawn last (set at `0x59e73b`), before any effect. `+0x68` points to
  the sprite of the object: `+4` is 0 if it was not drawn in this picture, `+0x24` is the copy with an effect, if there is one. `collectObjects` in `flames.cpp` uses this to tell lamps from other objects.
- `0x59e39d` picks the picture to draw: with an animation through `0x4e7ab0(animation, picture, 1)`, otherwise the image of the object.
- `0x582cc0` moves all animations on, called from `0x4a735b` and `0x5a5a23` once per tick. A second main loop gets there from `0x4aa9fc` through `0x49c440`, if `[0x658cfc]` is 1; what it is for is open. An object that loops gets (picture + 1) modulo the number of pictures at
  `0x582f25` to `0x582f36`; the number comes from `0x44d920`. So there is a new picture with every tick, without any speed per object.
- Bit 11 of the flags (`0x800`) marks a light; `0x59e423` creates the light source from it. Of the 115 looping animations, torches, fires, candles, lanterns, glowing crystals
  and glittering items carry it. The glittering ones also have `sb_twinkle` (`0x200`) at `+0x1c` in the catalog and pause between two rounds. Four fires carry no light: animations 50, 101, 103 and 104.

### Windows and moving items (verified)

Read in `div.exe` 1.0.0.62 on 2026-12-25 and confirmed in the game with `renderer/src/game_windows.cpp`.

- `0x745454` holds the windows in layers: array of pointers at `+4`, number at `+8`. A layer has its windows at `+4` (12 bytes each: window, x, y; the first one is on top), their number at
  `+8` and at `+0x38` whether it is visible. `0x5270c0(name, 0)` finds a window by its name.
  `0x527070(x, y)` tells whether a visible window covers a position of the picture. For the status bar it goes by the shape of the image; its size in the object is 0.
- Layer 1 holds the ordinary windows, layer 2 the status bar. Save dialog and full-screen pages hide layer 2.
- A window has its name at `+0x1c`. A 1 at `+0x18` makes `0x526da0` remove it with the next picture; the game does the same when the player closes it.
- The class tells what it is: `CInventoryPlate2` (vtable `0x6196c4`) for the inventory and all containers, `CDIVINITYTogglePlate` (`0x618dd4`) for status and equipment, `CTextBookPlate` (`0x618a84`)
  and `CImageBookPlate` (`0x618ac4`) for books, `CTradePlate` (`0x619f3c`) for trade.
- An inventory window leads to its inventory through `[+0x30] + 0x14`. The inventory has its number at `+0x10`, the number of its items at `+0xc` and its manager at `+0x18`, whose own number is at `+0x14`.
- `0x507870` moves an item. `this` is `[0x658bf0]`, the arguments are a pointer to six numbers and 0: number of the source inventory, position in it, target figure with bit 31 set, manager of the
  source, −1, −1. The story uses it. The figure gets the item through `0x42eee0`. It does not check the weight.
- A click on an item in a container goes another way. With bit `0x800` at `+0x1c` in the catalog, or while pickpocketing, it is taken at `0x5220cf`: `0x517ba0` asks whether the hero can carry it, limit (strength + 80) · 20,
  then `0x507710` gives it to the hero. Other items are used through `0x508b70`. Dragging puts an item on the mouse pointer through `0x507780`.
  If `[0x658c38] + 0x18` is the number of the inventory, the hero is pickpocketing, and `0x4d1c70` counts the attempt and closes the window.
- `0x40cd4c` treats a pressed key. It first asks the full-screen pages at `[0x659f44]` (shown if the byte at `+0x30` is set) and `[0x659f18]` (`+0x28`), then the main menu at `[0x659f50]` (`+0x2c`).
  At the end ESC opens the menu.

## Weather and fog (verified)

Read in `div.exe` 1.0.0.62 and `slash4.dll` on 2026-12-25 and tried out in the game. Names of the classes according to OpenDivine (`weather.md`).

- **Fog on the floor** belongs to the tiles: bit `8` at `+7` of a cell of the world. Its strength follows the hour (`0x59da40`): it lies there by day, rises between 9 and 10 o'clock, falls between 19 and 20 and is gone at night
  (seen in the game at 2, 7, 13 and 21 o'clock on 2026-12-26). Before each floor tile the game passes the strength for this tile to `+0x44` of `CSpriteContainer`, 0 for no fog.
- The renderer keeps these values in the object at container `+0x14`: width and height of the picture at `+0` and `+4`, columns and rows at `+0x10` and `+0x14`, camera modulo 64 at `+0x1c` and
  `+0x20`, the values as floats at `+0x4c`. They are the corners of a grid of 64 pixels. Between them it blends, asks a noise with the time and lets the fog end up to 128 pixels above
  the floor (`0x15230`, `0x150a0`). If all values are 0 when the sprites are finished (`+0x2c`), the original draws no fog.
- **Rain and storm** hang at `[0x658c4c]`: pointers to the weathers at `+0`, their number at `+4`; 0 is rain, 1 storm. In a weather `+0x28` other than 0 switches it off. It has a centre (floats at
  `+0xc` and `+0x10`) that wanders through the world. It rains while the camera (`+4`, `+8`) is closer to it than `+0x20` (8192 at the start), most in the middle; `+0x14` is the
  strength (1 rain, 4 storm). The method that shows the lightning (`0x5982b0`, `0x597f00`) checks the same distance again. `0x5981a0` runs once per tick. Both are off in a new game; the story switches them with
  `0x597f50` (on) and `0x597f80` (off), called from `0x511b30` for the calls `StartStoryWeather` and `StopStoryWeather`. A second place, `0x4d8406` and `0x4d03cb`, also switches a storm on and off; what it belongs to is open.
- **There is no weather of its own accord**, neither by the hour nor by chance (read in the quest logic on 2026-12-29). The story only ever starts storms, never plain rain, and only in three places:

  | Goal | Starts | Stops |
  |---|---|---|
  | 390, talking tree | the hero enters `REGION_Talking_Tree` while the tree lives | the hero leaves it, or the goal ends |
  | 117, dragon rider | the scene with the dragon rider starts, in one of four regions | Zandalor brings the hero back to life |
  | 22, pocket universe | `z_pocket_universe_vase1` is opened | when the last of three short timers has run out |
- A storm rolls the dice with every tick while no lightning is shown (`0x597d60`): in 3 of 200 cases there is a new one, with thunder.
- The number of drops is in `0x741f20`, set again with every tick, at most 200 in each of three layers. `0x5012b0` draws them through `+0x28`, additive, from bank 4, and leaves out cells with bit `4`
  (indoors). It would also rain in the cellar at the start, whose cells lack that bit. Underground is the lower half of a map, y from `0x8000` (`0x59db04`). The drops are hardly visible in HD. `0x751824` counts up while it rains and darkens the light.

### Water (verified)

- Bit `2` at `+7` of a cell marks a floor tile that mirrors what stands on it: ponds and swamps, and the polished rock of a dream (pictures 224 to 238 of bank 2). The first two numbers of a cell (16 bit) are its floor picture and its overlay.
- `slash4.dll` collects these tiles as rectangles in the object of the floor (number at `+0x70`). If there are any, it draws upright things once more upside down below them, with flag `0x40` and half opacity.
- In the world files a row starts with 512 offsets of 16 bit, the cells follow after them, so 1024 bytes later. Marked cells per map: 2,644, 417, 19,655, none, 14,502.

### Spells

Read in `div.exe` 1.0.0.62 and `slash4.dll` and seen in the game on 2026-12-29. A spell can reach the picture in three ways:

- **Lines of light**, `DllSlashedGlowDrawLine(x1, y1, x2, y2, color, width at the start, width at the end, video memory)`. Lightning and the magic fire around the caster (seen with Burning Wall) consist of them. `0x4c6cf0` makes
  a jagged line of 8 pieces with random corners, anew for every picture, even during a pause. `0x4c6ea0` and `0x4c6e30` draw it; the second one starts with width 0. One spell takes 16 to 120 pieces per picture.
  The software renderer (`0x100243f0`) adds the RGB565 color to the picture, up to white. It is brightest in the middle and falls off evenly to both sides, over half the width. It measures the width level for steep lines and upright for flat ones,
  and ignores the width at the start.
  - Lightning (`0x538810`) is registered as a function with a depth, so walls and figures can cover it. The list is at `+0x8c` of the sprite list, with 12 bytes for each entry (depth, function, argument), the count at `+0x94` and the
    one that comes next at `+0x98`.
  - Magic fire (`0x4eda50`) is drawn after the sprites, on top of the whole world. It takes the video memory from `[0x746a5c]` instead of from the renderer. In our renderer that is the picture of the interface, so `takeGlowLine`
    (`renderer/src/hd_world.cpp`) sends the fire to the picture of the world.
- **Masks** (bank 7, one byte per pixel) are entries of the sprite list with the flag `0x8000` (color times mask is added) or `0x800000` (mixed: the mask is the opacity). The color is `0xRRGGBB` at `+0x2c` of the parameters.
  Opacity and mirroring do not apply. The flag `0x4000` (outline) is checked first. When lightning strikes, the game cuts such a mask (images 194 to 219) to the shape of the figure and
  changes its color with every picture.
- **Ordinary sprites** with colors of their own, for example the shield of Aura of Guarding: 114×108 pixels, flag `0x200000`, opacity `0xbf`.

`DllSlashedGlowDrawSquare` is called when lightning strikes, but does nothing in the software renderer. `GlowDrawRect` and `GlowDrawQuad` were not called by these spells.

## Quick save

Read in `div.exe` 1.0.0.62 and tried in the running game on 2026-12-30.

- `0x4a9fb0` runs once per picture of the world (jump at `0x4ab74b`). If `+0x46c` of the object `[0x658c04]` is not 0, it saves as `savegames\quicksave.<number>`; `sprintf` at `0x4aa05b` makes the name. `+0x468` opens the window for saving instead. In a game with several players (`+0xbc` of
  the settings) there is no quick save.
- Ctrl+S (`0x48ae40`) only chooses the number: the first one without a folder, otherwise the oldest, up to `MaxQuickSaveAmount` (`+0x110` of the settings).
- `0x4a6e90` tells whether saving is allowed. It is not if the hero is dead or dying (`0x180` at `+0x220`) or has no life left, if bit 0 at `+4` of the object at `+0x25c` of the hero is set, if `+0x47c` of `[0x658c04]` is set, during a conversation (`[[0x658c50]]` is not −1), if `[[0x658c40]+8]` is not −1,
  if `[0x7447dc]` is set, in a scene of the story (`+0x4ec` is 0), if the folder `savegames` is missing and cannot be made, or if `0x4d4050` finds an entry of kind 11 for the chosen figure in `[0x658c38]` (the object for magic; what kind 11 is was not looked up). If it is not allowed, the number stays and the game saves as soon as it may.
- For a new folder it asks for 120 MB of free space (`0x51e1b0`); an existing one is replaced without asking. The game pauses, `0x4a9350` and `0x4a9690` make the pictures, `0x502170` writes everything into `<name>.tmp`. At the end it deletes the old folder and renames the new one.
  If the old one cannot be deleted, `.tmp` stays and the old folder is incomplete.
- **Fights:** `+0x254` of a figure is not 0 while it attacks (the list of values the game can print calls it "Fighting"). Bit 1 of `+0x220` is its fighting mode and stays set after death.

## Frame rate and resolution

- `config.lcl` contains `game rate 40 fps`. The game clock counts ticks, 2880 for one game hour: `[0x658c1c]` has a count of ticks that goes on over the hour
  at `+0`, those left of the hour at `+4`, the hour at `+0xc` and 2880 at `+0x10`. Measured on 2026-12-25 over 15 to 20 seconds: 29.4 to 29.8 ticks per second at 60 pictures
  per second with VSync and at 64 without, 23.7 when the computer reached only 32 pictures. So a game hour takes about 97 seconds instead of the 72
  that 40 ticks would give. The main loop did not get beyond 64 pictures per second in this test.
- **Why the ticks get lost** (read and measured on 2026-12-30): `0x505a20` compares the time since the last tick (`+0x20`) with 25 ms (`+8`) once per picture. If it is longer, it counts the tick and starts anew from the current time, so whatever
  is above 25 ms is lost. At 60 pictures a tick therefore takes two of them, 33 ms. While standing this gives 30 ticks on a monitor with 60 Hz, 36 with 144 Hz and 40 with 120 or 240 Hz (calculated). Measured with 130 to 200 pictures: 35 to 37.
  `0x505bc0` then moves the world by one tick only, even if several have passed. Below 40 pictures the whole game slows down.
- **What goes by ticks:** `0x505bc0` holds everything that moves the world, from `0x505c50` to `0x506110`: figures, things, spells, weather (`0x5981a0`), the clock (`0x50bf40`). Stamina recovers per tick (`0x42af30`, 5 times the value at `+0x350` of the character). Health and mana did not come back by themselves within 14 seconds; poison was not followed. Windows, mouse and sound ask `timeGetTime` instead.
  More pictures than ticks need intermediate frames; faster ticks would speed up the game.
- `renderer/src/motion.cpp` keeps the rest, so the ticks are even ([game speed](../renderer/README.md#game-speed)). The object of the main loop is `[0x658c44]`: `+0x00` ticks done, `+0x04` ticks due, `+0x08` length of a tick in ms (1000 / `game rate`),
  `+0x18` pause, `+0x20` time of the last tick. Some durations are compared with the count of ticks (`0x51a09c`, `0x51a108`). `0x505b20` ends a pause and sets the time anew.
- The game reads `config.div` before it loads the renderer. `0x48c6f0` writes it with the size read at the start, apparently when options are confirmed.
  It also writes `slashed-software.cfg` with the size it runs at.
- While the hero is moving, the main loop waits in `0x505a20` (called at `0x4ab513` and `0x50a80b`) until the 25 ms of a tick are over, so there are exactly 40 pictures and 40 ticks per second. While he stands, it does not
  wait: with 60 pictures per second there are then 30 ticks (measured on 2026-12-26). What counts is the speed at `+0x22c` and `+0x230` of the figure the camera follows, so in a fight on the spot it does not wait. It also waits if `[[0x6e0100]+8]` is not 0 (`0x505a6d`) or the camera follows a figure other than the hero (`0x505a82`). On a computer that is
  busy with something else (86 to 91 %) running reached only 28 to 32 ticks, because single pictures took over 60 ms (2026-12-30). `0x4ab4b4` starts the picture before this wait.
- Pages such as menu and journal exist in three widths; `0x4ae230` (screen width, height) returns 640, 800 or 1024. They are centered, but three headings of the journal
  stay at a fixed distance from the upper edge (`0x47aae8`, `0x4805f8`, `0x4835fe`).
- `0x47b8b0` draws the main menu, the object at `[0x659f50]` (read in `div.exe` 1.0.0.62 on 2026-12-26 and confirmed in the game with `renderer/src/main_menu.cpp`). Its background is the image of bank 12 with the number at `+0x34`: 1338
  (1024×768), 1337 (800×600) or 1336 (640×480), at the position `+0x1c`, `+0x20`. It goes to the renderer with depth 0 and the return address `0x47b92b`. The three sizes show the same picture, only the logo differs in size.
- The version line comes last: `0x47b9ef` calls `sprintf` with `\r%cDivine Divinity-%s`, the colour 4 and the text at `[0x6e012c]`, into a buffer of 128 bytes. `0x4f6ac0` measures it, and `0x47ba35` calls `0x4f6cc0` (x, y, format, …) to draw
  it 8 pixels from the right and 16 above the lower edge of the picture, not of the page.
- `0x4acbe0` (0, steps of the bar, file) prepares the loading screen, `0x4ac630` draws it, `0x4acb50` frees it. The files `static\backe.tga`, `back.tga` and `backs.tga` hold the same pictures as the background of the menu. At the
  start (`0x40daee`) the game takes `back.tga` (800×600) unless the picture is 640 or 1024 wide; only `0x4ad120` asks `0x4ae230`. `0x50236e` belongs to saving (`0x502170`) and shows the picture its caller names: `dynamic\shot.xxx`, or
  `back.tga` or `backs.tga` from `0x499578` (corrected on 2026-12-29, read in the code). `0x502e0b` shows the picture of a saved game (`shot.xxx`) while it loads, as wide as the screen was. A new game comes the same way (`0x4996f0` with `main\startup`), its `main\startup\shot.xxx` holds the same picture as `back.tga`. The first one is prepared before the game loads the renderer.
  Return addresses of the images: `0x4ac758` picture (`[0x6ddcec]`, centred, depth 0), `0x4ac79e` frame of the bar and `0x4ac818` its parts (depth −1, at the lower edge). `0x4ac866` draws the hint with `0x4f95b0` (x, y, width, format, text).
- **Hints of the loading screen** (read in the code, confirmed with a file of our own on 2026-12-29): `0x4acbe0` reads `localizations\<language>\hints.txt`, one hint per line, with `0x4ac4c0`, or with `0x4ac960` if the file starts with the
  mark of UTF-16. Otherwise a character is one byte (Windows-1252, umlauts included). The last character of every line is dropped as its end, so the last line needs one too. Lines of fewer than two characters are left out.
  `0x4faa60` breaks a row at the first space from its 62nd character on. The hints come in turn, counted at `[0x658cd8]`; the list is at `[0x6ddd00]`.
- **Pictures of a saved game** (read in the code and in saved games, 2026-12-29): `0x4a9350` writes `shot.xxx`, a TGA picture with 24 bits in the size of the screen. The loading screen copies it into the middle pixel by pixel, without scaling;
  what is larger gets cut off, beside a smaller one the picture before stays. `0x4a9690` squeezes the whole screen into the small picture for the list of saved games, 158×118 with 16 bits in `quickinfo.000` from byte 204.
  - `0x504950` (pixels, width, height, file; cdecl) reads the TGA files, called for the loading screen at `0x4acc6e`. The pixels come from `malloc` (`0x4fa4b0`), from the top to the bottom, blue first. A missing file gives no pixels, then the
    game loads without a loading screen. With a file that is too short it shows an error message (read in the code, not tried).
  - The list of saved games (load and save) reads `quickinfo.000` in `0x51e390` when an entry is chosen: `fopen` at `0x51e4bb`, then `0x5587f0` (pixels, width, height, 0) at `0x51e51b` makes the sprite, a copy of the pixels. Width and height are at `+0x44`
    and `+0x48` of the file, the object keeps the file at `+0x44` and the sprite at `+0x48`. `0x51e050` draws it. Confirmed in the game with `renderer/src/saved_pictures.cpp` on 2026-12-29.
- **Only one instance:** at `0x40d889` the game creates a semaphore named after its version and ends silently if it exists, so `game/work` and `game/work_de` cannot run at the same time (seen and read in the code, 2026-12-29).
- `width` and `height` are in `config.div` and `config.lcl`. OpenDivine gives 1024×768 and 800×600 there; our
  GOG installation had 1600×1200 and 800×600 on 2026-12-22.
- The floor loop runs over width and height from `0x64d9b8` and `0x64d9bc` (verified). A larger internal resolution
  shows more world, up to 1600×1200 also with sprites (trace).
- Map and journal have their own interfaces in the sizes 640, 800 and 1024. Their layouts are the text files `bmg\diary.bmg` and `bmg\automap.bmg` in `dat/flat.cmp`. For 1024, 800 and 640 pixels the pages of the journal use the images 0, 1 and 2 of bank 12
  as background, the bar below the map 1381, 1382 and 1383 (1024×100, 800×86, 640×69).
- The journal submits its background as a sprite. The bar of the map is drawn into the buffer of a window together with its buttons and submitted at `0x51aa80` with depth −1. `0x44be80` then covers what is left beside the bar with black sprites, at depth −3 and −4
  (return addresses `0x44beec` and `0x44bf15`; read in the code and seen in the game, 1.0.0.62, 2026-12-28).

## Trade window

Read in the code and seen in the game, 1.0.0.62, 2026-12-28.

- The constructor `0x533330` of `CTradePlate` is called at `0x4a3f0a` each time the window opens, also for repair and identify. It reads the layout from the text file `tradepl.bmg` in `dat/flat.cmp`; `0x534240` reads one line of
  it into the buffer `0x745718` (called at `0x534310` and `0x53439d`). The reader stops with "Missing keyword" if the end of a line changes.
- Images in bank 8: 5 is the frame (454×362), 88 to 91 are the backgrounds of the four lists (104×244), 116 and 117 the red covers for repair and identify (79×240). `0x4e9850(place, list)` looks up frame and backgrounds.
- Each list is drawn into a buffer of its own and submitted with the return address `0x531d58`, `0x531ebe`, `0x53202a` or `0x532196`.
- `0x531580` draws the things of one list, one below the other and centred: the image, its price below, then 20 rows more than the image is tall. The same loop finds the thing under the mouse, from the row alone, and stores its place at
  `+0x6c`. It also adds up the size of the content: width at `+0x38`, height at `+0x3c`. It is the method at `+0x44` of the class (vtable `0x619ebc`) with four arguments: surface, x, y, pointer to the depth.
  The surface holds pixels, left, top, right, bottom and bytes per row. In the loop, from `0x5316dd` on, the row of the thing is at `[esp+0x1c]`, its place in the list at `[esp+0x38]` and x at `[esp+0xb4]`.
- A list has its window at `+0x5c`, its things at `+0x60` and the mouse at `+0x70` and `+0x74`, counted from the corner of the content. Things without a price are not shown.
- The window holds the lists at `+0x74`, `+0x90`, `+0xac` and `+0xc8`, and their places at `+0x80`, `+0x9c`, `+0xb8` and `+0xd4` (x, then y). The second portrait has its place at `+0x4c`. At `+0x100` is the mode: 0 trade, 1 repair, 2 identify.
- All four lists load the same layout "Tradeplate Box" with `0x461d50(file, name, 0)`, the outer ones at `0x5337c3` and `0x533b66`.
- `0x5314c0` adds up the value of a list.

## Videos

Verified on 2026-12-23 in the code of `div.exe`; the assignment of the functions comes from OpenDivine `fmv.md`. The game plays
the `.bik` files from `static` with `binkw32.dll`. `0x40d1d0` controls the sequence, `0x499380` draws a single frame.

- The video is not scaled but centred at its own size: position = centre of the image − half the video size.
- By default, `BinkCopyToBuffer` writes directly to the frame buffer (`CVideoMem`). There is no size check. If the
  video is larger than the resolution, the game passes negative positions. Whether Bink handles them itself has not been verified;
  this is presumably the cause of the reported crashes of the 4K videos at a smaller resolution.
- The call is at `0x49943c`, through the import at `0x6064c8` (return address `0x499442`). It returns 1 if Bink leaves a picture out to catch up; the game then shows nothing new. The video object of Bink starts with width, height,
  number of pictures and number of the current one. Format 15 is YV12 with the red difference first, BT.601 from 16 to 235 (compared with the RGB output of the same picture on 2026-12-27).
- "View Intro" in the main menu plays `kz.bik`.
- There is a second path through a separate buffer (field `+0xc` of the video object equal to 0). The image then arrives at the renderer as a sprite
  through vtable `+0x28`. The constructor `0x4990f0` sets the field to 1.
- If the image width differs from the video width, the game can switch to 640×480 before playback. This also depends on
  a call parameter and a setting (`0x40d2aa` to `0x40d33d`).

Our renderer intercepts `BinkCopyToBuffer` and scales the video itself ([renderer](../renderer/README.md#videos)). div_slashopt intercepts the same function,
but only for the color format.

## Camera

Verified in the code on 2026-12-23, not tested in the game; the Quality of Life mod led us to this place. `0x4a4260`
moves the camera when the mouse is at the edge of the image (comparison with image width `0x64d9b8` and image height `0x64d9bc`). The
step starts at one pixel, is multiplied by `+0x498` on each tick and limited at `+0x49c`; it is stored in `+0x490`
(horizontal) and `+0x494` (vertical). From `0x4a4373`, the steps are in `edx`
(horizontal) and `eax` (vertical) and are added to the camera position at `+0x4a0` and `+0x4a4`. The mod multiplies
them there by a factor. The place is useful for the zoom: the camera should move across the
screen at the same speed at every zoom.

## Graphics data

The images are in `static\imagelists\` as a pair of index (`CPackedi.<n>c`) and data (`CPackedb.<n>c`).
An index entry has 56 bytes with offset, width, height and flags. The data is packed with LZO1X-1.

Numbers measured with `scripts/analysis/measure_banks.py` (verified). The content comes from OpenDivine and is partly assumed.

| Bank | Entries | Megapixels | Largest dimensions | Content |
|---:|---:|---:|---|---|
| 0 | 7,208 | 90.0 | 893×577 | objects: trees, walls, items |
| 1 | 78,853 | 922.0 | 595×447 | animation frames, mainly figures |
| 2 | 3,363 | 13.8 | 64×64 | floor tiles |
| 3 | 1,336 | 4.1 | 199×239 | cube and wall parts |
| 4 | 383 | 2.7 | 128×122 | user interface, dialogue backgrounds |
| 5 | 262 | 1.4 | 59×176 | inventory icons, portraits |
| 6 | 50 | 1.3 | 643×480 | small tiles, at least one large image |
| 7 | 4,838 | 50.0 | 640×480 | mixed; 420 entries with flags `9` |
| 8 | 663 | 8.6 | 1024×768 | small items, at least one full-screen image |
| 9 | 9 | 0.8 | 640×480 | loading screens |
| 10 | 278 | 1.8 | 73×114 | one figure variant |
| 11 | 131 | 184.7 | 5400×2922 | roofs |
| 12 | 1,387 | 27.6 | 1024×768 | figures of the classes |

Width and height are counted per image, so "Largest dimensions" can come from two images. Megapixels count the surrounding
rectangle including the transparent area.

There are two kinds of images:

- Sprites (`flags & 0x01`) store only the visible pixel runs for each row in RGB565. Whatever no run
  covers is transparent. The mask is therefore hard, without partial transparency.
- Raw tiles (`flags = 0`) are 64×64 pixels in RGB565, 8,192 bytes in total.

Both are verified with `scripts/analysis/check_images.py`: samples of around 150 images per bank, all images for small
banks, unpack cleanly; so do all 28,890 roof tiles.

The 420 images with `flags = 9` in bank 7 are sprites with **one byte per pixel** instead of two, otherwise structured the same (verified on all
420, 2026-12-24). The byte is a brightness in 31 levels from 8 to 248. They show light glows, lightning, sparks and
magic rings without a color of their own. The game gives them a color when it draws them, see [Spells](#spells).

In bank 1, only 24 % of the rectangle area is visible.

`flags & 0x04` and `flags & 0x10` are not fully understood. In bank 2, 202 entries are sprites instead of
raw tiles.

`APacked` describes animations: image bank, number of frames and start offset, then index, dimensions and drawing offset for each frame. Verified
on one walking animation (class 1344 in `APackedi.0`, twelve frames from bank 1).

A scene can be rebuilt from the individual frames of the trace (`tools/textures/scene.py`). For this, the floor calls
run row by row from the top left, with 26 tiles per row at 1600 pixels.

Roofs consist of images in `roofs.000` (218 MB) and 137 definitions in `roofs.dat`. According to `formats/roofs.md`
the format is decoded; `imagelists.md` is older here and still calls it incomplete. Bank 11 is the index for it:
`cpackedb.11c` is only a copy of `CPackedi.11c` (verified), so the image data is elsewhere, and
the number of images and the list number match `roofs.000`. The file is not packed (verified): a directory of
offset, index and bank, then for each roof tiles of up to 64×64 with their position in the roof, each in the sprite format.

### Figure layers (`static\heroes`, verified)

Verified on 2026-12-24 with `tools/textures/heroes.py check` on all 30 file pairs of the GOG version: 1,015,280 images, each matches
its index entry in length and dimensions. There are no empty images and hardly any repetitions.

- Six figures (`surf`, `surm`, `warf`, `warm`, `wizf`, `wizm`) with five layers each: A legs, B torso, C weapon, D head and
  helmet, E shield. The meaning of the layers comes from OpenDivine and fits the two figures viewed.
- `<figure>.key` names one group per line with first and last image + 1, for example `MAA0,0,480`. The third letter is the layer.
  **Some names are in lower case** (`maa0`, `mya0`); anyone skipping them will be missing groups.
- `.idc` has 40 bytes per image: offset, length, then as 16-bit numbers left and top position, width, height, followed by six pairs of points. For the
  first image of a group, the offset is the position of the block in the `.bic`.
- `.bic` has one block per group: length of the packed data, then LZO1X-1. Unpacked, the images of the group are
  stored one after another, each in the sprite format of the banks.
- A group contains all viewing directions one after another, according to OpenDivine usually 20. For walking there are 24 images per direction.
- If the layers are placed on top of each other by their position from the index, they fit without further correction (viewed on `warm` with
  all five layers and `wizf` with A, B and D).

This is how the game composes them (GOG 1.0.0.62, disassembled and confirmed in the running game on 2026-12-24):

- `0x50ac30` prepares an animation in all viewing directions and loads a whole group per layer for it. The number of directions
  is passed to it. The images themselves are only created when they are needed: `0x4e97e0` calls `0x50ac10`, then
  `0x50aba0` and `0x557dd0`.
- `0x557dd0` stacks the layers: `thiscall` with the pointers to the layer images, their positions x and y and the count, plus two
  pointers for the top left corner of the result. **Later layers cover earlier ones.** The order is therefore given by the
  list passed in. The only call is `0x50abfa`.
- At this point the layer images are still as in the file: the row header gives the distance to the first pixel, not an address.
- For the warrior of the test savegame, all five layers of 66 different images when standing and walking could be assigned to the files by their pixels.

### Fonts (verified)

All 61 files `fonts\*.fnt` were read on 2026-12-25 (English GOG version): 6,879 letters, together less than one megapixel.
The highest letter has 36 pixels, most have 9 to 18.

- The file starts with `ML_FONT_01`. At `0x16` there are 256 offsets of 4 bytes, one per character, counted from `0x16`; 0 means the
  character is missing.
- A letter starts with the bytes `32 54 76 98 CC DD EE FF`. Offset x is at `+0x08`, offset y at `+0x0c` (subtracted, so it counts upwards), the
  advance to the next letter at `+0x10`. The image starts at `+0x16`, in the format of the sprites in the banks (span table, then RGB565).
- The outline is part of the image. There is one file per color and size.
- Light fonts have a black outline, the fonts for paper (`paper_*`, `fontblack*`, `diary_head_*`) one in the color of the paper. The darkest tenth of
  the border has at most 0.24 of the brightness of the core in the first group and at least 0.99 in the second, measured on a line of each font.
- `game/work_de` uses the fonts of the GOG version. Those of the German CD differ and were not examined.
- The game can also build letters itself: `0x493f80` gets them from Windows with `GetGlyphOutlineA` (format 6, `GGO_GRAY8_BITMAP`) if a
  font object has a Windows font and the letter is missing. Which texts of the running game use this is open.

### Interface images

Recorded on 2026-12-25 in the running game (1232×768), one frame per screen, all calls of `+0x28`. "In a pack" means that the image is
in the banks and an HD version already exists.

| Screen | In a pack | Not in a pack |
|---|---:|---|
| Bar at the bottom | 17 | 3 of 48×48 (`0x45b50f`), 1 of 100×6 (`0x463ed4`) |
| Inventory and character | 19 | 26: lines of text (`0x55ea3c`), window frame 332×310 (`0x51aa80`) |
| Quests | 13 | 2 lines of text |
| Map | 2 | 1024×100 (`0x51aa80`), 104×100 (`0x44beec`, `0x44bf15`), one unreadable (`0x44becb`) |
| Save dialogue | 1 | window frame 580×374, lines of text |
| Main menu | 2 | entries as lines of text, 23 single letters (`0x49456d`) |

The images found come from banks 8 and 12. The addresses are return addresses of the calls:

- In `slash4.dll`, `+0x28` (`0x228e0`) does not fill the sprite list at container `+0x18`; its count stays 0 in the menu. It passes the image on
  to the object at `+0x20`. Arguments: image, x, y, depth, flags, three more values. Sorting by descending depth gives the picture of the original.
- `0x49456d` (function `0x4944e0`) draws a single letter from the table of the font at `+0x14`.
- `0x55ea3c` (function `0x55e9d0`, 13 callers) draws a finished image that holds a whole line of text, aligned left, centred or right.
- `0x51aa80` (function `0x51aa40`) belongs to windows with a pixel buffer of their own. The game lets the content draw into this buffer and
  then passes the buffer as one image. The buffer (`+0x4c`), its image (`+0x50`, made by `0x5588d0`) and the target (`+0x54`) are created
  just before that function. The content is drawn anew for every frame with `0x556a80`.
- `0x556a80` draws a sprite into memory: cdecl (first pixel, sprite, width and height of the area, x, y, pixels between two rows). It has 80
  callers. Return addresses for texts: `0x494609` letter, `0x55eacd` line, `0x46362a` input field.
- `0x45b50f` (function from `0x45b470`) draws a button in one of several states. The images of the action buttons are made at `0x45ac99`,
  `0x45ad51`, `0x45ae09` and `0x45aec1` with `0x559340`: cdecl (image, shape, result, size, dx, dy, flags, mode). With mode 2 the result
  is the image, limited to the pixels the shape covers at (dx, dy). All 25 recorded calls match this.
- `0x4797cb` and `0x479882` draw lines of the journal that are cut off at the top or bottom edge of the page (`0x559200` cuts them).

### Map in the journal (read in the code, sizes from the files)

- The pictures are finished files `dat\automap_<map>_<width>.lzb` with an index `.lzi`, for five maps in the widths 1024, 2048 and 4096. The height is
  twice the width, so the finest one shows the world at 1/8.
- `.lzb`: 16 bytes (width and height, twice), then tiles of 64×64 pixels in RGB565, packed with LZO. `.lzi`: the offsets of the
  tiles, 4 bytes each, row by row, and the end.
- The zoom level is at `+0xd8` of the map object, from 2 (width 1024) to 4 (width 4096). `0x44bc2b` and `0x44bc5b` change it, `0x44b620` loads the
  level and `0x44f900` opens the file; it knows only these three widths.
- Closer zoom needs finer files and higher limits: operands at `0x44bc33` (button), `0x44b812` (key) and `0x44b6c3` (state of the button), width at `0x44f93a`.
  Tried in the game with widths 8192 and 16384: position, explored areas and scrolling follow the size of the file.

## Light

The game has an ambient light whose color comes from `static\gradsmal.tga` and the game time, and
light sources on objects with `sb_light`. Lightning and magic fire are lines of light, see [Spells](#spells).
At night the game passes black, by day white; the transitions are at 5 to 6 and 23 to 24 o'clock.
Underground it is always full night. Rain or storm darken the day (`lighting.md`), but only from 17 o'clock on, see the error below.

Read in `div.exe` and `slash4.dll` 1.0.0.62 on 2026-12-29:

- `0x597740` in `div.exe` passes the color with a kind to `+0x7c` of the container: 0 day, 1 dusk, 2 night. The object at `+0x0c` of the container keeps the color at `+0x24`, the kind at `+0x3c`, the base at `+0x40` and
  the full strength at `+0x44`. Base and strength are 0.5 each, or 0.25 and 0.75 if `+0x20` is set. A place without a lamp gets base + color × strength, so black still leaves half or a quarter of the brightness.
- A lamp adds its color × strength, less with the distance. Several lamps do not add up, the brightest counts.
- **Error at dusk:** two kinds of lamps (`0x10010b00`, `0x10013809`) multiply by full strength − ambient light instead of by 1 − ambient light / full strength. Towards midnight their light is only half or three quarters as strong as at night, depending on the full strength, and jumps up when the
  kind changes from 1 to 2, and down at 5 o'clock. Among them is the light around the hero. `renderer/src/dusk_light.cpp` corrects both places, so the light comes up slowly during the evening and goes down during the morning.
  Lamps also gain by the same share while rain or a storm darkens the day, because the game uses kind 1 for that, too.
- **Colors of the dusk:** they come from `static/gradsmal.tga`, 640 pixels wide. The right half is the evening: white, orange (after a quarter of an hour), red, violet, deep blue (after 48 minutes), black. The left half is the morning: black,
  red, orange, white. Without lamps the light loses most of what is left in the last ten minutes, which are 12 seconds of real time at 40 ticks and 16 at 30.
- **Hours of the dusk:** `[0x658c24]` holds four times in ticks since midnight: start and end of the evening at `+0x00` and `+0x04`, start and end of the morning at `+0x08` and `+0x0c`, further the steps at `+0x10` (evening) and `+0x14`, 1 / steps at `+0x24`
  and `+0x28`, and 1 / length at `+0x2c` and `+0x30`. `0x50bea0` sets them to 23, 24, 5 and 6 o'clock with 121 steps. `renderer/src/dusk_light.cpp` sets other values in the running game (`long_dusk`): 21, 24, 5 and 8 o'clock with 320 steps, one for each color. Storms pass
  `0x597740` a time after 23 o'clock to darken the day, so they depend on the start of the evening as well.
- **The dusk does not depend on what the hero does** (measured on 2026-12-30 from 23:48 to 0:01, at 35 ticks): the clock makes 33.5 to 35.0 ticks per second while he stands, runs by clicks, or runs with the button held and 1,000 mouse messages per second. The
  light passed on is the same at the same time of day, in the same small steps, and nothing is made up for when he stops. `0x4ab623` works it out anew for every picture. This was measured in sessions with a dusk, see the error below.
- **Error with a storm in the evening** (read and measured on 2026-12-30): while the hero is in rain or a storm, `0x50c000` takes a time after 23 o'clock from `0x751824` instead of the clock, up to half past eleven. It does so if the hour at `+0xc` of the clock is 9 to 21, without the 8 hours of
  `[0x650f88]` that belong to it, so from 17 to 6 o'clock instead of by day. During the dusk the light therefore stays that of half past eleven, and jumps to the real one when the storm ends. By the same rule it is too bright at night. `onLight` in `renderer/src/dusk_light.cpp` takes the place of `0x50c000` and uses the darker one of storm and clock.
  `0x751824` grows by the value at `+0x40` of the settings per tick, 40, up to 1440, and goes back to 0 at once. `0x40d596`, which sets the light once, checks the right hour (6 to 21), so storms were probably meant to darken the whole day.
- **Error: no dusk in some sessions** (read in the code and in a running game, 2026-12-30). If `+0x114` of the settings (`[0x65b3d0]`) is not 0, `0x597740` leaves out the dusk (check at `0x59776c`, jump at `0x597773`): full day until 24 o'clock, then night at once, and full day again at 5.
  Storms do not darken the day then either. The constructor of the settings (`0x48d7d0`) sets the fields around it but not this one. The reader of the configuration (`0x48d130`) has a case that would set it (`0x48d589`), probably meant for `SplotchProblem`, but its loop ends one entry before (`0x48d59c`). So it keeps what was in the memory before, for the whole session: in the game with the error the text `Data`, apparently
  from an environment variable of Windows, in others 0. `alwaysDusk` in `renderer/src/dusk_light.cpp` makes the jump unconditional.
- **The clock stands still during scripted scenes:** `0x50bf40` always counts the ticks at `+0x00`, but the time of day only if `+0x14` is 0. The story sets that with `SuspendTime` at the start of a scene and clears it at the end (read on 2026-12-30). So the count of ticks and the time of day drift apart.

The light object of the renderer lies at `+0x0c` of the container (read in `slash4.dll` and in the running game, 2026-12-29). A switch at its `+0x20` chooses between two sets of values at `+0x40` and `+0x44`: 0.5 and 0.5
for 0, 0.25 and 0.75 for 1. With 1 shaded places are darker. The method `+0x78` of the container sets it. A new light object starts with 1, the configuration of GOG has 0 (`slashed-software.cfg` at `0x1c`).
`DllSlashedInternalApplyConfiguration` passes this value and the next two (`0x20` by the method `+0xc0`, `0x24` by `+0xc8`) on only if they have changed. After a change of the size alone the new object therefore keeps 1.
