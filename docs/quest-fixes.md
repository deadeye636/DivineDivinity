# Quest fixes

The GOG version has the newest program, but not the newest quest logic. Its compiled story is older than the last patch for the CD version. The [setup](../installer/README.md) puts the newer logic in, unless the
player takes the mark away. A second mark is for [repairs of our own](#our-own-repairs) for errors the patch left in. They build on the patch, so they need the first one.

All errors we know of, also those without a repair, are in [quest-errors.md](quest-errors.md).

| Version | Program | Story compiled on |
|---|---|---|
| German CD, 0.9.9.989 | 2002-07-05 | 2002-07-04 |
| GOG, 1.0.0.62 | 2013-04-16 | 2002-08-19 |
| Patch 1.0.0.34 (English and French) | 2003-05-02 | 2003-04-16 |

The readme of GOG says that the latest patch is included. For the program and its own later fixes that may be so; for the file with the quests it is not.

## What the patch changes

All objects of the story are the same in both, and two databases are new (`EndFightRunning`, `HeroKilledInEndFight`). 19 of the 478 goals differ; without our own repairs it is 18 in our setup, because Dorian stays as in GOG. The effect in the third column is read from the rules; except for the arrest of Dorian, the quests themselves were not played.

| Goal | Change in the patch | Likely effect |
|---|---|---|
| FD Demon Of Lies | the victory counts whoever strikes the last blow, and not if the hero died in this fight | the end of the game also starts if a summoned creature or poison kills the demon |
| Victor | Victor and Antoinette are removed when each has reached the exit, not by one timer | the scene cannot cut them off or leave them behind |
| Zombie Jake Poor Graveyard Cellar | the scene is started and ended properly | the game does not stay locked in the scene |
| Merchants_Guild | the entry fee of 10,000 gold is taken once | no second payment |
| Malcolm | counts the money before the conversation; the rule of GOG for it never ran | the Merchants' Guild can be joined for 10,000 gold |
| Finnigan, INIT Verdistis | the lockpicks are put into the desk when the mission is accepted, and given to Garth afterwards; extra reward | the quest item can be found and does not get lost |
| Elrath, INIT Main Map | the key of the front door appears after the hero was thrown out | the house can be left or entered again |
| Pedro_Sewers | the conversation needs the second clue about the caravan instead of a later state | Pedro speaks at the right time |
| Mitox | the explosives are removed instead of hidden | they cannot be used again |
| Dorian | the rule for his arrest is empty, see [below](#the-arrest-of-dorian) | **not taken over**: the cattle thief would stay at home, and nothing would tell of his arrest |
| Dwarven_Towncrier | the goal is ended after the scene | the scene does not start again |
| Ralph | the view goes back to the hero before the guards come | no camera left behind |
| Talking Tree | the weather of the story stops at the end | no endless rain |
| Joram, Story Npcs | Joram is a character of the story | he is protected like the others |
| Npc Traders | Garth is no longer set up as a trader | fits to the change at Finnigan |
| Dialogs | the conversation with Zaknadrix cannot be closed half way | his offer to go to the pocket universe does not get lost |

The texts of the dialogues are the same. One link in the dialogue tree and eight bytes of the first map differ as well. The start data of characters, items and regions differ in many places; what of it matters is
not known.

## The arrest of Dorian

In the logic of GOG, the cattle thief goes to prison in the castle after the hero has exposed him, or after the hero has covered up for him and left the poor area. The patch keeps the rule, but it only ends the goal. So Dorian stays at
home, his conversation in prison never starts, and nothing sets `dorian_arrested`. That switch is needed by the notice on the bulletin board (`MONO_Bulletin_Board_7`), two lines with farmer Tom, and one line each with citizens, poor
citizens, farmers, town guards and tavern guests. It is the only switch that a line needs and that nothing sets any more because of the patch. Why Larian emptied the rule is not known.

Our quest fixes therefore put the actions of GOG back into this rule.

- Tried in the German game on 2026-12-29. Exposed, with a game saved under the logic of GOG: Dorian is in his cell, the door is locked, and he talks to the hero there. Covered up, with a game saved under 2.7.69: Tom tells about the arrest.
- A new game starts with this logic as well.
- The notice on the bulletin board was not looked at, its rule is that of GOG.
- The setups 0.1.3 to 0.1.6 installed the logic without the arrest (2.7.69). In a game where Dorian was exposed or covered up for under it, the goal has already ended. He presumably stays at home there; this was not tried.

## Our own repairs

The IDs lead to the cause in [quest-errors.md](quest-errors.md). "Saved games" says whether a repair still helps after the error has happened in a game saved before. In all other cases it works in a saved game as long as the error has not happened yet.

| ID | What is different now | Saved games |
|---|---|---|
| R1 | The bee queen Lysandra comes back with her key, whoever kills Ragon. The same holds for Ragon's reward when Lysandra dies | yes, when the hero enters the exit of the garden again |
| P2, R4 | The hero always gets control back after the scenes with Smiruk and the axe: when Vradnir is dead already, when something else kills him, when Smiruk dies, also on his way out, and when the orcs attack. The complaint about a wrong axe only comes in the scene with the wrong axe | the game cannot be saved during a scene |
| P3 | After Gregor's arrest the dragon armor can be had, whoever got the letter: the smith Grischa forges the breastplate, then the king gives the helmet, and Sir Patrick can be asked about the old breastplate. The quest appears in the journal at the first talk with the king or the smith. The king's own tale of the armor remains tied to the letter | yes, at the next talk with one of the two |
| R2 | Whoever was caught in the first test of the Thieves' Guild can join for 5,000 gold after the second one. It is taken once; the line with the money comes from the next talk on. Before the tests are done, gold buys nothing | yes, unless he has turned the guild down |
| P5 | The wood for Corinna and the plant for the alchemist appear also when the talking tree is dead | yes, when he comes to the place of the tree again |
| R3 | Malcolm learns that Maria is dead, also if she was killed before he asked for it | yes, at the next talk |
| R6 | The patrol around Lieutenant Ron leaves after Zandalor was rescued | no |
| R7 | Gavanariel's line about the wood of the talking tree appears | yes |
| R8 | Shrimpo stops fighting when the hero leaves the graveyard, and starts again when he comes back | yes |
| P16 | If the vampire in the Dark Cave dies during his scene, the hero gets control back, at the latest when the open talk is over | the game cannot be saved during a scene |
| P17 | If Father Danos survives the ghost in the church, he dies a little later, and the scene goes on | the game cannot be saved during a scene |
| P18 | The scene with Doctor Elrath in the quarantined area ends after a while, also if he gets stuck, and when a soldier turns hostile | the game cannot be saved during a scene |
| P15 | George's murder can be reported to Mardaneus once Tutamun is dead and the hero knows that George is | yes, at the next talk with him |
| P19 | Rak'Sheen drops the Heart of the Dragon when he dies, so it stays when his body disappears | no |
| R9 | Pedro has his note also if he dies before he has talked, and drops it | no |
| P20 | The quests about the missing delivery (132, 134) are completed when the case is closed, with their rewards | yes, within an hour of the game |
| P22 | The quest about the rented cellar room (23) is completed when Doctor Elrath is arrested | yes, within an hour of the game |
| R10 | The wine for Corinna is found also after Anthrabert's arrest or death (quest 185) | no |
| P27 | Each month in the rented house in Verdistis starts when it is paid, and the room at the Ducal Inn has a date of its own. The chest of a bought house stays | yes, with the next rent. A room at the inn that was rented before stays open for good |

The repairs are written down in `installer/quest_repairs.py`, as changes of the source of the quest logic. `scripts/analysis/story_source.py` turns the compiled logic back into a source, and the compiler of Larian, which is still in the
`OsirisDLL.dll` of the game, compiles it again. Without any change this gives the same rules, conditions and facts; only leftover values and line numbers differ. With the repairs, 22 of the 478 goals differ from the logic without them.

`installer/test/check_repairs.py` plays the errors with the rule engine of the game, but without the game; only R6 and R8, two wrong names, are read: with the logic before the error shows, with the present one it does not. For the repairs with a "yes" above except R7 and R8 it also
goes on from a saved game in which the error has happened.

Seven repairs were also tried in the running game on 2026-12-29, with a logic that brings the hero to the place and causes the error: P2 with Vradnir dead already, R2 up to the payment, P16, P17, P18, P19 and R9. The scenes ended and the hero could
move and save again, the heart was still on the ground after a change of the map, and 5,000 gold were taken once. The other repairs were only played with the rule engine or read.

## How it gets into the game

Only `main/startup/story.000` is needed. It is the same for every language. `story.001` beside it is a log that the game writes when saving and never reads.

- **New games** start with the file.
- **Saved games** carry the quest logic with them. When the game loads one whose story has a lower version than the installed file, it merges both (`0x516ff0`, `PrepareMerge` and `Merge` in `OsirisDLL.dll`): the rules come from
  the installed file, the state from the saved game. The patch has the version 2.0.26 and GOG 2.7.68, so the file of the setup is given 2.7.70 with the fixes of the patch alone and 2.7.71 with our own repairs (2.7.69 in the setups 0.1.3 to 0.1.6). What a rule does only at the start of the game, such as hiding the key
  of Elrath, does not happen again in such a game.
- **Changing one's mind:** repairs put in later also reach saved games. The other way round they do not: a game that was saved with the repairs or the fixes keeps them after the mark is taken away, because the installed version is lower then.
  It still loads (tried).
- `installer/quest-fixes.py` makes the changes: one for the patch (40 KB, 163 bytes of it new), one for our repairs on top (80 KB, 1,087 new). Another one brings the logic of the setups 0.1.3 to 0.1.6 up to the present one of the patch. The setup applies them
  to the file of the player and checks each result by its SHA-256. The old file is kept beside it as `story.dd_original`, and Remove puts it back; if it is missing, two more change files lead back.

Tried on 2026-12-26 with the English and the German game: a new game starts and has the new rules; an old saved game in each language has them after loading and saving, and its 19,894 facts (English) are all there
unchanged. The same was tried on 2026-12-29 with version 2.7.71, again in both languages. A game whose story was changed by a mod is left alone.

## Read it again

`<patch>` is the unpacked patch, its file is `Main/startup.v2/story.000`.

```powershell
python scripts/analysis/read_story.py diff game/original/main/startup/story.000 <patch>/Main/startup.v2/story.000 '*'
```
