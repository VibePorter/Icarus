# Next steps

State of 2026-12-30. What works and what is missing is in [docs/STATUS.md](docs/STATUS.md), the longer plans in [docs/ROADMAP.md](docs/ROADMAP.md). Keep this file to less than a page: replace lines instead of adding a log.

In short: from the retail main menu, New Game loads a level to walk through. Win32 and x64 pass all tests.

## Open problems

* Menu options have no effect and are not saved. Load, Tutorials, Credits and key bindings open nothing. Nobody has listened to the menu sounds yet.
* Walking was tried by hand and found good, but only the hangar and Sarif HQ were ever loaded for it.
* Doors 5076 to 5078 go to state 7 when used and never move. Whether retail opens them is unknown.
* Automatic scene runs do not draw static scenery, so they would miss errors there ([SCENE_RUNS](docs/SCENE_RUNS.md)). An option to show it would help.
* Not run lately: Rust, GNU, Linux, and any comparison with retail at run time.

## Next for gameplay

1. The native functions that stop most scripts: actor 9, smartscript 2 and 16, instanceref 3 and briefing 2.
2. Animation graphs, then animations of the player.
3. Process functions of more object families. Only uber objects have one. Moving objects do not collide yet.

## Next for the UI

1. Make the options work: field of view, volumes, mouse and subtitles first, then save them.
2. Other movies: the HUD and the pause menu. `tools/movie_census.py` lists what they need.
3. Blend modes, strokes and smooth edges.
