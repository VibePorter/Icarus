# Enemies

How hostile people see the player, notice them, decide and attack in retail, what of it runs here, and the plan for the rest.

Certainty: **read** means read in the code or data of retail. **Guess** is a guess. **Ours** is an assumption of Icarus that replaces something not read or not built. The noise of steps, the reaction times, the shape of what they see and the rings of the spread were compared with retail in an emulator ([COMPARE](COMPARE.md)). Nothing else here was, and nothing was seen in the running game.

## Step 2: hearing (2027-01-01)

Hostile people hear the steps and the shots of the player, become suspicious and turn there.

* **Steps** (`StepNoise`, read by `readSteps`): the curve of the player over speed gives the radius, at most 12 m. Crouching makes no noise. Tested at every look, twice per second.
* **Shots**: `WeaponSettings::noise`, 70 m for the pistol and the combat rifle. Tested in the next frame. Until 2027-01-02 we took the field before it, 15 m, because retail reads the settings through a pointer that starts 4 bytes later (0x752130).
* The way on foot over the navigation mesh must not be longer than the radius (`MOVEMENT_Distance`). Without a way nothing is heard.
* **Objects** (`ENEMY_Disturb`, step 0x2D of uber objects, 0x70CE40): doors, extinguishers, taps and more disturb people once, or until step 0x2E. Some are heard so far on foot, 4 m to 25 m in the opening level. Others, such as a door that stands open, are seen: in the shape of sight and with nothing in between. Everybody notices a lasting one once. People ignore the kinds in their settings (+0x1D4, 0x790090), a list that is empty for all 56 people of the opening level. Read.

The console says `Enemy 502b: heard steps, suspicious` or `heard a shot, suspicious`.

Checks: test `enemies` (the curve, its reader with malformed data, what hearing does to the state) and `dtp`. The part that joins it to the level was only compiled. **Not run in the game.** What was compared with retail is in [COMPARE](COMPARE.md).

Uncertain or ours:

* Retail takes 2 m (`noiseSilenced`) instead of 70 m if a byte at the weapon (+0x70, +0x1C) is set, probably the silencer. We always use 70 m.
* Retail stores what was heard in memories and lets goals decide. Here people only look there, for 5 s after the last noise. People who lost the player keep their way.
* Jumps, landings, impacts of bullets, and shots of other people are not heard. Closed and locked doors do not matter.
* Of a disturbance by an object we leave out how alarming it is, how long it is remembered, and that retail lets some pass where the player may be (0x7A32A0). No hostile person was near one in a run of the opening level, so nobody was seen to react.

## Steps 3 and 4: shooting, and being hit (2027-01-01)

Hostile people shoot bursts at a player in sight. A person of a hostile faction who is hurt becomes hostile at once and turns to the player. Warning friends, the other half of step 4, is missing.

* `game/AI/BurstFire`: bursts, pauses, the magazine, the spread of bullets, and whether a bullet hits an upright body. Knows nothing of the engine.
* `game/AI/EnemyUpdate`: decides who may shoot, and does the damage, the sound and the hits.
* `game/Weapon/WeaponKinds.h` (`npcWeapons`): the two weapons that work. The level says what each person carries (`IntroDataNpc::weapon` and `items`).

The console says which weapon each enemy has, `Enemy 502b: hits the player, health 100.0 -> 86.0`, and `was hit, hostile`.

Checks: test `enemies` (bursts, pauses, reloading, interrupted bursts, long frames, the cone of bullets, hits on a body, broken settings), and new parts of `dtp`, `intro` and `game_values`. **Not run in the game.** What was compared with retail is in [COMPARE](COMPARE.md).

Assumptions of ours in these steps:

* Always the second of the five kinds of bursts, which looks like the short one. In retail goals and scripts choose.
* Bullets start at the eyes, and aim at 75 % of the height of the player. The player is an upright cylinder of 0.25 m radius, and all of it counts the same.
* They only shoot if the player is at most 0.35 rad to the side, was seen in the last look, and nobody stands on the line to them. Retail looks for friends in a wider space.
* Reloading takes as long as for the player, and ammunition never ends.
* Bullets do not hurt other people. Nobody shoots while a script has locked the player.
* There is no weapon in the hands, no shooting animation and no muzzle flash.

## Step 1: seeing and noticing (2027-01-01)

Hostile people now look for the player. They become suspicious, then hostile, turn to the player, walk to where they saw them last, and calm down.

* `game/AI/Awareness`: what is in sight, how long noticing takes, and the states. Knows nothing of the engine.
* `game/AI/EnemyUpdate`: finds the hostile people, looks twice per second, turns them or sends them off.
* `cdcResource/CharacterData` (`readSight`) and `cdcResource/DTPTypes` (`NpcSettings`) read and convert the data, `game/GlobalData` the factions.

The console says `Enemy 502b: looks for the player`, then each change of state with the distance.

Checks: test `enemies` (sight at all borders, also turned; curves; times until each state; malformed data), and new parts of `dtp`, `global` and `intro`. All on x64 and x86, each also with AddressSanitizer. **Not run in the game.**

Assumptions of ours in this step:

* The target is lost after 5 s out of sight, and calm returns after another 20 s. Retail has times of its own in goals that were not read.
* Only the attitude of the faction makes people hostile. In retail acts of the player and places do so as well.
* The line of sight goes to two points of the player, the eyes and 60 % of their height. Retail takes three bones.
* A disturbance makes people suspicious at once. In retail the planner decides what follows.
* They turn if the player is more than 0.25 rad to the side, and walk with the calm animations.

## What retail does

### Who is hostile (read)

The global database lists 110 factions at +0x10 and +0x14, 0x18 bytes each: name, flags, attitude to the player, and relations to other factions. People have the index of theirs at +0x18 of their intro data. Attitude 4 is hostile (0x64C150).

The opening level has nine people of such a faction, all soldiers in its last third. The first hub has none at the start: there the player has to do something first.

### Seeing (read)

The object data of people has, at +0x6F0, the bone of the eyes and three shapes. A shape is a pyramid with its tip cut off: width, height above and depth below at the eyes and at its end (0x648CC0, 0x648420).

| State | Range of the soldiers | At the end |
|---|---|---|
| Calm, suspicious, calmed down | 20 m | 40 m wide, 2 m up, 20 m down |
| Alert, target lost | 25 m | 80 m wide |
| Hostile | 45 m | 160 m wide |

The player has to be in the shape, then lines to bones of the player must be free (0x649880, 0x783C40). The shape is chosen by 0x648310.

### Hearing (read)

0x648230: each move of the player has a noise radius from a curve over speed (0x781E50), none while sneaking with the augmentation or in some stances. The way of the sound counts, not the straight line (0x7AF570). The curve has 32 bytes at +0x208 of the tune data, its last speed at +0x78 and the radius at +0x228.

A shot sends message 0x98 with a radius of the weapon settings, +0xFC or +0x100 (0x752E4A). 0x7A0300 receives it and keeps one of two kinds of memories: a sure one if the way is within the radius, or if people are alarmed already and the straight line is. Else a weaker one. Messages 0x97, 0x99 and 0x9A are also sent around shots and were not followed.

### Noticing (read)

Twice per second (0x64E130) a target in sight passes two stages (0x64CBF0): a disturbance, then a threat. Each needs to last for a time that grows with the distance. The curves are in the combat data of the person, for a target seen fully or partly. The player always counts as partly. For the soldiers:

| Distance | Disturbance after | Threat after another |
|---|---|---|
| up to 10 m | 0 s | 0 s |
| 15 m | 0 s | 0.5 s |
| 20 m | 0.5 s | 1 s |
| 25 m | 0.5 s | 1.5 s |

Since stages only change when they look, a near player is a threat about half a second after being seen.

### States (numbers read, names guessed)

`AiStateController` has calm 0, suspicious 1, alert 2, hostile 3, target lost 4, calmed down 5. 6 and 7 are probably knocked out and stunned. 9 switches the sense of threats off. The start state comes from the intro data.

### Deciding (read in outline)

A planner (0x641B30) picks from 113 goals with names, such as Attack, FaceThreat, SeekLostTarget, Investigate, TakeOffensiveCover and Reload. It looks for a chain of actions that makes the symbols of the goal true. Scripts can disable single actions.

### Shooting (read)

The attack starts at 0x78C7C0 and plays the action Weapon_FireLoop (0x79BF70). 0x79BD40 and 0x78C860 look for friends in the line of fire.

* **Weapon**: the intro data has the number of the item in the hands at +0x64, of the grenade at +0x68, and the items at +0x70 and +0x74, 0x2C bytes each (0x66F8F0). A pickup names two objects, one for the player and one for people (0x777040, 0x777020), with settings of their own in the same format. All nine soldiers of the opening level hold the combat rifle 10570 and also have a pistol.
* **Bursts** (0x7978C0): the settings have five kinds at +0x3C. Each gives the least and most bursts, shots per burst, and seconds between them. 0x78D1E0 waits as long between attacks.
* **Spread**: a part of the way from the middle to the side of a picture of 75 degrees (`GlobalPlayerInfo` +0xC90), divided by the first number of the difficulty (0x761AA0).

| Weapon of people | Damage | Between shots | Spread | Range | Magazine | Second kind of burst |
|---|---|---|---|---|---|---|
| Pistol | 20 | 0.3 s | 8 % | 45 m | 15 | 3 to 8 shots, 0.3 to 0.4 s pause |
| Combat rifle | 14 | 0.12 s | 9 % | 60 m | 50 | 3 to 15 shots, 1 to 3 s pause |

Not read: what chooses the kind of burst, and how long people take to reload.

## Plan

Each step can be tested by itself: synthetic tests first, then a look in the first level.

1. **Seeing and noticing.** Written, see above. Look: soldiers turn to the player, and the console names the states.
2. **Hearing and shots.** Written, see above. Look: run behind a soldier, then crouch, then shoot. Next: silencers, and impacts.
3. **Shooting back.** Written, see above. Look: soldiers shoot in bursts, the health drops, nobody shoots through walls. Next: the weapon in their hands, its flash and the animations.
4. **Being hit.** Half written: a hit makes that person hostile. Still to do: friends nearby are warned. Read how far such a warning goes.
5. **Moving in a fight.** Cover is written, see [COVER](COVER.md). Look: soldiers run to cover, those behind high corners step out to shoot, the others crouch and stand up. Next: the fighting animations, walking closer.
6. **Goals.** Only once more than about six behaviors exist, replace our fixed rules by the planner and the goals of the data.
7. **Others.** People who become hostile by what the player does, restricted zones, alarms, cameras and turrets.

Steps 2 to 4 give a first real fight. Steps 5 and 6 are the largest and the least known.

## How this was found

The same way works for other parts of retail:

1. Start from data, not code: which objects of the first level are concerned, and what differs in their records.
2. Name what is certain first. Class names come from the type information in the executable, functions from registrations of native functions and from texts.
3. Give the decompiler the layout of the few classes concerned. Most field accesses then read as names.
4. Ask for everything known about an address at once: callers, class, script name, our source, our docs.
5. Check floating point and comparisons in the disassembly; the decompiler is unreliable there.
6. Write down for each finding how sure it is, and keep guesses out of the source or mark them there.
7. Group the console output of a play test by what is missing, and do first what stopped a script.

Tools, decompiled code and game data for this stay outside of the repository.
