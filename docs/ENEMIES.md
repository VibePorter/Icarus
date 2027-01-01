# Enemies

How hostile people see the player, notice them, decide and attack in retail, what of it runs here, and the plan for the rest.

Certainty: **read** means read in the code or data of retail. **Guess** is a guess. **Ours** is an assumption of Icarus that replaces something not read or not built. Nothing here was compared with retail or seen in the running game.

## Step 1: seeing and noticing (2027-01-01)

Hostile people now look for the player. They become suspicious, then hostile, turn to the player, walk to where they saw them last, and calm down. They do not attack.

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

### Hearing (read, not built)

0x648230: each move of the player has a noise radius from a curve over speed (0x781E50), none while sneaking with the augmentation or in some stances. The way of the sound counts, not the straight line (0x7AF570). How shots and impacts arrive there was not read.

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

### Shooting (only found)

The attack starts at 0x78C7C0 and plays the action Weapon_FireLoop (0x79BF70). A test for friends in the line of fire is at 0x79BD40. Bursts are short, medium or long. People have their own inventory (0x66AB20). Which weapon, accuracy and damage they use was not read.

## Plan

Each step can be tested by itself: synthetic tests first, then a look in the first level.

1. **Seeing and noticing.** Written, see above. Look: soldiers turn to the player, and the console names the states.
2. **Hearing and shots.** Read how a shot becomes a stimulus (memory at 0x63E1C0). Noise of walking and shots makes people suspicious of a place. Test: radius by speed and stance, a shot behind a soldier.
3. **Shooting back.** Read the weapon of people, accuracy and bursts. Then an enemy in state 3 with a free line shoots bursts at the player through the same hit and health code as the player's weapon. Test: number of shots per burst, no shot through friends, damage arrives.
4. **Being hit.** A hit makes people hostile and warns friends nearby. Read how far such a warning goes.
5. **Moving in a fight.** Walking closer with the fighting animations, then cover. Needs the cover data of levels, which was not read.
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
