# Next steps

State of 2026-12-31. What works and what is missing is in [docs/STATUS.md](docs/STATUS.md), the longer plans in [docs/ROADMAP.md](docs/ROADMAP.md). Keep this file to less than a page: replace lines instead of adding a log.

In short: from the retail main menu, New Game loads a level to walk through. Win32 and x64 pass all tests.

## Open problems

* FOV, mouse, volumes, subtitles and DX11 brightness/contrast now apply and persist. The title menu starts its authored background stream, but its envelope shaping and audible retail mix remain unchecked ([AUDIO](docs/AUDIO.md)). The brightness/contrast curve needs a retail comparison. Unsupported gameplay options still lack consumers. Load, Tutorials, Credits and key bindings open nothing. Nobody has listened to the other menu sounds yet.
* Subtitles use the game's own movie, checked without the engine only. The fonts are always those of English, so letters such as `ę` and `ś` show as boxes in Polish ([UI_PROGRESS](docs/UI_PROGRESS.md)).
* U opens the authored missions movie with live assigned data. Up and Down go through the missions and the details follow, checked in the movie player without the engine. Live updates while open, the tab of finished missions and manual input checks remain. A debug journal is used if the movie fails to load.
* Walking was tried by hand and found good, but only the hangar and Sarif HQ were ever loaded for it.
* People now block the player, which a walk into everyone in Sarif HQ confirmed. Convex hulls and moving platforms only passed synthetic tests, and nobody has tried any of it by hand ([PLAYER](docs/PLAYER.md)).
* Doors 5076 to 5078 go to state 7 when used and never move. Whether retail opens them is unknown.
* Scripts now get further, and sensors in Sarif HQ notice the player, but nobody has looked at what this changes in a level. The player now has the equipment of the spawn point, of which only the pistol and the combat rifle have an effect.
* Tutorials of the opening level (a prompt, then Tab) were not tried in the game: picture, sound, keys and that the game goes on afterwards. The opening video should have its English voices now ([UI_PROGRESS](docs/UI_PROGRESS.md), [VIDEO](docs/VIDEO.md)).
* New Game enters `det_sarifhq_rail_tutorial`; a 20-second trace enters two spawn volumes and finds no assigned mission, objective or active scenario. The opening video of the sequencer plays to its natural end in an accelerated check without a sound device; its embedded subtitles are not shown and nobody has listened to it. Cinematics have a camera, people, objects and sound, and play in the game. In a run by hand they had no voices or subtitles; both are written now, with moving faces, but were not tried again. The exit to the next level exists, also untested in the game. All briefings there are commentary, so they do not start the mission. The first intended objective and normal route remain unverified. Reproduce with `ICARUS_MENU_SMOKE=first-level` ([SCRIPTS](docs/SCRIPTS.md), [VIDEO](docs/VIDEO.md)).
* The second Sarif HQ picture sometimes comes out differently, on both widths. The second hangar picture also did, but not in 16 runs on 2026-12-30. What it depends on is unknown.
* Briefings and commentary play (F, with the option on), but nobody has listened to them. "SmartScript" and "Choice" steps (arrow keys and Enter) only passed synthetic tests, and one choice of 21, in `0x2064`, still ends its briefing; the radio message `0x2EE`, which used to stop at one after five of eight lines, was not played again ([SCRIPTS](docs/SCRIPTS.md)).
* All levels load and draw, but effects such as smoke, sparks and dripping water show nothing ([SCENE_RUNS](docs/SCENE_RUNS.md)).
* In the opening level 19 people are now put at their chair, bench, railing or wall and play their occupation there. Not seen in the game ([ANIMATION](docs/ANIMATION.md)).
* People answer when addressed with Use. Nobody has tried it by hand ([ANIMATION](docs/ANIMATION.md)).
* Conversations with people have lines, texts and answers, but only passed synthetic tests: none has been heard in the game yet. Listen on the elevator ride in Sarif HQ, which now starts one ([SCRIPTS](docs/SCRIPTS.md)).
* The pistol works on macOS, by hand and in an automatic run. On Windows it builds and its tests pass, but nobody has shot with it. New and not tried: New Game gives the combat rifle, and the lift of the first level takes it out, with endless ammunition ([WEAPONS](docs/WEAPONS.md)).
* Health, falls, death and going back to a checkpoint only passed synthetic tests ([HEALTH](docs/HEALTH.md), [CHECKPOINTS](docs/CHECKPOINTS.md)). Try the Kill button of the player in the Instance window, before and after the console says that a checkpoint was taken. Saves in files and Continue in the menu are missing.
* Lab doors now open for people of cinematics, the first of the walk by a call from the cinematic itself, and the city and sky outside of the opening level are loaded and drawn. The lab doors were seen to open and close in the game ([GAMEPLAY](docs/GAMEPLAY.md)). The rest was not tried. New and not tried: cinematics take the player along, at the start of the intro walk to its first lab door and in the elevator scene to the floor below the camera. Look at where the player stands and looks after both, also after a skip, at the windows and the elevator, and at the frame rate there ([RENDERER](docs/RENDERER.md)).
* The keypad of Sarif HQ takes 0451 and calls the elevator, which arrives after 25 s and should carry the player. The code and the ride down work by hand. Fixed since and not seen in the game: the buttons in the cabin no longer fly towards the player when used. Attached parts of other objects can have moved too. Computers have their start-up screen, login and mailbox. They showed in the window and should now show on the monitor, with the camera in front of it and turned towards it: to be seen in the game, the one in the first level is beside the newspaper. Hacking, the security hub and the shop are missing ([GAMEPLAY](docs/GAMEPLAY.md), [UI_PROGRESS](docs/UI_PROGRESS.md)).
* Electronic newspapers open with Use and show their articles. E-books now have the authored reader, localized title and body, pages, and close handling; only the standalone movie was checked. Check both readers in the game when an in-game check is wanted, including the newspaper headline picture changing every 5 seconds ([UI_PROGRESS](docs/UI_PROGRESS.md)).
* People can walk, turn and fall over, but nobody has seen it in the game. Try the buttons in the Instance window in Sarif HQ ([MOVEMENT](docs/MOVEMENT.md)).
* The same run reported what is still missing there: `actorplayer` 40 and 45, ending the effects and actions of the player (graphs), pickups in the second store, and action 1c of uber object `50fa`.
* Not run lately: Rust, GNU, Linux, and any comparison with retail at run time.

## Next for gameplay

1. Cinematics of the opening level: trying the voices, subtitles and faces in the game ([SCRIPTS](docs/SCRIPTS.md)). Then follow graph `0x7ce7` through the exit to `det_sarif_industries`, which is written but untested in the game. Fades to black are written and need a look as well.
2. Conversations with people: try one in a level, then add animations, moods, cameras, shops and social steps one at a time. Then follow the navigable level route to the first objective and exit. More native functions also remain: controller 3 and 5, and applying installed upgrades to objects ([SCRIPTS](docs/SCRIPTS.md)).
3. Animation graphs now run for objects and calm NPCs, who look at a near player and answer with moving faces. Next remaining blends and the player's body ([ANIMATION](docs/ANIMATION.md)).
4. Weapons: a pistol and a combat rifle shoot now ([WEAPONS](docs/WEAPONS.md)). Its model, the moving arms, the muzzle flash, the push of the camera, bullet marks, smoke and sparks are seen, and hits start their sounds. Next other weapons, and people who hear a shot. Then a first enemy who sees the player, walks over and shoots ([MOVEMENT](docs/MOVEMENT.md)).
5. Process functions of more object families. Only uber objects have one. Moving objects can carry or push the player, but have no general physics or collisions with each other.

## Next for the UI

1. Check mission keyboard and mouse input by hand, and refresh the missions while the screen is open. Extend remaining gameplay option consumers and finish audio category metadata. Compare the brightness/contrast curve with retail. See [UI_PROGRESS](docs/UI_PROGRESS.md).
2. Complete shared HUD composition and the shared settings popup movie. The health movie now shows live base and extra health, with its sample energy display hidden. Pause confirmations, quit/return-to-title and Use prompts work; target names, other gameplay values and radar remain unbound ([UI_PROGRESS](docs/UI_PROGRESS.md)).
3. Blend modes, strokes and smooth edges.
