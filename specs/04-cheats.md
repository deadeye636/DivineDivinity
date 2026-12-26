# Spec 04: Cheats

Status: implemented on 2026-12-25. Usage and test scope are described with the [renderer](../renderer/README.md#cheats), the addresses in the game under
[values of the player character](../docs/original-engine.md#values-of-the-player-character-verified).

## Goal

A window in the game that makes playing easier and allows places to be tested quickly (E11). Players who do not switch it on do not notice it.

## Requirements

- [x] **A1** Separate window with Ctrl+H, in the same look as the window for zoom and HD. It only opens with `cheats=1` in `dd_renderer.ini`, the default is 0.
- [x] **A2** Life, mana and stamina can be frozen individually. A hit must then not kill the character, not even at one life point.
- [x] **A3** Attributes in steps of one, Level +1. The game calculates derived values itself.
- [x] **A4** Wear of weapons and armour in combat can be switched off.
- [x] **A5** Teleport to named places on all five maps, with search.
- [x] **A6** Gold and items into the inventory, with search and the names in the game language.
- [x] **A7** Works with the English and the German copy. With an unknown `div.exe` the cheats stay off, the game still starts.
- [x] **A8** Weather: rain or storm on demand, without a trace in saved games (2026-12-26).

- [x] **A9** Skills and spells: give points, raise, lower and forget single skills, with search and the names in the game language (2026-12-26).
- [x] **A10** Give and take away bonus points and skill points (2026-12-26).
- [x] **A11** Reveal the current map as a whole, or the surroundings of the character (2026-12-26).

## Intentional behaviour

- Freezing and the weather only last until the game is closed. Attributes, level, gold, items, points, skills and the revealed map, however, are stored in the savegame.
- Weapons and armour come without magical bonuses, containers are missing from the list.
- A teleport can trigger a conversation because the character lands on a person or a story trigger. This is the normal behaviour of the game.
  Skipped parts of the story are not repaired, so save first.

## Not tested

- Stamina used up by an attack while it is frozen
- Poison and enemy spells with frozen life. In the code of the game no way was found by which they kill past the frozen value
- Skills other than Bless, Meteorstrike and Augment Damage, and the display of ranks from equipment

Done on 2026-12-26: hits with frozen life in an orc camp, casting with frozen mana.
