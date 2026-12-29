# Quest errors the last patch did not repair

Players still report quests of Divine Divinity that cannot be finished. This list says which of the reports have a cause we could find, and which further errors are in the rules. Nothing of it is repaired by our
[quest fixes](quest-fixes.md) so far, except where the table says so.

**How it was checked** (2026-12-29): read, not played. The rules come from the `story.000` that our setup installs (version 2.7.70, SHA-256 `9e393039…`), and for comparison from that of GOG (`bbc55e6a…`). The conversations are those of the
English GOG version (`dialogs.div`, `30d8f64b…`); conditions, effects and links are the same in the German one. "Goal" is the name of a part of the quest logic. "Malcolm/e" is line `e` of the conversation with Malcolm, as
`scripts/analysis/read_dialogs.py` shows it.

"Confirmed" means that the rules or the conversation lead to the reported error. How a quest looks in the game after that was not tried.

## Reported errors

The ones that hurt most come first, those the patch repairs last.

| ID | Error | Reported | State | Cause | Possible fix |
|---|---|---|---|---|---|
| P1 | Friendly characters attack: the imps Antx and Zaknadrix, the necromancer Thelyron, the orcs who look for Slasher, Garth and Drox in the wastelands, the dragon Patriarch. The first two block the main quest | [1](https://gog.com/forum/divinity_series/resistance_bug/page2), [2](https://gog.com/forum/divinity_series/divine_divinity_hostile_characters_bug), [3](https://www.gog.com/forum/divinity_series/having_issues_with_main_quest) | not repaired by the logic of the patch, cause only partly found | see [below](#friendly-characters-that-attack) | not known, look in the program first |
| P2 | Smiruk gets the axe Slasher and the game stops: no fight, no control | [1](https://gog.com/forum/divinity_series/slasher_bug), [2](https://steamcommunity.com/app/214170/discussions/0/492379159713010612), [3](https://forums.larian.com/ubbthreads.php?ubb=showflat&Number=45022), the last one says it happens after Smiruk's companions were killed | confirmed. The notes of the patch claim a repair, but the goal is the same in GOG and in the patch | Goal `Slasher`, scene 104. It goes on only when Vradnir is killed by Smiruk (`NpcKilledBy(NPC_Vradnir, NPC_Smiruk)`). If Vradnir is dead already, or something else kills him, control is never given back. If the orcs turn on the hero during this scene, he gets control back, but the scene never ends, with the same results as in R4 | when Vradnir is dead, go straight to the talk after the fight; when the orcs attack, end scene 104 |
| P3 | The dragon helmet cannot be had after the letter about Gregor went to Eolus instead of the king | [1](https://gog.com/forum/divinity_series/divine_divinity_broken_quest_for_the_dragon_armor_set) | confirmed, and the breastplate is lost as well | Conversation with Kelp Dunatrim: the question about the dragon armor (line d) is switched on only by lines 1f and 34, in which the king himself hears about the letter. So `dwarven_king_tells_hero_about_dragon_armor` stays off. The smith Grischa needs it (lines 19 and 21) to forge the breastplate, and the king gives the helmet only after that (line 1c) | in the story: once Gregor is arrested, set this switch before a talk with the king or with Grischa. Also set `dragon_armor_player_knows_about_sir_patrick`, or the old breastplate cannot be bought from Sir Patrick, only earned through Lucius' debts |
| P5 | If the talking tree is killed before their quests are taken, the wood for the summoner Corinna and a plant for the alchemist are missing | [1](https://gog.com/forum/divinity_series/thinking_of_buying_divine_divinity_but) (post 5), [2](https://forums.larian.com/ubbthreads.php?ubb=showflat&Number=45022) | confirmed, if both start invisible, which we assume | Goal `Talking Tree` makes both visible only while the tree lives and only after the quest was accepted. It ends when the tree dies. The false wood that Mpenzak sells for 200 gold can still be had | show both once their quest is accepted, also when the tree is dead. In a saved game where it is dead, this goal has ended, so the rule belongs in another one |
| P6 | The escort of the healers fails when Cybu or Elrath is exposed first | [1](https://forums.larian.com/ubbthreads.php?ubb=showflat&Number=45022) | confirmed, looks intended | Goal `Aleroth Healers`: once the hero is the local hero, the healers travel alone; `Goal Organiser` sets quest 8 to failed | none |
| P7 | The third sick citizen in the poor quarter gets angry and takes no medicine | [1](https://forums.larian.com/ubbthreads.php?ubb=showflat&Number=45022) | confirmed, looks intended | Tibus/22, an answer that is offered once the other two are healed, leads to `tibus_is_mad_at_player` | none |
| P8 | The trolls are dead before Homer asks for it | [1](https://forums.larian.com/ubbthreads.php?ubb=showflat&Number=45022) | mostly not found | Homer/a handles this case and closes the quest. Only the 100 gold are missing | none |
| P9 | Dorian disappears when his meat is taken too early | [1](https://forums.larian.com/ubbthreads.php?ubb=showflat&Number=45022) | not found | no rule reacts to the meat; the goal `Dorian` waits until Tom has given the quest | none |
| P10 | The special wine is lost when the wine merchant is arrested | [1](https://forums.larian.com/ubbthreads.php?ubb=showflat&Number=45022) | not found | Goal `Verdistis Exploding Cart` puts the wine into his room when he is arrested | none |
| P4 | The Merchants' Guild cannot be joined for 10,000 gold | [1](https://gog.com/forum/divinity_series/what_are_the_problems_with_gogs_divine_divinity/page1) (post 9) | repaired by the patch | the rule of GOG in the goal `Malcolm` waits for a form of `PreStartDialog` that nothing uses, so the gold was never counted. The patch adds the same rule with the right form | in our setup |
| P11 | Zaknadrix no longer offers the journey to the pocket universe | [1](https://www.gog.com/forum/divinity_series/having_issues_with_main_quest) | repaired by the patch | the conversation could be closed half way, with the answers for the journey not yet switched on. The patch takes the button for closing away (`DefaultDialog(…, 0)`) | in our setup |
| P12 | Finnigan's lockpicks are lost and he does not trade | [1](https://gog.com/forum/divinity_series/divine_divinity_broken_skills_and_bugs) | repaired by the patch (lockpicks) | see [quest fixes](quest-fixes.md#what-the-patch-changes) | in our setup |
| P13 | No ending after the Demon of Lies was killed by scorpions | [1](https://forums.larian.com/ubbthreads.php?ubb=showflat&Number=45022) | repaired by the patch | the victory counted only a last blow by the hero | in our setup |

Not checked: the tombs with the holy weapons, the vampire and Sir Markham, the murderer of George and Mardaneus, Commander Ralph's room, the chest in the rented house in Verdistis. The same
[thread at Larian](https://forums.larian.com/ubbthreads.php?ubb=showflat&Number=45022) names them, or the [forum of GOG](https://gog.com/forum/divinity_series/disappearing_chest_in_house_in_verdistis). It also quotes the list of 39 repairs in the patch.

P2: the rules have a rescue for hanging scenes, the goal `Unlock Story`. It waits for an event of the program, and when that comes is not known. In the reports it did not help.

### Friendly characters that attack

The start data (`main/startup/data.000`, SHA-256 `a3762c13…`, list from `0x84575`) holds a list of all characters with the group they belong to. Everyone in these reports is in the group of "Evil", with number `0x47`: `Turnak12`, `Bregor13`, `Golg14`, `Vradnir15`,
`Grim16`, `Smiruk17`, `Thelyron23`, `Antx47`, `Zanadrix59`, `Patriarch153`, `Orc garth185` and `Orc drox186`. Friendly healers and citizens are in that of "Good", number 5. These twelve are friendly only as long as their own relation to the hero says
so. We assume that this relation gets lost and that of the group takes over. That would explain why players could cure it by changing the name in the saved game.

We found no rule that makes them hostile by itself, and neither the rules about hostility nor this list differ between GOG and the patch. So the reason is probably in `div.exe`. According to a player, patch 1.33 repaired something here ("Balin class"); the present GOG program
is another one, and it is not known whether it has that repair. The twelve names are a good start for a test with a saved game.

## Errors found in the rules

| ID | Error | Cause | Possible fix |
|---|---|---|---|
| R1 | **Garden of the bees (Arakand):** the hero sides with the bee queen Lysandra, has killed one of the three wasps or bees with a name himself, and then fights Ragon. If a summoned creature or poison strikes the last blow against Ragon, the queen does not come back. Her key to the hive of the imp Antx, who is needed for the Council of Seven, is then never handed over. Whether there is another way in is not known. Without such a kill she hands over the key before the fight | Goal `Arakand` waits for `NpcKilledBy(NPC_Ragon, NPC_Hero)`. The same holds for Lysandra on the other side, where only the reward is lost. The patch repaired this very error for the Demon of Lies | count every death of the two after their last talk, whoever strikes the blow |
| R2 | **Thieves' Guild:** whoever is caught stealing the necklace in the first test can never join. Rob asks for 5,000 gold, but a hero who has it can only answer that he has not, or that he changed his mind | Rob/36, 39, 40 and 41 need `thieves_guild_player_has_enough_gold_to_pay_entrance_fee`. Goal `Thieves Guild` sets it only after `rob_player_gets_third_mission_from`, and nothing sets that; there are only two tests | set the switch for the gold in the goal `Rob`, where the gold is counted anyway, and take 5,000 gold once when he becomes a member after the failed test. That has to replace the present payments: lines 40 and 41, for a hero who comes back later, take nothing, and the goal `Thieves Guild` takes another 500 |
| R3 | **Maria killed too early:** if she is dead before Malcolm asks for it, he never learns of it. The quest stays open, and the hero has to pay the 10,000 gold for the Merchants' Guild after all | Goal `Malcolm`: `SetAndRememberDialogEvent(NPC_Maria, DIALOG_EVENT_maria_is_killed, 1)` has one argument too many. No condition reads that form | remove `NPC_Maria` |
| R4 | **Slasher, wrong axe:** if the orcs turn on the hero while Smiruk tests a wrong axe, the scene never ends. The hero can move again, but for the rules a scene is still running: time stands still, guards do nothing, and later scenes only wait in line. Presumably the game cannot be saved either | Goal `Slasher` asks for `SceneRunning(50)`, but that database holds only the value 1. Control comes back all the same, through `ShiftToNpc(NPC_Hero)`, see the note below | ask for `SceneStarted(50)` |
| R5 | Withdrawn: the wish for another healing gem at the wishing well does nothing, but no line of the conversation offers it, see [below](#left-over-no-error-for-the-player) | | |
| R6 | After Zandalor was rescued, the patrol around Lieutenant Ron stays and can still accuse the hero | Goal `Zandalor rescued` ends "Patrol Accusing", the other goal waits for "Patrol_Accusing" | same name |
| R7 | One line of the bow maker Gavanariel, about the wood of the talking tree, usually does not appear | Goal `Gavanariel` asks `ObjectInInventory` without the count | add the 1 |
| R8 | Shrimpo keeps fighting when the hero leaves the graveyard | the goal sets "Shrimpo attacked" and asks for "Shrimpo attacks" | same name |

In R4 and in the last part of P2 control is switched off twice and on only once. That it comes back nevertheless is an assumption: `InterfaceDisabled` would be a switch and not a counter. Two other scenes
are built the same way, `Elona Captures Player` and `Damned One Summoning`.

R4 and the last part of P2 need something that angers the orcs in those few seconds, such as a summoned creature. The hero himself cannot do anything then.

Two conversations have errors of their own, Lain (85) and Magdalena (8071). They are described in [original-engine.md](original-engine.md).

### Left over, no error for the player

About 30 more switches are needed by a line or a rule and set by nothing. Most belong to content that was dropped: Tibus moving to Verdistis, William in prison, honey from Trisha, the archers' guild, Burleigh losing his fight, the wood
Mpenzak sells for 5,000 gold, a second teleporter pyramid and another healing gem from the wishing well (Wishing_Well/15 and 1a, which nothing leads to). Some only change a text. Zandalor, for example, always speaks of the second marked one as "he". The rules also hold procedures of the developers for skipping parts of the game.

Names in the rules differ in upper and lower case in several places. That does no harm: the gong of the main quest is one of them (`COS gong` and `cos gong`), and it works.

## Read it again

```powershell
python scripts/analysis/check_story.py game/work/main/startup/story.000 game/original/localizations/english
```

It lists conditions that no rule provides and switches nothing sets. Each line is a candidate that has to be read by hand. It finds R2, R3 and R7; the others came from reading the goals. For P4 it still shows the useless rule of GOG, which the patch has left in.
