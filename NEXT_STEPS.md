# Next steps

State of 2026-12-30. What works and what is missing is in [docs/STATUS.md](docs/STATUS.md), the longer plans in [docs/ROADMAP.md](docs/ROADMAP.md). Keep this file to less than a page: replace lines instead of adding a log.

In short: from the retail main menu, New Game loads a level to walk through. Win32 and x64 pass all tests.

## Open problems

* FOV, mouse, volumes and subtitles now apply and persist. Brightness/contrast and unsupported gameplay options still lack consumers. Load, Tutorials, Credits and key bindings open nothing. Nobody has listened to the menu sounds yet.
* Walking was tried by hand and found good, but only the hangar and Sarif HQ were ever loaded for it.
* Doors 5076 to 5078 go to state 7 when used and never move. Whether retail opens them is unknown.
* Scripts now get further, and sensors in Sarif HQ notice the player, but nobody has looked at what this changes in a level. The player starts without equipment.
* Levels loaded with `--scene` are filled by the chapter chooser of the developers (Detroit only so far). New Game has no story behind it: only the scripts of the level itself start scenarios ([SCRIPTS](docs/SCRIPTS.md)).
* The second hangar picture and the second Sarif HQ picture (x64) sometimes come out differently. What it depends on is unknown.
* Automatic scene runs do not draw static scenery, so they would miss errors there ([SCENE_RUNS](docs/SCENE_RUNS.md)). An option to show it would help.
* Not run lately: Rust, GNU, Linux, and any comparison with retail at run time.

## Next for gameplay

1. More native functions: instance 4 and 11, augmentationupgrade 1, and the actions of the player (controller 3 and 5), which scripts of uber objects use. The list is in [SCRIPTS](docs/SCRIPTS.md).
2. Animation graphs: NPCs stand and breathe. Next head turning towards the player, faces, blending and the player's body ([ANIMATION](docs/ANIMATION.md)).
3. Process functions of more object families. Only uber objects have one. Moving objects do not collide yet.

## Next for the UI

1. Extend option consumers (brightness/contrast and remaining gameplay settings); finish audio category metadata. The objectives journal is a debug view. Replace it with the game's missions screen (movie 87479), see the end of [UI_PROGRESS](docs/UI_PROGRESS.md).
2. Complete shared HUD composition and the shared settings popup movie. Pause confirmations, quit/return-to-title and Use prompts now work; target names, gameplay values and radar remain unbound ([UI_PROGRESS](docs/UI_PROGRESS.md)).
3. Blend modes, strokes and smooth edges.
