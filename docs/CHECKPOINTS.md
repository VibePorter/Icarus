# Checkpoints

When the player dies, the game goes back to the last checkpoint (`game/Checkpoint.cpp`). A checkpoint is a copy in memory. Nothing is written to a file yet, so there is no Continue in the menu, and it is gone when the program or the game ends.

## When one is taken

* Each level begins with one that starts it over, with the player, objectives and values as they were on the way in.
* Scripts ask with `gamebase` 31 and 32 (0x78A690, 0x78A6A0), and trigger volumes with function 16 of their script (0x78B590). In the data these are autosaves. `gamebase` 32 was called a setting of the loading screen here before, which was wrong.
* An objective that is completed or fails asks if its data says so (0x6D7D28).

It is taken once nothing is in the way: the player lives and stands on the ground, and no video, cinematic, briefing or conversation plays. Nor may the picture fade, the player be held, or a graph wait for the end of a line that somebody says. Two are at least two seconds apart. The console says `Checkpoint: taken at ...`. Retail waits for videos and cinematics as well (0x73C590), but not for all of the others: they are here because their state cannot be brought back.

## What comes back

* **Player:** place, direction, crouching, health, items, augmentations and upgrades
* **Objectives** and missions with their locators, sticky values, and the variables of the game. Variables get their value when they are used first, so that scripts and graphs see it while the level loads.
* **Sequencer graphs** go on at their steps without doing the actions again. Their time, entries and cooldowns are kept.
* **Instances that the level places:** which exist, whether they are shown, and where they are. People keep their health; who was dead or unconscious falls over again.
* **Uber objects** such as doors: states, flags and transitions under way. The last animation is played again behind the black picture, and scripts are not told.
* **Lights:** which of their animations run, and since when. Retail keeps only whether they run and whether the light is dark (0x6ED590).
* **Scenarios** that are active, what scripts have set for trigger volumes, and how often the HUD is hidden

## What does not

* Members and states of scripts, and what they wait for, unless they are sticky. A script can so do again what it did before, for example when the player stands in its trigger volume.
* Music, sounds, where people were walking to, their animation, and what was remembered about conversations and briefings
* Instances that no level places, and changes of the picture of a door that a state before the current one made
* The state of levels that were left
* The save for a New Game+ (`gamebase` 33, reported). Retail also removes some trigger volumes after their save.

## Tests

`sequencer` (going on in the middle of a step, time, scripts, cooldowns, cinematics that have to be loaded again, other or missing data), `uber_objects` (states without reactions, transitions under way, removed sections), `game_values` (variables, sticky values, trigger volumes, requests) and `native_methods` (objectives, requests).

CTest: 46/46 x64 and 48/48 Win32 (MSVC 19.44, RelWithDebInfo, Ninja, Rust off). AddressSanitizer: 42/42 and 44/44. Not run: the game itself. The part that collects and restores instances, scenarios and the player (`game/Checkpoint.cpp`) and the main loop were only compiled. Rust, GNU and Linux were not tried.
