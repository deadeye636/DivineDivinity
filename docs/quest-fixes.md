# Quest fixes missing in the GOG version

The GOG version has the newest program, but not the newest quest logic. Its compiled story is older than the last patch for the CD version. The [setup](../installer/README.md) puts the newer logic in, unless the
player takes the mark away.

| Version | Program | Story compiled on |
|---|---|---|
| German CD, 0.9.9.989 | 2002-07-05 | 2002-07-04 |
| GOG, 1.0.0.62 | 2013-04-16 | 2002-08-19 |
| Patch 1.0.0.34 (English and French) | 2003-05-02 | 2003-04-16 |

The readme of GOG says that the latest patch is included. For the program and its own later fixes that may be so; for the file with the quests it is not.

## What the patch changes

All objects of the story are the same in both, and two databases are new (`EndFightRunning`, `HeroKilledInEndFight`). 20 of the 478 goals differ. The effect in the third column is read from the rules; the quests themselves were not played.

| Goal | Change in the patch | Likely effect |
|---|---|---|
| FD Demon Of Lies | the victory counts whoever strikes the last blow, and not if the hero died in this fight | the end of the game also starts if a summoned creature or poison kills the demon |
| Victor | Victor and Antoinette are removed when each has reached the exit, not by one timer | the scene cannot cut them off or leave them behind |
| Zombie Jake Poor Graveyard Cellar | the scene is started and ended properly | the game does not stay locked in the scene |
| Merchants_Guild | the entry fee of 10,000 gold is taken once | no second payment |
| Malcolm | checks the money before the conversation | answers match the money of the hero |
| Finnigan, INIT Verdistis | the lockpicks are put into the desk when the mission is accepted, and given to Garth afterwards; extra reward | the quest item can be found and does not get lost |
| Elrath, INIT Main Map | the key of the front door appears after the hero was thrown out | the house can be left or entered again |
| Pedro_Sewers | the conversation needs the second clue about the caravan instead of a later state | Pedro speaks at the right time |
| Mitox | the explosives are removed instead of hidden | they cannot be used again |
| Dorian | the arrest no longer sends him to prison, and nothing else in the story does | the cattle thief stays at home, whether the hero exposed him or covered up for him, and his conversation in prison no longer starts. Nothing sets `dorian_arrested` any more. What needs it is left out: the notice on the bulletin board (`MONO_Bulletin_Board_7`), two lines with farmer Tom about the arrest, and one line each with citizens, poor citizens, farmers, town guards and tavern guests. Whether Larian wanted this is not known |
| Dwarven_Towncrier | the goal is ended after the scene | the scene does not start again |
| Ralph | the view goes back to the hero before the guards come | no camera left behind |
| Talking Tree | the weather of the story stops at the end | no endless rain |
| Joram, Story Npcs | Joram is a character of the story | he is protected like the others |
| Npc Traders, Trade | Garth is no longer set up as a trader | fits to the change at Finnigan |
| Dialogs | another setting for the first dialogue of Zanadrix | not clear |

The texts of the dialogues are the same. One link in the dialogue tree and eight bytes of the first map differ as well. The start data of characters, items and regions differ in many places; what of it matters is
not known.

## How it gets into the game

Only `main/startup/story.000` is needed. It is the same for every language. `story.001` beside it is a log that the game writes when saving and never reads.

- **New games** start with the file.
- **Saved games** carry the quest logic with them. When the game loads one whose story has a lower version than the installed file, it merges both (`0x516ff0`, `PrepareMerge` and `Merge` in `OsirisDLL.dll`): the rules come from
  the installed file, the state from the saved game. The patch has the version 2.0.26 and GOG 2.7.68, so the merged file is given 2.7.69. What a rule does only at the start of the game, such as hiding the key
  of Elrath, does not happen again in such a game.
- `installer/quest-fixes.py` makes the change from both files (40 KB, 164 bytes of it new). The setup applies it to the file of the player and checks the result by its SHA-256. The old file is kept beside it as
  `story.dd_original`, and Remove puts it back; if it is missing, a second change file leads back. A game that was saved with the new logic keeps it and still loads after that (tried).

Tried on 2026-12-26 with the English and the German game: a new game starts and has the new rules; an old saved game in each language has them after loading and saving, and its 19,894 facts (English) are all there
unchanged. A game whose story was changed by a mod is left alone.

## Read it again

`<patch>` is the unpacked patch, its file is `Main/startup.v2/story.000`.

```powershell
python scripts/analysis/read_story.py diff game/original/main/startup/story.000 <patch>/Main/startup.v2/story.000 '*'
```
