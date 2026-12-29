# Scripts

| Script | Purpose |
|---|---|
| `fetch-references.ps1` | Fetches third-party source texts in the checked state into `references/`. `-IncludeDivEdit` also fetches DivEdit (around 500 MB). |
| `analysis/measure_banks.py` | Counts and measures the image banks of an installation (standard library only) |
| `analysis/check_images.py` | Unpacks samples of all image banks and checks the format (needs `lzallright`) |
| `analysis/count_floor_pairs.py` | Counts the different floor pieces of the game world |
| `analysis/pe_inspect.py` | Disassembles functions and searches for references in `div.exe` or the `slash*.dll` files |
| `analysis/count_renderer_calls.py` | Counts the vtable calls from `div.exe` to the renderer objects |
| `analysis/read_story.py` | Reads the compiled quest logic (`story.000`), shows its rules or compares two versions (standard library only) |
| `analysis/read_dialogs.py` | Reads the conversations (`dialogs.div`), shows one or compares two versions (standard library only) |
| `analysis/check_story.py` | Searches the quest logic for conditions nothing can meet and for switches nothing sets, for [quest-errors.md](../docs/quest-errors.md) (standard library only) |
| `analysis/story_source.py` | Turns a compiled quest logic back into source text (standard library only) |
| `analysis/build_story.cpp` | Compiles such a source with the `OsirisDLL.dll` of the game, without the game |
| `analysis/play_story.py`, `analysis/play_story.cpp` | Runs a quest logic with the rule engine of the game, without the game. For tests such as [check_repairs.py](../installer/test/check_repairs.py) |
| `analysis/play_dialog.cpp` | Plays a conversation with the `DivDialogSystem.dll` of the game, without the game, and prints every way through it, up to five answers in a row |
| `analysis/DumpDecompiled.java` | Ghidra script: writes the decompiled code of all functions to a file, usage in the file header |

The test DLL for the renderer is in [tools/renderer-trace](../tools/renderer-trace/README.md).

Run from the project folder: `pwsh -NoProfile -File scripts/fetch-references.ps1`

The two disassembler scripts need `capstone` and `pefile`, without installation through `uv`:

```powershell
uv run --no-project --with capstone --with pefile python scripts/analysis/pe_inspect.py game/original/div.exe func 0x5468a0
```

The three `.cpp` files need a 32-bit build. In the "x86 Native Tools Command Prompt" of Visual Studio, from the project folder:

```bat
if not exist build\analysis mkdir build\analysis
for %f in (play_dialog build_story play_story) do cl /utf-8 /std:c++17 /EHsc /D_CRT_SECURE_NO_WARNINGS scripts\analysis\%f.cpp /Fo:build\analysis\ /Fe:build\analysis\%f.exe
build\analysis\play_dialog.exe game\original\DivDialogSystem.dll game\original\localizations\english 4162 4224
```

The last line is the cattle thief in prison, with the switch 4224 for a hero who is locked up as well.
