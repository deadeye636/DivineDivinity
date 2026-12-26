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
| `analysis/DumpDecompiled.java` | Ghidra script: writes the decompiled code of all functions to a file, usage in the file header |

The test DLL for the renderer is in [tools/renderer-trace](../tools/renderer-trace/README.md).

Run from the project folder: `pwsh -NoProfile -File scripts/fetch-references.ps1`

The two disassembler scripts need `capstone` and `pefile`, without installation through `uv`:

```powershell
uv run --no-project --with capstone --with pefile python scripts/analysis/pe_inspect.py game/original/div.exe func 0x5468a0
```
