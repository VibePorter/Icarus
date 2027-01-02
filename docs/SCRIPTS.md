# Script interpreter and native functions

What runs of the game's scripts, and what is missing. The newest section is first. Test counts are those of the day a section was written.

## Lights (2027-01-01)

`deferredlight` and `deferredobjgroup` 0 to 5 start, stop and replace the animations of a light or of a group: the first three that of color and size, the others that of the direction. What they do is in [RENDERER](RENDERER.md). A group belongs to the unit (134 and 138 of its PostProcessing) and names its lights by their instances. It can also have parts of other objects (0x4ECBC0), which are skipped with a message: none of the 59 groups in the 726 units of the game has any.

Tests: `native_methods` and `level_layout`.

## Most of the last 59 functions of the first level (2027-01-01)

The scripts of the first level now lack 14 native functions. All meanings are read in the code of retail. A 20 s run of the level ended normally on both widths without a malformed value, but it does not show which of these were called.

* Values: `action` 1 (is it of a kind), `conversation` 3, `unitref` 6 and 7, `smartscript` 4, 8 and 18 (floats), `gamebase` 57, `dlcsystem` 0 (the Director's Cut has 1, 2 and 4), and the types `stance`, `occupation`, `animgraphrtvalue` and `upgradedescriptor`.
* Objects: `instance` 13 and 16 (hidden, visible), 55 (a variable of the animation graph has the value of a smartscript from then on, also when that changes), `uberobjectbase` 9.
* People: `actor` 28 (puts the weapon away and says whether there was one), 78 and 79, 137 (height of the fall so far), 146, `actornpc` 12, 27 and 32, and `aicontroller` 5, 8, 9 and 45: a script can give a person an occupation for some seconds.
* `triggervolumebase` 18 harms who is inside. The first level has 28 fires with 5 points per second for the player and 0.5 for others. The energy that a volume takes goes by calls and not by time, as in retail.
* `gameglobalsbase` 3 (0x78ABD0) calls function 9 of the script of every loaded unit with the player. `actorplayer` 33 (is upgrade 0x37 in use) is always false, like 30 to 32. `scaleformmovie` 1 would load a movie ahead and does nothing, because movies load when they start here.
* Values of `scaleformmovie`, `marker`, `defendpoint` and `health` can be stored, but their initial value is not read yet.
* Three scenes (scripts 0x8B0D, 0x8AD8 and 0x7C27) get no script object: none of their parents names a native type. What retail does with them is unknown.
* Skipped and reported: `defendpoint` 0 and 1, `health` 6, `actor` 24 and 139, `actornpc` 14, `triggervolumebase` 19 and 20, `uberobjectbase` 14, `gamebase` 36, 37 and 49 (end of the game), `trophy` 7.

Still missing, and why:

* `smartbase` 2 and 3, `smartfunction_actor` 2 and four `smartfloat_` types (7): one expression for aiming from cover uses them, and nothing evaluates it yet, see [COVER](COVER.md).
* `cinematicmanager` 0 to 2, `video` 0 and 2: only the script of cinematic managers calls them. The level has none.
* `projectile` 1 and 6: there are no projectiles yet.

Added after that:

* `deadbodybase` 0 (searched, always false as nobody can search) and 1 (has items), `actornpc` 31 (searched). The 30 bodies of the first level have data of type 0x40C and no items.
* `conversation` 2, the name of a conversation for scripts. It is not read for lines that a person offers.
* `triggerplanebase`, see [GAMEPLAY](GAMEPLAY.md).

Tests: natives, gamevalues, health, dtp, intro, uber and conversation. All four suites pass (x64 50, Win32 52, with AddressSanitizer 46 and 48).

## Twenty more native functions (2027-01-01)

The first level now lacks 93 instead of 113 (128 calls). Its scripts no longer stop at `actorplayer` 60 and `npcinteraction` 1, where a play test did.

* Work: `action` 0 (the same action), `actor` 8 (a new controller by name, see [controllers](#controllers-2027-01-01)), 112 (stunned, always false as such hits do nothing here) and 117 (type of the last damage), `actorplayer` 48 (ready, which here only means alive) and 60 (puts the weapon away), `gamebase` 43 (still loading), `instance` 5 (empty, as in retail).
* Gives 0 and is reported: `actor` 116, the direction of the last hit.
* Skipped and reported: `actornpc` 39 (7 works since 2027-01-01, see [MOVEMENT](MOVEMENT.md)), `actorplayer` 35, `aimanager` 5, 6, 8, 9 and 16, `gamebase` 5, `npcinteraction` 1. `soundgroup` works since 2027-01-01, see [AUDIO](AUDIO.md).

The numbers in the next section are from before this.

## All native functions of retail (2027-01-01)

Read in the code: 0x844260 creates the 352 native script types, with the constructors 0x5D8A00 and 0x5D89C0 (package, name). Each sets its functions in `InitType` (slot 3 of the vtable) by calling 0x5D8AF0(index, function). That gives 1,587 functions, and every one of the 1,572 such calls in the exe belongs to a type (some types share an `InitType`). Most functions only convert arguments and call the one that does the work. Retail has no names for them, only numbers, so a name is a type and an index. The types of arguments and results come from the scripts.

Here 273 of them are registered: 216 do something, 39 are skipped and reported, 8 have a fixed answer, and 10 are empty, as in retail. The 29 addresses that our tables name all agree with this list.

One was wrong: `bark` was registered as function 30 of `actornpc`, which takes a bool, and would have used that bool as an address. Barks are function 30 of `controller` (0x835860). Only one script of the game calls the one of `actornpc`, not in the opening levels. It is skipped now.

### What the first level needs

Counted are the calls in the code of all scripts of `det_sarifhq_rail_tutorial` and its 33 objects. That a call is there does not mean that it runs. These scripts call 266 different native functions, 113 of which are missing here. A script that gets to one of those stops. In calls it is 199 of 2,084, and another 131 are skipped.

| Type | Missing | Calls | Most called |
|---|---|---|---|
| `actor` | 12 | 33 | 117 (damage type of its health system), 8 (a controller by name), 112, 116 |
| `controller` | 11 | 27 | 19, 3 (asks about an action), 5, 2 (on or off), 11 (its actor), 30 (bark) |
| `action` | 2 | 16 | 0 (equal), 1 |
| `playercontroller` | 7 | 16 | 8 and 9 (HUD groups), 4, 5 |
| `actornpc` | 10 | 15 | 7 (a set of waypoints), 31, 32, 39 |
| `actorplayer` | 8 | 11 | 35, 48, 60 |
| `aicontroller` | 10 | 10 | once each |
| `aimanager`, `gamebase` | 5, 6 | 8 each | 9, 16; 5, 43 |
| `instance` | 4 | 7 | 5 |
| 26 others | 38 | 48 | `soundgroup` 7 (works since), `cinematicmanager` 0 and 1, `triggervolumebase` 18 |

The functions of `controller`, `playercontroller` and `aicontroller` were missing when this was counted. See the next section.

## Controllers (2027-01-01)

A controller is the script object that steers a person or the player (`game/script/game/NsController.cpp`). Retail keeps its AI and the input of the player in there. Here those are systems of their own, which the functions ask.

* **Creation (read).** Function 0 of `actor` is virtual. Scripts override it to return a new controller, and 0x784830 keeps the answer at +0x44 of the actor. The script of the player makes one with the instruction `NEW`, which the interpreter runs now (0x5DF900). Those of people call function 8 of `actor` with a name, and that asks function 0 of the script whose type the tune data of `globalscripting.drm` begins with (0x155F3). Here a controller is created when function 9 of `actor` is first called.
* **Work:** `controller` 2 (on or off, which nothing reads yet), 11, 19 (stop), 27 and 28 (put at an anchor or a place), 30 (bark); `playercontroller` 1 (look up or down), 4 and 5 (hide and show the arms and the weapon), 6 to 9 (HUD groups); `aicontroller` 1 (state), 2 to 4 (end the occupation), 12 (notice the player); `actor` 101 (low health); `hudgroup` 0.
* **HUD groups** are a stack, and the top one says which movies are seen. The [next section](#energy-controls-and-the-hud-of-the-player-2027-01-01) says where a group gets them from. A checkpoint keeps the stack.
* **Actions** do not exist here: `controller` 0 and 3 answer no, 5 has nothing to end. `controller` 4, 12, 13, 23 and 31, `playercontroller` 3, and `aicontroller` 44 and 50 are reported and skipped. `actorplayer` 30 to 32 answer no, as those upgrades do nothing here.
* **Guesses:** that a positive angle of `playercontroller` 1 looks up. That of retail was not followed to the camera.
* **Missing:** `aicontroller` 5, 8, 9 and 45, which need values of the type `occupation`, and the functions that only the AI of retail has scripts call. Somebody who is put at an anchor does not move with what that is on.

Checked: `game_values` and `script_exec`. In the first level on both widths (600 frames) the player's script gets its controller, and with a temporary line that asked for everybody's, all 56 people got theirs. No cinematic that uses the other functions was played, so moving people, hiding the weapon, tilting the view and the HUD groups are not seen in the game.

## Energy, controls and the HUD of the player (2027-01-01)

Functions of `actorplayer`. The rules of energy are in [HEALTH](HEALTH.md).

* **Work:** 4 to 12 (energy, cells, and their values), 13 to 16 (use, empty, add, fill), 17 and 18 (heal up to the maximum, or above it), 22 to 25 (augmentations fail, for a while or until they are restored, and whether they do), 26 (an effect, of which only changed augmentation values do something), 39 (only pausing and commentary still work), 40 (stops the updates of the player), 49 (input map), 51 (falling, which has an input map of its own).
* **Input maps (read, seen in the game).** An input map lists the logic inputs that work at the moment (0x4ACBA0). `inputmap_database` has them, and has to be loaded after the logic inputs. The spawn point gives the first one (`PlayerIntro`), scripts others. In the opening level it has walking and Use, but neither shooting nor sprinting. Code: `game/PlayerControls.cpp`.
* **HUD groups (read, seen in the game).** The spawn point also names a table of groups, and each group lists its movies by their place in `GlobalScaleformDatabase` (0x81D080). A group that is not in the table has none. In the opening level group 1 is empty, so there is no HUD at its start.
* **Failing augmentations (read, seen in the game).** The global data of the player has replacement values for that time. The opening level starts with it, and energy does not come back then.
* **Missing:** 27 to 29, 34, 35, 45 and 46, `gamebase` 36 and 37, `health` 6. 50 (an input map for aiming) is reported and skipped, and nothing uses the one for sprinting. Entries of a HUD group can have a delay, which is not used. Only the health, reticle, weapon and prompt movies follow the groups, not subtitles and tutorials. The menu keys ignore the input map. Messages 0xD, 0x49 and 0x1BD are not sent.
* **Guess:** a failure ends when another level is loaded.

Checked: `health`, `dtp`, `globals`, `game_values` (synthetic and malformed data), and the opening level on both widths for 600 frames.

## Conversations with people (2026-12-31)

Scripts can start them too (2027-01-01): function 1 of the script type `conversation` (0x7CC610). Before, that call stopped the script. The elevator of Sarif HQ uses it at the start of its ride (script `0x7c37`): instance `0x5112` stands for conversation `0x7cc6`, the radio call that begins with "Pritchard, where's Megan?". The record of such a value is a `NativeConversationInit`. Its other kind, a line that a person offers, is reported once and skipped; functions 0, 2 and 3 are missing, and a script that calls one stops. Checked: record and call in `game_values` and `native_methods`, and outside of the game the reader and runner said the five lines of `0x7cc6` in order. CTest 48/48 x64 and 50/50 Win32, AddressSanitizer 44/44 and 46/46 (MSVC 19.44, RelWithDebInfo, Ninja, Rust off). Not heard in the game yet. The same ride still stops scripts at function 1 of `npcinteraction`, function 26 of `actor` and function 2 of `tutorial`.

A first version. Conversations of people are read by the same code as briefings, and `Talks` in `game/Conversation.cpp` runs them side by side. An instance of its own stands for each; its data names the conversation and who takes part (`readTalk`, 0x6B9BB0). Action 0 of sequencer graphs starts, stops, leaves or resumes it. One that was left goes on at the same step when it is resumed. The graph is told when a conversation is over.

* Works: lines of people, from where they stand and with their faces, lines of the player, their texts, and all steps that briefings have. A person who speaks says nothing else meanwhile. A conversation does not start if somebody who takes part is not there.
* Options can depend on a function of the conversation's script (193) or on objectives (7). The player answers with the arrow keys and Enter, as in briefings.
* Reported once and passed over: animations of people, cameras, moods ("Set Emotion"), "Personality", lines that are chosen by their event (100), and options for the social augmentation.
* Reported once, and the conversation ends: shops, social steps, options with other conditions (25), and what also ends a briefing.
* Differs from retail: the player can walk away and do anything meanwhile, the camera stays where it is, and options are a plain list. A line is heard from nowhere if the data does not say who speaks (145 of 407 instances name nobody), where retail takes a default person.

Checked without the game: all 803 conversations and briefings of the installed game are read on both widths, with 3,128 lines of people and 1,432 of the player. The reader of the instance data, the runner and the new condition of graphs passed synthetic tests (`conversation`, `sequencer`). CTest 42/42 x64 and 44/44 Win32, AddressSanitizer 39/39 and 41/41 (MSVC 19.44, RelWithDebInfo, Ninja, Rust off). `BriefingUpdate.cpp` and `BarksUpdate.cpp`, which connect this to instances and sounds, were only compiled. No conversation has been started in the game yet, and nobody has listened to one. Not run: Rust, other platforms, levels, and a comparison with retail.

## Briefings (2026-12-31)

A briefing is somebody speaking over the radio, or a comment by the developers of the game. It has the same data as a conversation: a graph of lines and other steps. `cdcResource/ConversationData.cpp` reads it on both widths, `game/Conversation.cpp` runs it without knowing the game, and `game/BriefingUpdate.cpp` connects it. Traced from the PC executable, addresses are in the code.

* Works: `briefing` natives 1, 2 and 4 to 7 (offer the next one, play, is this one playing, is any, was it heard, stop), `actorplayer` 44, and action 19 of sequencer graphs. One plays after the other. Lines have a sound and a text, wait for their delay and last at least as long. A line without a sound is only a pause, and its text is not shown, like in retail.
* Steps that work: lines, delays, random choices, questions about objectives, functions of the briefing's own script, "SmartScript", "Choice", and starting or stopping graphs, variables and other briefings.
* Reported once and not done: choices whose options have conditions, other questions and functions with arguments end the briefing. The objective on the screen and loading units are skipped. `briefing` 3 is not registered.
* A "SmartScript" step runs no script. It compares a bool or int variable of the game with the numbers of each exit (0x6CB5D0). If none fits, any exit is taken. Each of the 23 in briefings reads a shared variable. The 180 in other conversations are read the same way. Floats are reported, retail has none here.
* A "Choice" step (0x6C9390) shows up to four options, at the right, top, left and bottom, and waits without a time limit until the player accepts one. The arrow keys choose, which do not move the player then, and Enter accepts. 20 of the 21 in briefings work; `0x2064` has options with a condition that is not known, and a screen of its own.
* Commentary only plays with the option on. A volume then says that there is some, and F (`actor` 93, action `Trigger_Commentary`) plays or stops it. `actor` 93 is false for every other action.
* Differs from retail: no movie shows who speaks, so all texts are subtitles and the options a plain list, an option without a text shows its name, and a briefing does not wait for what the player is doing (0x6BD491).

Two errors showed up on the way. The player ran the script of the spawn point, which is empty, instead of its own, so scripts did not recognize it as `actorplayer`. And on x64 a script lost an action whose data is in a file that the level does not name; now its id is kept and looked up when it is needed.

All 803 conversations and briefings of the installed game are read on both widths. 439 are briefings, of which 279 are commentary. All briefings of the opening level are commentary, so they do not lead to the first mission. In `det_sarifhq_rail_tutorial`, with the option on, walking to `(3082,20079)` with a simulated key press gave the same on x64 and Win32: the offered briefing `0x7CC5` begins, its first line plays for 77 s with text 4995, which then goes away, and after the 18 s that its data asks for the second one follows. The commentary of the volume, `0x7CBD`, comes after it; it was only reached with the silent device, which ends some sounds at once. With the option off nothing is said.

A temporary probe also started the radio message `0x2EE` from the title, on both widths and before loading three different levels. It went on during the loading, and five of its eight lines played with their texts. Then it came to a "SmartScript" step and ended, so the rest was missing. These steps have been added since, but `0x2EE` was not played again. No script or graph has started a radio message in a run yet. Nobody has listened to any of this or pressed the key by hand.

Tests: `conversation` (reader, malformed data and runner), and more in `sequencer`, `natives`, `values` and `dtp`. CTest: 41/41 x64 and 43/43 Win32 (MSVC 19.44, RelWithDebInfo, Ninja, Rust off). AddressSanitizer: 38/38 and 40/40. `tools/level_runs.py`, one cycle: 82 of 94 on both widths, the other 12 have an empty picture as before. Eight menu modes passed on both. Not run: Rust, other platforms, FMOD, two load cycles, and a comparison with retail.

After the "SmartScript" and "Choice" steps and the merge with videos: CTest 42/42 x64 and 44/44 Win32, AddressSanitizer 39/39 and 41/41, and all 803 conversations are still read on both widths. The game itself was not run with these steps.

## First New Game level trace (2026-12-31)

`ICARUS_MENU_SMOKE=first-level` selects New Game at the title, advances `det_sarifhq_rail_tutorial` for 600 fixed 1/30-second world frames, and records the player's feet, assigned mission and objective counts, active scenario count, trigger crossings, and relevant native calls. It exits after a GPU readback. `ICARUS_FIRST_LEVEL_WALK_TO=x,y` optionally walks toward a point using normal collision; `ICARUS_FIRST_LEVEL_WALK_VIA=x,y` supplies a first waypoint. The diagnostic only runs with this smoke mode. Give `BIGFILE` the installed archive path and `ICARUS_SETTINGS_FILE` a temporary file outside the repository. For example, from a configured build directory in PowerShell:

```powershell
$env:ICARUS_MENU_SMOKE = 'first-level'
$env:ICARUS_FIRST_LEVEL_WALK_TO = '3082,20079'
& .\dxhr.exe 2> first-level.stderr.log
```

The x64 run with no walking entered trigger volumes `0x5098` (`triggervolume14`) and `0x5777` at spawn. Both had script handlers and returned successfully. The handler for `0x5098` called `sequencergraph` native function 1, which was skipped then (see [Sequencer graphs](#sequencer-graphs-2026-12-31)). Walking toward `(3082,20079)` crossed out of `0x5098` and into `0x57df` (`commentarymegan_office`). Its handler called `briefing` functions 4, 5 and 2; function 2 reported a skipped briefing. No hard script function failure was logged. At each sample through 20 simulated seconds, the level remained loaded and assigned missions, assigned objectives and active scenarios were all zero. The first intended objective therefore remains **unknown** from this trace. The skipped authored calls are concrete missing behavior on the observed path; the trace does not prove which call should start the mission.

A direct walk toward the next nearby volume `0x57e0` (`commentarywalk_and_talk_a`), and a walk via `0x57df`, stopped at level collision before entering it. The capture shows an interior balcony or railing; these straight-line waypoints do not establish that the normal route is blocked. No level exit or usable target was reached. This is a repeatable diagnostic, not a complete playthrough or a comparison with the retail executable.

Verified with MSVC 19.44, RelWithDebInfo, Ninja, Rust disabled, x64 and Win32. Both the stationary and walking trace exited 0 on each width, reached 600 world frames and produced the same trigger/native call sequence. The ordinary `newgame` mode also exited 0 on x64 and ran 90 frames. The x64 engine CTest suite passed 37/37, and the standalone suite passed 35/35. The Win32 engine suite passed 40/40, and the standalone suite passed 38/38. Commands, with separate build directories for each architecture:

```text
cmake -S . -B <engine-build> -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DICARUS_TESTS=ON -DICARUS_DX11_PROBE=ON -DICARUS_RUST=OFF
cmake --build <engine-build> -j 4
ctest --test-dir <engine-build> -j 4 --output-on-failure
cmake -S tests -B <standalone-build> -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build <standalone-build> -j 4
ctest --test-dir <standalone-build> -j 4 --output-on-failure
```

The installed archive and all captures and logs stayed outside the worktree. No manual route traversal, retail runtime comparison, Rust build, other platform build or sanitizer run was done; this change adds opt-in diagnostic logging and no resource ownership changes.

Again after merging it with the faces and the mission details, on 2026-12-31: 39/39 CTests on x64 and 41/41 on Win32, the standalone tests under AddressSanitizer 36/36 and 38/38, and all 94 units of `tools/level_runs.py` with the same pictures on both widths. The trace, with and without walking, exited with 0 and entered the same volumes. Positions differ by less than one unit between runs.

## Animation trigger native

`instance` native 4 now sends its signed argument to the instance's animation graph and returns whether a transition was taken. The graph uses the low 16 bits. With no instance or graph the answer is false. The callback and missing-instance case passed `game_values` on x64 and Win32; `anim_layout` tests the graph runner. The older survey below describes what was missing before this change.

## Equipment, upgrades and removing objects

A new player now has the items and augmentations of the spawn point, and scripts can ask for upgrades and remove instances. Behavior follows the 32-bit DXHRDC.exe unless noted.

* The data of a spawn point (type 0x40B, game/dtp/objecttypes/playerintro.h) lists items and upgrades. In the hangar that is a pistol, 20 rounds and two more items. That of New Game in Sarif HQ has the combat rifle. None of the spawn points read in these two levels and det_city_sarif lists upgrades, so that part is only tested with synthetic data.
* 21 augmentations are listed in the player's global data. Those without a cost are there from the start, with every free upgrade whose requirements are met (0x65E010, 0x65DE90). That makes 12 upgrades (game/PlayerAugmentations.cpp).
* augmentationupgrade 0 compares, 1 tells whether an upgrade is installed, 2 whether the player could buy it now, and 3 installs it.
* Equipment is given once. It stays when another level is loaded, and New Game after a return to the title starts again.
* instance 11 removes the instance at the end of the frame (0x4D5460). The sections of an uber object go with it, as in retail (0x4F4490).

Gaps:

* Upgrades change nothing yet: their values are not applied, and uber objects that need an augmentation still can't be used.
* Weapons other than the pistol and the combat rifle ([WEAPONS](WEAPONS.md)) and the other members of the spawn data are not used.
* instance 11 does not end the sounds and effects of the instance. Retail sends some objects a message instead (flag 4 of their base data), and what they do with it is not known. Here they are removed like the others.
* controller 3 and 5 are reached now, but there are no actions: 3 answers no and is reported, 5 does nothing.

tests/natives.cpp covers upgrades and equipment, tests/intro.cpp, tests/dtp.cpp and tests/globals.cpp the data on both widths with malformed cases, tests/gamevalues.cpp instance 11. Verified on 2026-12-30, MSVC RelWithDebInfo, Rust off:

* `cmake --build <build-dir>` and `ctest --test-dir <build-dir> -j 5 --output-on-failure` passed 37/37 x64 and 39/39 Win32. The standalone tests (`cmake -S tests`, with `/fsanitize=address`) passed 34/34 x64 and 36/36 Win32.
* The hangar and Sarif HQ ran two cycles on both widths, exited with 0 and drew the same first picture on both. Temporary output in a copy of the tree showed the equipment above, given once.
* The menu modes idle, newgame, exit, back, pause-title and objectives returned 0 on both widths.
* With temporary code, eight uber objects were removed in the middle of each level, x64 under AddressSanitizer. There were no reports, and the levels unloaded to no instances.
* No script of these two levels called the new functions during the runs. The survey was not repeated, and retail was not compared at run time.

## What starts scenarios

In normal play the story starts them: triggers, conversations and level scripts, and a scenario stays active from one level to the next. That needs level progression, which does not exist here. So a level that is loaded directly had almost none of its people.

The developers left a tool for this. The master unit of each region (det_city__masterunit and others, named among the neighbors of a level at UnitData +0x68) holds `scenario_chooser` objects and a conversation with four options. An option sends a named message (`choseOption1` to `choseOption4`) to the chooser, whose script then starts the scenarios of that part of the story. `--scene` now loads the master unit and chooses option 1 in all its choosers (game/script/game/StoryChapter.cpp). `ICARUS_CHAPTER` sets another option, 0 none. New Game chooses none, and automatic runs are left alone.

New Game and every change of the level load the master unit too, because it also holds objects that scripts of the level use. Without it Megan never spoke in the opening level: trigger volume `0x5098` around the start starts graph `0x7ba5` of dispatcher `0x501e`, which is in `det_sarifhq__masterunit`. The graph waits 10 s and then lets her say something every 25 s, until the player has talked to her. It is loaded before a checkpoint is restored, which has the state of its objects. The handler also calls function 22 of the player, whose purpose is unknown. A function that is missing ends the whole script, so 22 to 24, 34, 39, 40, 45 and 51, which return nothing, are now reported and skipped. In an automatic New Game run of 50 s (`ICARUS_MENU_SMOKE=first-level`, with the frame limit raised) Megan spoke twice.

What was needed:

* Transitions of uber objects that wait for a named message (trigger 0x2E, 0x704D00). Their name is now converted for 64-bit too.
* actor 66, actorplayer 1 and 16, which only report that they are skipped.
* cdcSound/sfxmarker.cpp read units that were still loading. It crashed when a chapter loaded dozens of units at once.

In det_city_sarif the four options start 34, 68, 38 and 41 scenarios. The chapter is also chosen in det_city_police, det_sarif_industries and det_adam_apt_c. dlc_hangar and det_sarifhq_rail_tutorial have no chooser.

Different from retail: the menu is not shown, the message is sent directly and the player is not moved to the start of the chapter. Which option the developers meant for which part was not checked beyond the names of the scenarios. Retail was not compared at run time.

tests/uber.cpp covers messages, tests/level.cpp the name of the master unit on both widths. Verified on 2026-12-30, MSVC RelWithDebInfo, Rust off: 37/37 x64 and 39/39 Win32 CTests, 21/21 under AddressSanitizer on both widths, and the scene and menu runs. The levels above ran two cycles on both widths with chapter 1 and unloaded to no instances; the four options of det_city_sarif ran on both widths. In one of nine x64 runs the second Sarif HQ picture differed; why is not known.

## Scenarios

A scenario adds objects to levels while it is active: people of a conversation, loot of a chapter, the lighting of an event. Scripts can now preload, start and stop them (cdcWorld/Scenario.cpp, game/script/game/NsScenario.cpp). Behavior follows the 32-bit DXHRDC.exe unless noted. In the survey described below 4,863 of 5,356 functions now have everything they need, 343 more than before.

* scenario_database.drm lists 358 scenarios for all levels. Each has a script object and one or more units, which are level files with objects and a script but without scenery. Every unit names the level it belongs to. Units without a file are ignored.
* scenario 0 loads the units of the levels that are there. scenario 1 also shows them, 2 removes them, 3 does nothing and 4 tells whether the scenario is active. After a start or stop the script gets its function 5 or 6. scenariomanager 0 stops all. scenarioref 1 returns the script object.
* The objects of a preloaded unit wait until the scenario starts. The script of the unit does not wait.
* Stopping takes effect once per frame. A scenario that is stopped and started again before that stays without units, as in retail.
* If a level comes later, the units for it are added then. If it goes, its units go with it. A level loaded again gets them back.

Different from retail:

* The database is loaded before the first level. In retail a script object of the type scenariomanager does this, which nothing creates here. So scenariomanager 0 is only tested with synthetic scripts.
* Units and their objects load at once at the end of the frame, not over many frames. Starting a large scenario makes the picture stop for a moment.

Gaps: the state of the objects is not saved when a scenario stops, which is reported if a script asks for it. Objects that retail keeps after a stop (5 units have some) are removed. Characters only stand there, because there is no AI.

HackFileSystem::FileExists always said yes. It now looks for the file. The game itself asks the archive.

tests/level.cpp loads synthetic scenarios through stream.cpp: missing and malformed databases, scenarios and units, preload, start and stop in several orders, two levels, unloading at each step, and loading everything twice. tests/dtp.cpp covers the conversion for 64-bit. Verified on 2026-12-30 with MSVC RelWithDebInfo and Rust off:

* `cmake --build <build-dir> --clean-first` and `ctest --test-dir <build-dir> -j 4 --output-on-failure` passed 37/37 x64 and 39/39 Win32. The 21 memory-related tests passed under AddressSanitizer on both widths.
* The hangar and Sarif HQ ran two cycles on both widths and exited with 0, with the pictures from before. The menu runs passed on both widths. No scenario starts there by itself in such a short run.
* Temporary code, removed again, sent the event for entering to the trigger volume 20625 in Sarif HQ. Its script started the scenario with Barrett (7eac) and the two objects appeared, on both widths.
* Temporary code started, stopped and started again every scenario of a level: 4 in Sarif HQ and 9 in dlc_hangar on both widths, and on x64 those of dlc_cargo_int, det_city_sarif, det_city_police and det_sarif_industries, 16 to 23 each. All units loaded, all objects left with the level, and the runs exited with 0. The most objects at once were 1,109, in det_sarif_industries.
* None of these levels started a scenario by itself in five frames. Whether the city levels should, and what does it in retail, is not known.
* Not run: walking into a trigger volume by hand, a look at the added objects, other levels, Rust, GNU, Linux, and a comparison with retail at run time.

## Clocks

`game/script/game/NtClock.cpp` has the script type `clock` of `game/script/core/core` with all nine functions: start, stop, pause, go on, whether it runs, its time, its limit, a new limit, and whether two are the same. Behavior follows the 32-bit DXHRDC.exe (0x4d4380 to 0x4d4932). A record is 12 bytes: whether it runs at first, the limit in seconds, and whether it repeats.

* When the time reaches the limit, function 28 of corebase is called in the script that has the clock, with the clock as the argument. This happens once, or each time for one that repeats, at most once per frame. The time goes on afterwards.
* Starting one that runs does nothing. Otherwise it starts from zero, also after a pause. A new limit lets it report again.
* They go on with the time of the game, once per frame before the sensors. Where retail does this in a frame was not looked up.
* Retail forgets the owner of a clock when that is gone. Here this also happens when the value that the clock was made for is overwritten.

`tests/gamevalues.cpp` covers them. CTest: 48/48 x64 and 50/50 Win32 (MSVC 19.44, RelWithDebInfo, Ninja, Rust off), AddressSanitizer 44/44 and 46/46. Not run: the game.

## Security cameras

The script of the security cameras in Sarif HQ runs (0x2136 in the messages). It has a sensor in the lens and sends the camera an event when the player comes into view or leaves. Behavior follows the 32-bit DXHRDC.exe unless noted.

* Sensors now report the player. Ours wanted a script of an actor, but the player has the script of the spawn point in the level, here one of a plain instance. Retail only asks for an instance (0x7c95e0). NPCs are still found by their actor script.
* What carries a sensor does not block its view. This is an assumption: the lens is 16 units inside a box of the camera, which hid everything. In retail neither the list of ignored objects of the sensor, the collision filter nor the actions of uber objects explain why it sees.
* uberobjectbase 2 gives an anchor at a marker of a section (0x4d7070). The camera puts its sensor there.
* actor 42 is false. In retail it reads the debug setting "AI/Ignore Player".
* Skipped and reported, because the systems are missing: the radar (radarmanager 0 to 4) and the targets of uber objects (uberobjectbase 7 and 8). So cameras do not aim at the player and are on no radar, and nobody hears an alarm.

In the survey described below 4,520 of 5,356 functions now have everything they need, 13 more than before. The ones that would help most are scenario 4, 1 and 2, then instance 4.

Gaps: uberobjectbase 4 and 10 are missing. In retail the player may get an actorplayer script some other way than through the spawn point. None was found, so scripts that expect one from the player in Sarif HQ are not checked.

tests/gamevalues.cpp covers anchors at sections, the own object of a sensor and a player without an actor script. Verified on 2026-12-30 with MSVC RelWithDebInfo and Rust off:

* `cmake --build <build-dir> --clean-first` and `ctest --test-dir <build-dir> -j 4 --output-on-failure` passed 37/37 x64 and 39/39 Win32. The 21 memory-related tests passed under AddressSanitizer on both widths.
* Temporary code, removed again, put the player in front of each of the three cameras in Sarif HQ (x64) and away again. Each time the script ran, sent its event to the right camera and did not stop.
* The hangar and Sarif HQ ran two cycles on both widths and exited with 0. The six messages about this script are gone, and the radar is reported as skipped. The pictures are as before. The menu runs passed on both widths.
* Not run: walking past a camera by hand, other levels, Rust, GNU, Linux, and a comparison with retail at run time.

## A setting of uber objects

uberobjectbase 15 no longer stops the scripts of uber objects (game/script/game/NsUberObjectBase.cpp). Behavior follows the 32-bit DXHRDC.exe (0x841200, 0x78bbe0).

* It returns a byte at 0x58 of the data that the level has for the object. Only data of type 0x11 or 0x41B has it. On 64-bit the conversion of that data now copies the byte.
* Two shipped scripts call it. Both send a further event or call another of their functions only if it is false.
* In Sarif HQ object 5097 has it set and 501f does not, so both answers occur. Each of them stopped once per load before.

What the setting means is not known. uberobjectbase 16, which no surveyed script calls, is false without it and otherwise compares two numbers. Retail reads address 0x58 and crashes if an object has no such data. Here the answer is false.

Gaps: both scripts also call controller 3 and 5 for other events, which add and remove an action of the player. Actions do not exist here. The scripts stopped at such an event until 2027-01-01, and now pass over it. This is why the survey stayed at 4,507 of 5,356 functions.

tests/gamevalues.cpp covers the types, the values and missing data, tests/intro.cpp the conversion. Verified on 2026-12-30 with MSVC RelWithDebInfo and Rust off:

* `cmake --build <build-dir> --clean-first` and `ctest --test-dir <build-dir> -j 4 --output-on-failure` passed 37/37 x64 and 39/39 Win32. The 21 memory-related tests passed under AddressSanitizer on both widths.
* The hangar and Sarif HQ ran two cycles on both widths and exited with 0. The four messages about function 15 in Sarif HQ are gone and no new ones came. The pictures are as before. The menu runs passed on both widths.
* Not run: other levels, longer play, Rust, GNU, Linux, and a comparison with retail at run time.

## Dynamic arrays

Scripts can now use dynamic arrays (cdcScript/ScriptList.cpp). Behavior follows the 32-bit DXHRDC.exe. In the survey described below 4,507 of 5,356 functions now have everything they need, 11 more than before.

* Every member or local of this type has its own array, which starts empty. It is an object of the garbage collector, as in retail (0x5d99c0).
* The six built-in methods work: Size, Clear, Resize, Remove, Push and Pop. Scripts call them by number, not through a function in a script type. So do DREFD and DBOUNDS, which reach an element, and MOVED, which copies one array to another.
* An index outside gives zero, or is ignored by Remove and assignments. New elements are zero or have the default of their native type.
* Elements can be numbers, bools, strings, objects and native values that are implemented.

The 140 surveyed DRMs have three such members in two scripts. One, in the hangar, keeps a list of numbers and now runs to its end. The other needs the type soundspline and still stops.

Differences from retail: a script stops if it wants more than 1,048,576 elements or a negative size, which retail does not check. Pushing an element of the same array is safe here.

Gaps: arrays inside of others or as arguments of script functions, and maps with their methods Size, Clear, Find and Erase. The surveyed scripts have no such members or locals. Three native functions of scaleformmoviecontroller take an array, in the older ScriptDynArray layout, and no surveyed script passes one.

tests/scriptexec.cpp covers the methods, growing, all kinds of elements, garbage collection and errors. Verified on 2026-12-30 with MSVC RelWithDebInfo and Rust off:

* `cmake --build <build-dir> --clean-first` and `ctest --test-dir <build-dir> -j 4 --output-on-failure` passed 37/37 x64 and 39/39 Win32. The 21 memory-related tests passed under AddressSanitizer on both widths.
* The hangar and Sarif HQ ran two cycles on both widths and exited with 0. The menu runs passed on both widths. The hangar no longer reports a script that stops. Two missing systems are still skipped there: a briefing and a question for a pickup.
* The second frame of the hangar is 2dc53c3c87e44a09 or 0977328ec8c02400. Three runs of one x64 build gave both, so it is not a difference between widths. What it depends on is not known.
* Not run: other levels, longer play, Rust, GNU, Linux, and a comparison with retail at run time.

## Values that outlive their script

stickybool, stickyint and stickyfloat can now be set (game/script/game/NtSticky.cpp). Behavior follows the 32-bit DXHRDC.exe. The shipped scripts have 54 of them, all as members: 41 bools, 12 ints and one float. In the survey described below 4,496 of 5,356 functions now have everything they need, 26 more than before.

* A value is kept by its 16-bit name and by what its script belongs to: the id of the instance, the id of the level unit, or for other objects the name of the script type. The three types are kept apart. A value that was never set is zero.
* Values stay when a level is unloaded, so they are there again when it is loaded later. New Game in the menu clears them, as retail does at 0x632610.
* Retail finds the owner when the script object is made. Here the object gets its instance or unit after that, so the first use of the value finds it. A copy refers to the same value.
* Retail also calls virtual functions 16 to 18 of gamebase when a value is set. In gamebase they only return and no shipped script has its own, so this is left out.

Gaps: saved games keep these values in retail, but there are no saved games here. instanceref 8 to 16 and unitref 12 to 20, some of which use the values of another object, are missing. No shipped script calls them.

tests/gamevalues.cpp covers the owners, copies, unloaded scripts, missing owners and the reset. The part of tests/scriptexec.cpp that used these types now uses others. Verified on 2026-12-30 with MSVC RelWithDebInfo and Rust off:

* `cmake --build <build-dir> --clean-first` and `ctest --test-dir <build-dir> -j 4 --output-on-failure` passed 37/37 x64 and 39/39 Win32. The 21 memory-related tests passed under AddressSanitizer on both widths.
* The hangar and Sarif HQ ran two cycles on both widths, exited with 0 and drew the same frames as in the section below. The menu runs passed on both widths.
* The hangar no longer reports stickybool 0. Its script goes on to a briefing and to a question for a pickup in a second store, which are both skipped.
* Not run: other levels, longer play, Rust, GNU, Linux, and a comparison with retail at run time.

## The functions that stopped most scripts

A temporary survey went through every script function in the shipped DRMs and listed what each one needs. Before this, 2,442 of 5,356 had everything. Now 4,470 do (83 %). About 340 of the others only call methods of a scenario object, which is never there, so those calls are skipped. The survey reads code and runs none of it: it does not show that a script does what it does in retail.

These work, following the 32-bit DXHRDC.exe:

* smartscript 1, 2, 5, 16 and 19 (game/script/game/NtSmartScript.cpp): variables that scripts share, or values of their own. The current value is kept in the loaded resource, as in retail, so it is lost when that is unloaded. Only bool and int have values. Objects derived from `smartfunction` can be executed if they have no parameters and do not wait. Bool and int are 347 of the 357 shared variables that were counted. The others are reported once, read as false or zero and cannot change.
* instance 15 hides and shows an instance, also for collisions.
* actor 63, 64, 65 and 68 count, add and remove pickups of the player (PlayerPickups in game/DX3Player.h).
* objectivescriptablelocator 0, 2 and 3 show and hide the locators of objectives. Nothing draws them yet.
* The values of inventoryitem, action, aifaction, npcinteraction and objectivescriptablelocator, with their records.

These give the answer that retail gives when the thing is not there: actor 92 and 93 (in no action), briefing 4 and 5 (not playing), scenarioref 1 (no object). Scripts skip calls on a missing object, as in retail.

These do nothing, and the first call prints "Script: ... is not implemented and skipped" (cdcScript/Skipped.h): actor 25, 104 and 115 (26 draws the weapon since 2027-01-01, see [WEAPONS](WEAPONS.md)), actornpc 21 (8 and 11 give routes since 2027-01-01, see [MOVEMENT](MOVEMENT.md), 30 says a line since 2026-12-31, see [ANIMATION](ANIMATION.md)), briefing 2, trophy 0, globalparams 0 and light 1 (of lights that we do not draw). instanceref 3 prints it only if the instance is not in the level. Only functions without a result are skipped like this. The value types that belong to them, and conversation, inputmap, animgraphtransition and similar ones, exist but do not read their records.

Fixed in PackageBinaryLoader.cpp: scripts were sorted by depth only if more than two were loaded together. With exactly two, a script could be linked before its parent and miss its native type. In the two scenes this removed 167 "instance not registered" messages.

Gaps:

* The inventory has no grid, stack limits or weapon states. Other actors have none, and asking for one is reported and answered with false. That can differ from retail.
* game/Actor/InventoryPlayer.cpp is an unused port with errors: removeFromSlot does not free a slot when a whole stack goes and then calls itself forever, and removeFromGrid is not finished.
* Scripts now go on past skipped functions, so later parts can run although something before them did not happen.
* Still missing, by how many functions need them: instance 4 (27, animation graphs), instance 11 (19), augmentationupgrade 1 (14) and the methods of containers (13). The newest section adds the second and third.

tests/gamevalues.cpp covers shared variables, visibility and pickups, tests/natives.cpp locators and missing things, tests/script.cpp the records and the order of two scripts. That last test fails without the fix. Verified on 2026-12-30 with MSVC RelWithDebInfo and Rust off:

* `cmake --build <build-dir> --clean-first` and `ctest --test-dir <build-dir> -j 4 --output-on-failure` passed 37/37 x64 and 39/39 Win32. The 21 memory-related tests passed under AddressSanitizer on both widths.
* The hangar and Sarif HQ ran two cycles on both widths and exited with 0. The frames are as before, except the second one of the hangar on Win32: three pixels differ from x64 by one colour level. Later runs showed that x64 can draw either frame too, see the section on dynamic arrays.
* These runs called none of the skipped functions. Sarif HQ still reports uberobjectbase 15 and the hangar stickybool 0, and one script in each needs a value or container that is missing. So what is new shows mostly in the survey and the tests, not yet in these two levels.
* The menu runs (idle, New Game, Exit, back) passed on both widths.
* Not run: other levels, longer play, Rust, GNU, Linux, and a comparison with retail at run time.

## Scripts that start and wait

Level units and instances now start their scripts, and scripts can sleep, wait and run in parallel. Behavior follows the 32-bit DXHRDC.exe.

* A function with a call type runs as a ScriptSequence (cdcScript/ScriptExec.cpp). It keeps its arguments and locals while it waits, and waits until everything it started has ended. SLEEP, WAIT, START, SSEQ1 to 5 and U, and PSEQ1 to 5 and U work. WAIT carries time that was too long over to the next wait.
* CALL starts an event on its own, so the caller neither waits for it nor stops with it.
* ScriptObject::Start runs the function of the current state. ScriptObject::Stop ends every sequence that runs on the object, also those that others started there, and allows no new ones until the next Start. Nothing resumes into scripts that were unloaded.
* spinnycube.cpp calls ScriptManager::Process each frame with the measured time, before the uber objects.
* An instance uses the script type of its intro, else of its objects, else the default. A unit uses its own or the default. The defaults are at 0xBC (instance) and 0xC0 (unit) in the data of "generalbank", see getDefaultScripts in game/GlobalData.cpp.
* Instances start when they are created, and the unit after all of them. On removal both stop.
* ScriptConvert.cpp now converts the state functions. It had dropped them.

Gaps:

* Native sequences (sound 27 uses, instanceref 14, cinematic 10, playerref 1 in the shipped types that were counted) stop the script with an error. So do STATE, TSSTART, TPSTART, TEND and NEW. No counted type uses the first four.
* Retail sends an instance messages before its script starts and when it stops, runs destructors in scripts, and pauses scripts in one game state. All of this is missing.
* An error in a sequence also stops the sequences that wait for it. Limits that retail does not have: 200 calls or sequences inside each other and 5,000 sequences at a time.
* Instances are still introduced after STREAM_FinishLoad, so the unit script starts there too.

tests/scriptexec.cpp covers timing, order, events, garbage collection, stopping and failures, tests/script.cpp the converted state functions, tests/level.cpp units and tests/globals.cpp the defaults. Verified on 2026-12-29 with MSVC RelWithDebInfo and Rust off:

* `cmake --build <build-dir> --clean-first` and `ctest --test-dir <build-dir> -j 4 --output-on-failure` passed 27/27 x64 and 29/29 Win32. After a last change to stream.cpp and tests/level.cpp both were built again without cleaning, with the same result. The ten memory-related tests passed under AddressSanitizer on both widths after clean builds.
* The hangar and Sarif HQ ran two cycles on both widths, exited with 0 and drew the same frames as before.
* A temporary counter on x64 showed what starts there. In Sarif HQ 2,235 scripts start per load, 482 of them of the default type. 34 have a state function and 24 of these wait. The unit scripts of both levels have no state function. After one processed frame nothing waits anymore. Each load of Sarif HQ reports 31 calls of missing native functions: instance 17 (17 times), modelmarker 1 (8) and playerref 4 (6). The hangar reports 7: instance 17 (4) and 9 (1) and actorsensor 0 (2). So these states run, but not yet to a visible result.
* The temporary script program, under AddressSanitizer, now runs sequences over up to 200 frames. In 140 DRMs 140 of 31,823 called sequences and 752 states waited, all ended, and both widths printed the same. 40,462 functions ran to the end or to their first wait and 19,234 stopped. These numbers cannot be compared with those below, where sequences ran as plain functions.
* Not run: long waits in a level (the scene runs draw only a few frames), startup without a scene, the interactive menu, Rust, GNU, Linux, and a comparison with retail at run time.

These three functions, the native sequences of sound, cinematic and playerref, and use by the player came later, see GAMEPLAY.md.

## Native functions, first batch

Scripts can now call the native functions whose engine side already exists. Behavior follows the 32-bit DXHRDC.exe.

* corebase 0 to 9, 13, 15 to 17, 19 and 20, and gamebase 2, 7 to 10, 23 to 25, 28 and 29 (cdcScript/NativeFunctions.cpp): empty debug output, random numbers, small math and the 256 sound variables. These two types still create no objects, because Instance::ScriptAndUberInitCommon writes to whatever object it gets.
* playerref 0, 2 and 3, objective 2 to 13 and mission 2 to 6 and 8 to 12 (game/script/game/NativeMethods.cpp). They use ObjectiveManager of the current player.
* stickybool, stickyint and stickyfloat can be stored and read. Setting one came later, see above.
* Every other native function still stops the script with an error.

Differences from retail and gaps:

* Random numbers come from another generator. An index outside the sound variables is reported, where retail reads or writes past the table. No sound reads the variables yet.
* Objectives and missions are looked up by id each time instead of caching a pointer. One whose data is not loaded counts as not assigned, and changing it is reported and does nothing.
* Changing an objective still gives no experience or money, sends no messages and does not save. These were TODOs in ObjectiveManager.cpp before.

Fixed in ObjectiveManager.cpp: cancelling a mission walked its objective list while each cancelled objective was moved in it, a use after free that AddressSanitizer found with the new test. A mission without data no longer crashes when it changes state.

tests/natives.cpp runs the player methods on the engine's ObjectiveManager, and tests/scriptexec.cpp covers the rest. Verified on 2026-12-29 with MSVC RelWithDebInfo and Rust off:

* CTest passed 26/26 x64 and 28/28 Win32. The nine memory-related tests passed under AddressSanitizer on both widths.
* The hangar and Sarif HQ ran two cycles on both widths, exited with 0 and drew the same frames as before. Levels do not start their scripts yet, so this only shows that nothing else broke.
* The temporary program described below, now with these functions and objective data, called the same 59,696 shipped functions under AddressSanitizer. 27,256 ran to the end instead of 23,776, and both widths printed the same, including errors and mission states. This does not show that results match retail.
* Not run: startup without a scene, the interactive menu, Rust, GNU, Linux, and a comparison with retail at run time.

Next: 15,600 of the remaining 32,440 stops need a native function. uberobjectbase 1 and 0 cause 5,440 of them. They send events to an uber object and ask for the states of its sections, see GAMEPLAY.md. actor 8 and 9, smartscript, briefing and scenarioref also need systems that do not exist here. Starting scripts, sleeping and waiting come after that.

## Native values in scripts

Scripts can now hold and copy values of native types and call their methods (CALLU, MOVEU, MOVEAU). cdcScript/NativeValues.cpp has a table of 26 plain types with their layouts, defaults and initial records, taken from the 32-bit DXHRDC.exe. ScriptConvert.cpp uses the same table for the records on x64.

* Types: symbol, vector, rotation, instanceref, unitref, scenarioref, objectref, damagetype, soundendtype, aistate, tvshow, trophy, hudgroup, pickup, accesscode, goal, barkevent, lookat, objective, mission, briefing, uberobjectevent, uberobjectquery, uberobjectsectionid, uberobjectcommand and waypointnode.
* Methods: comparisons of symbol, instanceref, unitref, scenarioref, objectref, damagetype, soundendtype, aistate, pickup, goal, uberobjectevent and waypointnode, validity of a goal, and the numbers in uberobjectevent and waypointnode. Every other method stops the script with "this native function is not implemented yet".
* instanceref method 7 and unitref method 10 return the script object of an instance or level unit. They are in _NativeScripts.cpp. stream.cpp now creates the script object of a unit from UnitData::m_scriptTypeID after loading, and drops it when the unit is removed.
* A new type derives from NativeScriptType, sets `size` and implements InitValue, CopyValue, DestroyValue and AttachValue. On x64 its initial record also needs a conversion in ScriptConvert.cpp. Values that refer to collected objects need marking, which does not exist yet.
* Copying an objective, mission or briefing does nothing, because the retail copy function is empty.

tests/scriptexec.cpp covers defaults, records, copies, arrays, arguments, null values, events and failures. tests/level.cpp covers the script object of a unit. Verified on 2026-12-29 with MSVC RelWithDebInfo and Rust off:

* CTest passed 25/25 x64 and 27/27 Win32 after clean builds. The range, collector, script, animation, sound, level and intro tests passed under AddressSanitizer on both widths, 8/8 each.
* The hangar and Sarif HQ ran two cycles on both widths, exited with 0 and drew the same frames as before. Both units got their script object in each cycle.
* The temporary program described below called the same 59,696 shipped functions under AddressSanitizer. 23,776 ran to the end instead of 14,486, and both widths printed the same. References found nothing there, because it loads no instances or units. This does not show that results match retail.
* Not run: startup without a scene, the interactive menu, Rust, GNU, Linux, and a comparison with retail at run time.

## Script interpreter, first part

ScriptObject::CallFunction now runs bytecode (cdcScript/ScriptExec.cpp), and objects have storage for their members with initial values (cdcScript/ScriptStorage.cpp). Behavior follows the interpreter in the 32-bit DXHRDC.exe.

* Works: constants, locals, members, fixed arrays of plain types, assignments, arithmetic, comparisons, conversions, jumps, type checks, all five direct calls to native and script functions, and returns. Strings are copies owned by their slot. The collector follows object members, and arguments and locals of running scripts.
* Not supported: native value types without an implementation, see above, dynamic arrays (they came later, see above), maps, structs, creating objects (NEW), sequences (START, SSEQ*, PSEQ*, SLEEP, WAIT, and functions whose callType is not 0) and changing state. Such a script stops with an error on stderr that names the script, function and instruction, together with the scripts that called it. CallFunction then returns false. What the script did before stays done.
* Members of unsupported types stay zero, reported once for each script type. Native functions without an implementation also stop the caller.
* Limits that retail does not have: 10 million instructions for one call from the engine and 200 calls inside each other.
* Script offsets are for 4-byte pointers. x64 doubles every offset, stride and size, so each slot can hold a pointer. Native functions that get an address of script data have to use slotScale from ScriptStorage.h.
* ScriptConvert.cpp now converts the parent tables that CALL2, SSEQ2 and PSEQ2 refer to. Before, these operands pointed into the serialized data on x64. The test fixture had assumed a script type there.

tests/scriptexec.cpp covers this with synthetic bytecode, including failures, collection during a call and freeing everything. Verified on 2026-12-29 with MSVC RelWithDebInfo and Rust off:

* CTest passed 25/25 x64 and 27/27 Win32. The script, collector, animation, sound, level and intro tests passed under AddressSanitizer on both widths.
* The hangar and Sarif HQ ran two cycles on both widths with unchanged checksums. These scenes hardly run any scripts, so this only shows that nothing else broke.
* A temporary program, not in the repo, loaded 140 shipped DRMs under AddressSanitizer and called every script function with zeroed arguments and without native functions, 59,696 calls. 14,486 ran to the end and 45,210 stopped at something listed above. None failed a stack, bounds or operand check, and both widths printed the same. This does not show that results match retail.
* Not run: startup without a scene, the interactive menu, Rust, GNU, Linux, and a comparison with retail at run time.

Of 5,625 shipped functions with bytecode, 4,565 use CALLU and only 80 use SLEEP or WAIT.

The interpreter in the 32-bit DXHRDC.exe dispatches at 0x5dde68 through a table of 133 entries at 0x5df420. This is the reference for opcode behavior. The rrika/dxhr repo (baf5e73) helps with operands, stack effects and the built-in array and map calls in tools/decompiler.py, but leaves opcodes unknown. It has no license file, so use it as a reference and do not copy its code.

## Sequencer graphs (2026-12-31)

Graphs say what happens in a level one after the other and what each step waits for. `cdcResource/SequencerData.cpp` reads them on both widths, `game/Sequencer.cpp` runs them without knowing the game, and `game/SequencerUpdate.cpp` connects them to it. Traced from the PC executable, addresses are in the code.

* A level lists its own graphs at +0x154 of the block at unit data +0x144, each with an optional game variable that has to be true or false. Scripts start others: `sequencergraph` 0 to 6 are equal, start, stop, send a symbol, is playing, pause and resume.
* Works: entries that switch each other on and off, timers, symbols, variables that are bools or ints, uber object reactions and commands, barks and talking to people, level loaded and unloaded, starting and stopping other graphs, the graph's own script, and showing, hiding and removing instances.
* Conversations (0) came later, see above.
* Condition 10 is a reaction of an uber object, by its number in the list at +0x24 of the object. Retail tells the script first and then the graphs (0x704DF0), and only for objects whose script handles reactions. Until 2026-12-31 the graphs got the outputs (0x711AC0) instead, which retail sends only to linked objects. So Adam did not say "Patient X?" when the e-book of the first level is opened for the first time (graph `0x7cee`, reaction 0 of `0x5021`, conversation `0x7cc8`), and the first reading of the newspaper started nothing (reaction 1 of `0x5020`). Checked with synthetic tests (`uber`, `sequencer`): CTest 48/48 x64 and 50/50 Win32, AddressSanitizer 44/44 and 46/46. Not checked in the game.
* Routes of people (4) came on 2027-01-01, see [MOVEMENT](MOVEMENT.md). Until then this page called them animations, which was wrong.
* Reported once by kind and skipped: messages and the objective on the screen (5, 6, 11), loading units (7), what people do (8, 9), 16, float variables, and parts of 20, 22 and 24, see below.
* Videos (18) cannot be shown. The log names each one, and its start and end are sent anyway, so that the level goes on. This differs from retail.
* Assumptions: an interrupted bark does not end, a disabled entry for talking to a person still counts as an answer, and a video that is awaited by id has that id (retail compares names).

In `det_sarifhq_rail_tutorial` all eight graphs of the level start, and all 240 of the 467 known graphs that are loaded there are read, with the same checksum of their contents on x64 and Win32. The opening graph `0x7ce6` starts at spawn point `0x5071`, calls its script and comes to video `0x7cf7` and finishes. No mission starts.

### The player, the HUD and the way to another level

`game/GameState.cpp` keeps what graphs and scripts ask of the whole game, and `spinnycube.cpp` does it. All of it ends when the level is left. Earlier versions of this page called action 20 where people look and 22 what the player can do. That was a guess and wrong.

* Action 24 (0x6DA3F0), what the screen and the sound are told: 0 fades the picture, 2 shows or hides the HUD, 4 mutes all sound except that of videos. The rest is reported: 1 (closes something the player has open) and 3 (a message).
* The HUD counts how often it was hidden, as in retail. `gamebase` 34 shows and 35 hides it. Here it is the reticle and the text of the use key.
* Action 22 (0x6DA9F0), commands for the player: 0 moves them to where an instance was placed, 3 gives or takes the input, like `actorplayer` 37 and 38. 4, whether they are visible, changes nothing because they are not drawn. The rest is reported: 2 (cannot be hurt), 8 and 11 (end effects and actions) and others.
* Action 20 (0x6DA860), orders to a person: 1 removes them. Retail also removes what is attached to them, and for good. 0 turns them to somebody ([MOVEMENT](MOVEMENT.md)). The rest is reported: 2 (a symbol for their health) and 3 (a way to walk).
* `gamebase` 44, 45 and 46 load another level by its number in the list of units, 45 and 46 at a spawn point with an id. It happens at the start of the next frame. Objectives, equipment and sticky values stay. An unknown level is reported and the player stays. The bool for a clean start is ignored, and a chapter is reported.
* `globalsref` 0 is an object of the script that `generalbank` names at 0xC4. Retail creates it with the level, here it is created when it is first asked for.
* The exit of `det_sarifhq_rail_tutorial` is step 3 of graph `0x7ce7`. It calls function 0xd77 of script `0x5d6`, which goes to unit 14, `det_sarif_industries`, spawn point `0x41b`. That spawn point is in the level. What the function calls before that exists or is reported and skipped: the health, energy, ammunition and input maps of the player.
* Fades to black and back: action 24 with 0, and `globaleffect` 0 to 5 (is none running, black or clear in seconds, either way, black or clear in frames of 1/30 s). Retail has 12 slots for such layers over the picture (0x59EB10), and all of these use slot 10. `globaleffect` 3 can name another slot, which is reported. A fade goes on from what is seen, stands still while the game is paused, and is gone in the next level. 29 fades in 8 kinds are in the 467 known graphs.
* The black layer is drawn over the scene and behind subtitles, menus and videos, and the HUD is not drawn during it. Retail's quad has an alpha of at most 128 (0x59EEDF), which is taken as opaque, because slot 7 turns 128 into 1.0; this was not compared with a picture of retail. Conversations also fade in retail when they start, end and change their view (0x6C1730 and others). That is missing, like their cameras.

None of this has been tried in the running game. Tests: `commands` in `sequencer`, and more in `natives`, `values`, `level` and `globals`. CTest: 43/43 x64 and 45/45 Win32 (MSVC 19.44, RelWithDebInfo, Ninja, Rust off). AddressSanitizer: 40/40 and 42/42.

### Cinematics

A graph names a cinematic by its index in the list of a level (`UnitData` 0x6C and 0x78) and the id of that level. The file is `art\cinematics\cinstream\<name>.mul`: sound, and cinematic segments. The first segment has the magic number `CINE`, version 13, the number of frames, and who takes part. The first frame follows in the same segment, and each other segment has one: its number from 0, compressed channels, and a text that retail reads but does not show. The last one has the number -1. All 61 installed files are like that.

`game/Cinematic.cpp` runs the time, at 30 frames per second, and tells graphs about it: started, each frame, ended, skipped (ended follows), and loaded, which graphs ask for. A stop also sends ended. At most eight are loaded, as in retail. Scripts use the same ones, with the waits for the start, a time, a time before the end, and the end.

`game/CinematicStream.cpp` reads the frames in parts of 256 KB. A channel is a number per frame, with a count of frames in which it always or never changes. The description gives channels to anchors (9: scale, Euler angles, position), people and objects (3, and 14 for each bone, and more for faces), cameras (16 or more) and events.

* Camera: the first one whose channel 10 has bit 2, or else the first. It is blended between two frames, unless bit 0 of the next one says that it jumps. It looks along its negative z axis with y up. Channel 9 is the horizontal field of view in radians, for at most 16:9.
* Place: everything moves with an anchor, an object of the level. The root of `<name>.drm` has the list of ids that the description refers to. Without a loaded anchor the coordinates of the file are used. In the opening level both differ by less than one unit.
* `spinnycube.cpp` draws and hears from this camera. Until it ends the player can't walk, look or use anything. In retail the graphs decide that, and retail can also move the player to where the cinematic leaves them; here only a teleport among the calls below does.
* People and objects: the root of the resource also has the ids of the bones of each actor. A segment of the model gets the channels of the bone with its id (scale, Euler angles, position, and flags in channel 9), relative to its parent segment. Flag 1 leaves out the scale of the parent, flag 2 makes it relative to the first segment. The matrix in the description leads from the bone to the model at rest. Its inverse (0x4D2030) is applied last and not inherited. Before 2026-12-31 it was applied without that, which twisted arms, hands and the feet of women. With it the joints of seven people of the intro are where their models have them, in the four frames that were compared offline, except for hips that the file moves itself; before, joints of the hands were off by up to 134 units. None of the 11385 matrices in the 61 files is scaled. Tests after this: CTest 45/45 x64 and 47/47 Win32, AddressSanitizer 42/42 and 44/44. It was not looked at in the game. Not done: retail leaves the matrix out for two segments of people (0x1C4 and 0x1CC of their data, 0x47E195). A segment that the file does not have follows its parent, like the virtual ones of retail. Channel 2 of an actor is 0 while it is not shown.
* Who: the instance with the id, or a section of it if it is an uber object. One that is not in the level yet is added, and removed after the end unless bit 0 of byte 0x41 of its intro is set. Intros with 0x22 in that byte no longer come with their level, as in retail; a cinematic or command 1 for an instance adds them. In the opening level this is a second Megan Reed.
* After the end, or a skip, everybody goes back to where they were. After command 2 or script function 8 they stay instead, and after a skip they go to the place that the file has for them. After a stop, command 5 or script function 9 they stay where they are.
* `G2Instance_RebuildTransforms` asks `g_poseInstance` before the animation of an instance.
* Sound: `cdcSound/CinematicSound.cpp` plays the sound segments, one or two channels, from the left and right and not from a place in the level. In retail its position is the time of the cinematic, and the clock goes on when it ends first (seven files have 1/30 s of it). Here small differences are made up for slowly, because the position moves in steps of 10 ms. If the picture ends first the sound goes on to its end, unless the cinematic was stopped or skipped or the level is gone. It stands still while the game is paused.
* Voices: the stream has only music and noises. Everything else that sounds is in a list of cues, a DTP section whose id is the first word of the root of `<name>.drm`. From 0x10 on it has rows of `kind, frame` (16 bits each), the id of an instance, a bone, and as many words as the upper four bits of the kind say, until the kind 0xFFFF. The lower two bits of the kind are 0 for a sound, whose last word points to its sound node; bit 2 turns the row off, and bits 10 and 11 are a variant that retail plays in other cases (0x604D70). `cdcSound/CinematicCues.cpp` reads the sounds, `game/CinematicUpdate.cpp` starts them when the picture reaches their frame. A voice comes from the head of the person, moves their face like a bark, and shows its subtitle. A sound without a place, such as the lines of the player and over the radio, comes from nowhere. A stop or skip ends them, after the natural end voices finish, and they stand still during a pause.
* Calls: a cue whose lower two bits are 1 is an effect, with its type in the first word after the bone and a pointer in the next. Type 0x48 (0x773D20) runs a "smartfunction": a value that names a resource with another value, down to a native script, with arguments and the object it is for on the way. `smartfunction_callfunction` calls the function with a symbol in the script of that object. The walk of the intro uses this in frame 0 for its first lab door, `0x5174`, which is locked from its first update on (event 11); its function 0x1a6 sends event 12, which opens it in spite of that. The ride in the elevator does the same with `0x509b`, the atrium door, in frame 2600. Until 2027-01-01 these calls were skipped, so the first door stayed shut once doors got their events at the start. A skip makes the calls that are left at once, and so does a resource that comes late; what retail does then was not checked. `smartfunction_actor_movement_teleport` (0x77CCD0) puts the player somewhere else. The position and the rotation are calls too. Two are known: the walk of the intro uses the place and angle of door `0x5174` in frame 0, and the ride in the elevator, in frame 3000, the floor below the camera, at most 948.15 units down, and its direction. Half a turn is added to the angle, and once more for people, whose angle retail gives turned by that (0x7C2990). That the result is the angle of the player's body was concluded from this, not read in what receives it. The game only moves the player to these two kinds of places; others are reported. The position is that of the feet, and a body that does not fit is pushed out by our own walking code. A skip still makes the teleport, with the camera of its own frame. Reading it is tested in `sound_layout` and the request in `gamevalues`; the choice of the place, the search for the floor and the angle are only compiled, and none of it was tried in the game. The other types are skipped; in 13 cinematics that were read there are 0x32 (86 times), 0x4B (23), 0x17 (18), 0x5A (4) and 0x50 (3), next to 6 calls. Tests: `sound_layout` for reading them; making the call is only compiled. CTest: 48/48 x64 and 50/50 Win32, AddressSanitizer 44/44 and 46/46 (MSVC 19.44, RelWithDebInfo, Ninja, Rust off).
* Angles of a level, and those of the places after the end, turn in the order of `Matrix::Build_XYZOrder`. The channels use the other order (0x4CE6A0). The scale of an anchor is ignored; one file has one.
* Not done: jumps that retail finds by their size, the limits of its camera, focus (channel 17), and the other channels of the camera.

Differences from retail and gaps:

* Faces: the files move the head, eyes and lids of people who speak, as ordinary bones. Lips, cheeks and the jaw come from the voice, which replaces them in the finished pose (0x45EC30). Which bones these are is bone set 23 of the object, or 20. Not from retail: people without a set use the bones that set 20 has for nearly everybody, and people without an animation component speak too. Nearly everybody in the intro is like that; retail, as far as it was read, moves only faces of people with one. The blend and morph channels are empty in all installed files. Rows of the cue list that are neither sounds nor calls are skipped and counted on the console. If several voices overlap, only one text is shown ([UI_PROGRESS](UI_PROGRESS.md#subtitles-in-the-games-own-movie-2026-12-31)). If the .drm comes later than the picture, cues older than half a second are left out. If a file animates the player as an actor, that is reported and skipped. The last four channels of a bone, which retail gives to a component of characters, are ignored. The player can walk around during a cinematic without a camera.
* The sound uses the volume of effects. Retail takes its group from the global sound data, and a sound node of a level can take over its volume and place; both are missing.
* The whole sound is decoded when a cinematic is loaded, 0.1 s for the longest on one PC, plus the time to read the file. Retail streams it.
* Space (the key for jumping) skips the cinematic that has the camera. In retail this is in a menu, and a list of the level says for which ones: 12 bytes each at 0x15C and 0x160 of its post-processing, with the index, a kind of menu, and a byte for `setAllowSkipping`, which starts as 1. In `det_sarifhq_rail_tutorial` it forbids cinematics 0 (the walk of the intro), 9, 10 and 11, but not 8 (the elevator). Here the list is not used. Instead a skip is refused, with a line on the console, while a graph waits for a later frame of the cinematic and for neither its end nor a skip, because it would wait for ever; 22 such steps were found in the known graphs. Graph `0x7cec` has steps for a skip of the walk, so that one works too. "Ended" follows one update after "skipped", because step 14 of that graph waits for both. Not tried in the game.
* Command 6 does nothing. What it changes in retail is not known.
* The outer door of the elevator (`0x507a`) gets event 2 from the level at its first update, which opens it ([GAMEPLAY](GAMEPLAY.md)). Whether something else moves it near the end of cinematic 0 is not known. Graph `0x7cec` sends event 3 to its button `0x5074` at frame 4370, but neither script of the two names the other.
* Files are read at once, so one is ready as soon as it is loaded.
* After a long update the last frame still comes before the end, so no graph misses a frame it waits for.

Tests: `cinematic` (time, events, frames, camera, place, people, following the sound, malformed files), `audio_checks` (holding voices), and more in `sequencer`, `level` and `values`. CTest: 43/43 x64 and 45/45 Win32 (MSVC 19.44, RelWithDebInfo, Ninja, Rust off). AddressSanitizer: 40/40 and 42/42. In an offline check of 467 retail graphs every cinematic is in its table, and the eight frames that the opening level waits for are all reached. The reader decodes all 61 installed files to their end, 30 of them with a camera, and agrees with a separate decoder in Python on the first camera frame of the three opening cinematics that have one. The camera looks at the people there. The files also have the place of each actor after the end, and the pose of the last frame agrees with it for all 231 actors of 73 files (the 61 and copies of 12 of them). The sound of all 73 files decodes to the length in its header, and an AddressSanitizer build of `CinematicSound` plays, holds and frees each without output. Nobody has listened to it. All 55 people and objects of the opening cinematics are in the level. In the three that were compared, most distances between posed bones agree with the models. The game itself was not run, so the loading of the lists, finding and moving the instances, and the drawing were only compiled.

Voices (`sound_checks`: order, frames, kinds, sizes, malformed lists): CTest 45/45 x64 and 47/47 Win32, AddressSanitizer 42/42 and 44/44, same compiler and flags. An offline check reads the cue lists of all 61 installed files with the same result on both widths: 636 sounds, 110 of them voices with a text, in 9 files. The intro has 44 and the elevator scene 39. In a run by hand before this change the cinematics opened and played, without voices. The game was not run with the change, so playing the cues, the subtitles and the faces were only compiled.

Tests: `sequencer` (reader, malformed data and runner), and more in `level`, `natives` and `values`. CTest: 40/40 x64 and 42/42 Win32. AddressSanitizer: 37/37 and 39/39. `tools/level_runs.py`, one cycle: 82 of 94 on both widths, the other 12 have an empty picture as before. The graph steps of the New Game trace, standing and walking, are the same on both widths. Not run after this change: two load cycles, the menu modes, and a comparison with retail.
