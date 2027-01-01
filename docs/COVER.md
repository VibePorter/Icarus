# Cover

Issue [#4](https://github.com/VibePorter/Icarus/issues/4). The parts, in order:

1. Lines from the level, and which one somebody would take: done, see below
2. The player enters cover, moves along it and leaves it: done, see below. Missing: round corners (0x697960), swapping to another cover (0x691390) and the camera over the shoulder
3. Aiming from behind cover, and the 7 native functions that wait for it
4. Doorways (step 0x32 of uber objects, 0x6F34D0)
5. People choose and use cover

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

## Lines and the search (2027-01-02)

### Where cover comes from

Read in retail and checked with the data of the first level. Cover is not found in the shapes of a level. Its makers drew lines along the foot of everything that covers, and the navigation mesh has nothing to do with it either.

`ADMD` (data of a level) has at 0x24 a count and at 0x28 a list of pointers to these "markups" (0x614A40). `game/dtp/markup.h` has the layout: a matrix, an id, a kind at 0x48, and points of 0x18 bytes. Kind 17 is cover. Retail knows 14 other kinds (0x627C00), one of which (9) it searches together with cover; what they are for is not known. The first level has 248 lines, all for cover, with 945 points. Three have a single point, which retail leaves out as well.

The free side is on the right, going along the line. If the matrix mirrors the line, its points are taken in reverse order.

On x64 `cdcWorld/LevelConvert.cpp` converts the list. A malformed one says so, and the level loads without cover.

Objects can have markups of their own too (0x7015C0). Those are missing.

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
