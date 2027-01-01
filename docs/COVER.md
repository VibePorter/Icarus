# Cover

Issue [#4](https://github.com/VibePorter/Icarus/issues/4). The parts, in order:

1. Lines from the level, and which one somebody would take: done, see below
2. The player enters cover, moves along it and leaves it, with prompts
3. Aiming from behind cover, and the 7 native functions that wait for it
4. Doorways (step 0x32 of uber objects, 0x6F34D0)
5. People choose and use cover

## Lines and the search (2027-01-02)

Nothing in the game uses this yet.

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
