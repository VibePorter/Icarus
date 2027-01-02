# Cover

Issue [#4](https://github.com/VibePorter/Icarus/issues/4). The parts, in order:

1. Lines from the level, and which one somebody would take: done, see below
2. The player enters cover, moves along it and leaves it: done, see below. Round corners and to other cover: done, see below. Missing: the camera over the shoulder
3. Aiming from behind cover: done for the first person view, see below. Missing: blind fire, grenades, and the 7 native functions, which need the code that evaluates their expression
4. Doorways (step 0x32 of uber objects): not cover, and nothing here would use them yet, see below
5. People choose and use cover: done for hostile people in a fight, see below. Missing: the animations, cover while they search

## The player in cover (2027-01-02)

The key for cover (the right mouse button by default) enters when the prompt "Take Cover" is shown. With the option to hold it, letting go leaves; otherwise pressing it again does. Jumping, falling, cinematics and teleports leave too. `game/Actor/Cover.h` has `COVER_Run` and `CoverStay`, `game/Actor/CoverUpdate.h` joins them with the loaded levels, and `HackCamera::walk` moves the player.

From retail, read but not compared:

* Segments that go on within 0.1 m and 5 degrees count as one run, and what comes out of the wall within 0.8 m ends it (0x6766E0). The run must be at least 250 units long (0x691FD0).
* The feet are 0.4 m in front of the line and as far from the ends of the run (0x7B6C90). One moves only sideways (0x7B6C40).
* One is out of cover nearer than 95 units to the line or farther than 158, 95 above it or 107 below it (0x693F60).

Simplified or ours:

* Retail joins segments in one pass and measures 0.8 m around the run in both directions; ours repeats until nothing is added, and only looks in front of the wall. Its checks against the collision of the level (0x62D8C0) and the slope limit (0x691490) are missing.
* One slides to the wall at walking speed and gives up after 1.5 s. Retail plays an animation.
* One crouches if nothing is in front of the eyes at 1.8 m. In retail the player chooses, and animations decide how high they stand.
* Along cover one goes as fast as crouched.
* The view stays in first person. Retail shows the player from outside.

Synthetic tests: `tests/cover.cpp` and `sliding()` in `tests/collide.cpp`. The joining code in `CoverUpdate.cpp` and `spinnycube.cpp` has no test, and nobody has seen any of this in the game. Look for: the prompt at walls and boxes, being drawn to the wall, stopping before its end, and crouching behind low ones.

## People in cover (2027-01-02)

Hostile people with a weapon that works run to cover once they fight. Behind a high corner they hide for 1.5 s, step out, shoot a burst and go back. Behind low cover they crouch for 2.5 s instead, which includes the way down, and stand up to shoot over it, or walk out at its side if it is too high for that. They look for other cover if theirs no longer faces the player, a friend gets in the way or nothing can be hit from it. Without cover they shoot from where they stand, as before.

* `game/AI/CoverChoice`: which place is taken, and when they step out. Knows nothing of the engine.
* `game/AI/EnemyUpdate` (`useCover`): joins it to the level. The console says `Enemy 502b: takes cover 7.3 m away`, `gives up their cover` and `leaves their cover`.
* `dtp::CoverPoint` (ADMD +0x108 and +0x10C): the places. All 726 levels that were found have room for the two fields, and 62 have such places. The player uses lines instead. Levels with malformed ones load without them.

From retail. The first point was compared, see [COMPARE](COMPARE.md), the others were only read:

* A place faces up to 45 degrees to each side (0x6E95C0). One shoots over it or at the side where the threat is (0x6E9970), with the weapon 0.66 m to the side and 0.6 m ahead (0x6E9A60).
* Where one stands behind it (0x6E9010).
* The choice (0x6EA360, 0x79D070): the 50 nearest within the longest way of that person (60 m for soldiers), at a distance at which the weapon works, 3 m or more from the player, 1.5 m from other people's cover, no friend in the line of fire, no way that passes the threat within 5 m, and something to hit from there. Who is in cover only changes to a place that is no further from the best distance of the weapon (16.5 m for the rifle).
* When they stay (0x6EA1D0).

Ours, or missing:

* **Crouching** (2027-01-02, see below): retail does it with layers of animations and can mirror the pose. Here there is one pose, which looks the same at both sides, and people stand up fully to shoot; retail also has poses for aiming while crouched.
* The times for hiding and stepping out, giving up a place after two times without a shot, and looking again every 2 s.
* They do not shoot while they run. The running animation has no weapon.
* Retail never offers a place again that was left because of danger until the threat is 5 m away. We do not remember those.
* Which object must be 3 m away was not identified, we assume the player.

Checks: `coverGeometry`, `coverFriends`, `coverChoice` and `coverFight` in `tests/enemies.cpp`, `coverPoints` in `tests/level.cpp`. The joining code has none. How long a search takes in the game was not measured. **Nobody has seen it in the game.** Look for: soldiers who run to cover once they are hostile, do not stand in each other's line of fire, step out at high corners and back, and move if the player flanks them.

## Crouching behind low cover (2027-01-02)

Of the 355 places of the first level 310 are too low for somebody who stands: 153 to shoot over, 157 with a low side only. 43 are high, and two have no way to shoot and are never taken.

Read in the data and the code of retail, nothing was compared:

* Actions with names (Cover_Enter_ToHide, Cover_Hide_NPC and so on) are in a database of their own. They send triggers to the graph of the person (0x657430), and a hosted graph of the person has the states for hiding and aiming in cover.
* Its poses come from the **weapon**: a node (InstanceHosted, 0x768710) runs a graph of the weapon object on the person. So the animations are in the library of the weapon object (base data +0xC4), not in the files of the person.
* All `weapon_*_npc` objects that have these graphs use the same numbers in their library: 38 is hiding crouched, 39 hiding upright with the back to the wall, 37 the way down, 20 to 26, 14 and 15 aiming crouched.
* While hiding, people are turned to the cover like for aiming, and the pose itself puts their side and back to it (0x6E9530).

Here `AnimCrouchNode` plays 37 and then 38 over the usual way to stand and walk, with `AnimAnswer::object` for the library of the weapon. That object is loaded anyway, for its sound. The blends (0.15 s down, 0.4 s up) are ours. People do not shoot until they are up. If the animations are not loaded, they stand behind the cover as before, and the console says `too low to hide`.

Missing: the upright pose against the wall (39), the mirrored pose for the other side, aiming crouched, and layers for the weapon and breathing. What stops other bodies stays upright, as in retail (0x77C030); shots follow the pose.

Checks: `crouches` in `tests/anim_graphs.h`, `coverFight` and `coverGeometry` in `tests/enemies.cpp`. **Nobody has seen it in the game.** Look for: soldiers who go down behind low cover with their back or side to it, hands that hold a weapon nobody sees, nobody who stays down for good, and nobody who shoots before they are up.

## Aiming from cover (2027-01-02)

Pressing the trigger or holding the key for iron sights brings the player out, if a weapon is shown. Behind low cover they stand up. At an end of high cover they step out, as far past the end as they stop before it, if nothing is in the way. The shot waits until they are out. They go back 0.5 s after the last shot. Who looks more than 100 degrees away from the wall shoots from where they are, and so does somebody behind high cover away from its ends. `CoverAim` in `game/Actor/Cover.h`, `PlayerCover::Aim`.

All of this is ours. Retail has animations for it (Cover_OverAim, Cover_CornerAim and others, 0x7BE3E0) and tests the room with a shape (0x695F80, 0x695090), and the trigger alone fires blindly. The key for iron sights does nothing else yet.

The 7 native functions stay missing. Only script 0x5D9 calls them, an expression with the angle between aiming and the cover (0x7C33F0). In the first level only DTP section 0x6F6C refers to it. What retail does with that section was not found out, and nothing here evaluates it.

Synthetic tests: `aims()` in `tests/cover.cpp`. The joining code has none, and nobody has seen it in the game. Look for: standing up before the first shot, one shot per click, stepping back behind the wall, and no shots into the cover.

## Round corners and to other cover (2027-01-02)

At an end of the cover the jump key goes on. With "Round Corner" or "Swap Cover" shown, pressing it does that. If both are possible, a short press swaps and holding it goes round the corner. Gentle corners need no key: one pushes on in that direction. `COVER_Corner`, `COVER_Swap` and `CoverTravel` in `game/Actor/Cover.h` do the work.

From retail, read but not compared:

* Both start within 205 units of an end: 126 for where one stops, and 79 more (0x696520, 0x6965E0).
* A corner leads to a segment within 506 units of the end. Its free side may be turned by up to 160 degrees. Near, less sharp and looked at scores higher (0x694760). One ends up at the nearest place, outer corners at their near end, and runs of less than 351 units at their far end (0x6928D0).
* A corner is gentle up to 45 degrees (0x692460).
* A swap leads up to 1899 units across a gap, within 20 degrees of the direction of the cover, to a free side turned by at most 20 degrees. Near and straight ahead scores higher (0x694380). The player must look between 30 degrees back from the wall and 100 degrees towards the gap (0x697C40).
* There must be room for a body (0x692620) and a free way. If both lead to the same segment, a gentle corner stays a corner and the rest are swaps.

Simplified or ours:

* The way is checked with lines at the height of the waist. Retail moves a shape along it (0x7B6620, 0x695230).
* One walks there at normal speed, outside of the edge, and gives up if it takes half as long again and 0.5 s. Retail plays animations.
* Holding the key starts to count as long after 0.25 s.
* At an end one goes on in that direction. Close to both ends the view decides. Retail remembers how the player is turned.
* Retail only rounds a gentle corner if there is no room to lean out (0x695F80). Ours always does, as leaning is missing.
* Retail only offers a swap to the same line if the wall steps back by 250 units in between. Ours leaves out that check.
* The slope limit (0x691490) is missing.

Synthetic tests: `moves()` in `tests/cover.cpp`. A private check with the lines of the first level, x64 and Win32, without the check of the way: of 1340 ends, 1171 have a corner (67 of them gentle) and 468 a swap (469 on Win32). Looking for both takes 0.1 ms on average. Nobody has seen it in the game. Look for: the prompts at the ends, no jump when the key is used for this, going round boxes without getting stuck at the edge, and letting go of the key for cover on the way.

## Lines and the search (2027-01-02)

### Where cover comes from

Read in retail and checked with the data of the first level. Cover is not found in the shapes of a level. Its makers drew lines along the foot of everything that covers, and the navigation mesh has nothing to do with it either.

`ADMD` (data of a level) has at 0x24 a count and at 0x28 a list of pointers to these "markups" (0x614A40). `game/dtp/markup.h` has the layout: a matrix, an id, a kind at 0x48, and points of 0x18 bytes. Kind 17 is cover. Retail knows 14 other kinds (0x627C00), one of which (9) it searches together with cover; what they are for is not known. The first level has 248 lines, all for cover, with 945 points. Three have a single point, which retail leaves out as well.

The free side is on the right, going along the line. If the matrix mirrors the line, its points are taken in reverse order.

On x64 `cdcWorld/LevelConvert.cpp` converts the list. A malformed one says so, and the level loads without cover.

### Objects with a line of their own (2027-01-02)

Objects that physics move (family 0x20) say in their settings at +0x20 whether one can hide at them (0x6FED10, 0x7015C0). Retail puts a closed line around the foot of the box around their collision shapes, with the free side outside (0x6FFFA0). In the first level these are three metal crates, each 1 m wide, and nothing else. `COLLISION_Box` and `COVER_Around` do it here. The line follows the crate, also when it is turned or tipped over. Read, not compared.

Missing: the kind with +0x21, whose line turns with whoever comes near (0x700E20), and sections of uber objects, which need bit 1 at +0x38 and the same two bytes at +0x150. The first level has neither. People do not use these lines, as retail gives them the places of the level.

Checks: `around` in `tests/cover.cpp` and `boxes` in `tests/collisionworld.cpp`. Nobody has seen it in the game.

### Doorways are not cover (2027-01-02)

Read in retail. Step 0x32 puts a sphere around a marker of the section (+0x100, radius +0x104; 0x707470), step 0x33 removes it, and levels can have boxes for the same purpose (ADMD +0xC8 and +0xCC, none in the first level). 26 doors, vents and stalls of the first level use the step.

Only the planner of people asks for them (0x6F34D0), as the facts `InNoLingerVolume` and `WillBeInNoLingerVolume`. Among the 113 goals and 375 actions of the game two refer to them: the action `FirePanic`, which by comparison with other conditions must not start there, and the goal `Cower` names the second one in a field whose meaning is not known. Neither exists here. So the step stays skipped until people can panic. Who takes cover, and where, never depends on it.

### Which one is taken

`game/Actor/Cover.h`, for the line at which somebody looks. Each segment gets a score (0x6785F0):

* It must be within 1.5 m (474 units), at most 0.3 m below or above the feet, and the camera must be on its free side.
* The player may look at most 145 degrees away from it. The straighter they look at it, the better.
* The place is straight ahead of the feet on the line. Within half a metre of an end it is that end, or the one at which the player looks if the segment is short. It keeps 0.4 m from the ends.
* Looking at the place counts as well. Close to the line (0.8 m) a segment that is not straight ahead counts less.
* No other segment of the same line may be in the way (0x678090), within 50 degrees of slope.
* The segment found in the last 0.3 s wins, so that the prompt does not flicker.

The best score wins. Between lines a later one must be better by 0.001, or nearer (0x679650).

The limits are those of `GlobalPlayerInfo` in the Director's Cut, from 0x688 on. They are written into the code for now.

Left out: retail can ask two more functions whether a place is good (0xFF4 and 0xFF8 of the searcher). Who sets them for the player is not known.

### Checks

* `COVER_Rate` was compared with retail, see [COMPARE.md](COMPARE.md). `COVER_Find` was only read.
* Synthetic tests: `tests/cover.cpp` (in `movement`) and `markups()` in `tests/level.cpp`, with malformed lists.
* A private check with the installed first level, x64 and Win32: 245 lines are usable. Somebody 250 units in front of the middle of each of the 697 segments finds cover every time, and that same segment in 696 cases. A search over the whole level takes about 0.05 ms.
* Not seen in the game.
