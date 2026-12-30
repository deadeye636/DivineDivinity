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
- [x] **A12** The gold is real money: it has the usual picture, merchants show and accept it. Up to version 0.1.5 the button gave coins that count as decoration (2026-12-28).
- [x] **A13** The weight limit can be switched off, the real weight stays visible (2026-12-29).
- [x] **A14** Ctrl+T teleports to the mouse, or to the nearest free place there, so the character does not get stuck in a wall or in the black (2026-12-30). Exception: rooms that lie on black themselves, see the [renderer](../renderer/README.md#cheats).

## Intentional behaviour

- Freezing, the switches for wear and weight and the weather only last until the game is closed. Attributes, level, gold, items, points, skills and the revealed map, however, are stored in the savegame.
- Weapons and armour come without magical bonuses, containers are missing from the list.
- A teleport can trigger a conversation because the character lands on a person or a story trigger. This is the normal behaviour of the game.
  Skipped parts of the story are not repaired, so save first.

## Not tested

- Skills other than Bless, Meteorstrike and Augment Damage, and the display of ranks from equipment

Done on 2026-12-26: hits, poison and a spell of an enemy with frozen life, casting with frozen mana, special attacks with frozen stamina, on 2026-12-29 running with frozen stamina ([results](../renderer/README.md#cheats)).
