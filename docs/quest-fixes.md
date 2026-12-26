# Quest fixes missing in the GOG version

The GOG version has the newest program, but not the newest quest logic. Its compiled story is older than the last patch for the CD version. Read on 2026-12-26 from the files, not yet tried in the game.

| Version | Program | Story compiled on |
|---|---|---|
| German CD, 0.9.9.989 | 2002-07-05 | 2002-07-04 |
| GOG, 1.0.0.62 | 2013-04-16 | 2002-08-19 |
| Patch 1.0.0.34 (English and French) | 2003-05-02 | 2003-04-16 |

The readme of GOG says that the latest patch is included. For the program and its own later fixes that may be so; for the file with the quests it is not.

## What the patch changes

All objects of the story are the same in both, and two databases are new (`EndFightRunning`, `HeroKilledInEndFight`). 20 of the 478 goals differ. The effect in the third column is read from the rules.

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
| Dorian | the arrest no longer moves him and changes his dialogue in this rule | not clear, the rest may be done elsewhere |
| Dwarven_Towncrier | the goal is ended after the scene | the scene does not start again |
| Ralph | the view goes back to the hero before the guards come | no camera left behind |
| Talking Tree | the weather of the story stops at the end | no endless rain |
| Joram, Story Npcs | Joram is a character of the story | he is protected like the others |
| Npc Traders, Trade | Garth is no longer set up as a trader | fits to the change at Finnigan |
| Dialogs | another setting for the first dialogue of Zanadrix | not clear |

The texts of the dialogues are the same. One link in the dialogue tree and eight bytes of the first map differ as well. The start data of characters, items and regions differ in many places; what of it matters is
not known.

## Read it again

`<patch>` is the unpacked patch, its file is `Main/startup.v2/story.000`.

```powershell
python scripts/analysis/read_story.py diff game/original/main/startup/story.000 <patch>/Main/startup.v2/story.000 '*'
```
