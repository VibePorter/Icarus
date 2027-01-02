# Status

What works, what does not, and how sure we are. State of 2027-01-01, on Windows. Plans are in [ROADMAP.md](ROADMAP.md), the next tasks in [NEXT_STEPS.md](../NEXT_STEPS.md).

In short: this is an engine you can start, choose New Game in and walk through a level with. It is not a playable game yet. A 20-second opening trace assigned no mission or objective; the level's sequencer graphs run, with briefings, videos and a first version of conversations, and cinematics with their camera, people, objects, sound, voices and subtitles. Enemies are only begun. There are no weapons other than a pistol and a combat rifle, no missions that progress and no saved games.

* **Works**: does what is described and was checked, with tests or in an installed level.
* **Partly**: useful, but with known gaps.
* **Missing**: not there, or only declarations.

"Checked" does not mean compared with the retail game at run time. That was never done for the whole game. Behavior was taken from DXHRDC.exe by reading its code. Eight small functions were compared with it in an emulator ([COMPARE](COMPARE.md)).

## Platforms

| Platform | State | Notes |
|---|---|---|
| Windows 64-bit | Works | Native data structures and miniaudio. All 49 configured engine tests pass with DX11 probes enabled |
| Windows 32-bit | Works | The reference. Uses game data in place, FMOD or miniaudio. All 51 configured engine tests pass with DX11 probes enabled |
| Linux 32-bit (DXVK) | Unknown | From the original project. Not built since the changes here |
| Linux 64-bit, ARM64 | Missing | Some audio code and tests were compiled, never run |
| macOS arm64 (DXMT) | Partly | The first level, menus, input, sound and videos work without Wine. No mouse buttons in the game, see [MACOS](MACOS.md) |
| Nintendo Switch | Missing | Only considered in the design, see [PORTABILITY](PORTABILITY.md) |

## Loading and data

| Area | State | Notes |
|---|---|---|
| Archives and DRM files | Works | Checked reading, dependencies, reload and unload |
| Levels | Works | All 73 load, draw the same on both widths and unload, see [SCENE_RUNS](SCENE_RUNS.md). Only two were walked through |
| Game data on 64-bit | Works | Converted from the 32-bit files. Some layouts are still unknown, see [NATIVE_DATA](NATIVE_DATA.md) |
| Moving from one level to the next | Missing | Units can be loaded by hand. Reload is tested, travelling as in the game is not |
| Saved games | Partly | Checkpoints in memory for when the player dies, not tried in the game. No files, and nothing to load from the menu ([CHECKPOINTS](CHECKPOINTS.md)) |

## Graphics

| Area | State | Notes |
|---|---|---|
| Level geometry, models, materials | Partly | Drawn with DX11. The city and sky behind windows are written but were not seen in the game yet ([RENDERER](RENDERER.md)). Two billboard modes are missing. Not compared with retail |
| Lights | Partly | Deferred lights are drawn, and their color, size and direction change by their data and by scripts ([RENDERER](RENDERER.md)). The functions for shadow maps are empty |
| Post-processing, FXAA, MLAA | Partly | From the original project, not checked again here |
| Occlusion culling | Missing | Only frustum culling |
| Vulkan | Partly | A separate test program draws triangles. The engine cannot use it, see [RENDERER](RENDERER.md) |

## Player and world

Details in [PLAYER](PLAYER.md) and [GAMEPLAY](GAMEPLAY.md).

| Area | State | Notes |
|---|---|---|
| Walking, sprinting, jumping, crouching | Works | Tried by hand. Some speeds and heights are assumed |
| Collision with levels and objects | Partly | NPC bodies, robot parts, corpses and convex hulls have synthetic checks; moving platforms can carry the player. Dynamic objects do not fall or collide with each other |
| Doors and switches | Partly | Most of those tried open. Objects 5076 to 5078 do not, and may not in retail either |
| Hostile people | Started | See the player, get suspicious and hostile, turn and follow. They hear steps and shots, and shoot back, run to cover, crouch behind it if it is low and come out to shoot, but do not warn others, and nothing shows the weapon in their hands ([ENEMIES](ENEMIES.md), [COVER](COVER.md)). Synthetic tests only |
| Sensors and trigger volumes | Partly | See the player, objects and people who walk through doors, not enemies or bodies |
| Object states and timed updates | Partly | Some object animation graphs run; objects take damage and break, without flying pieces, and shine when they can be used, and start water, smoke, sparks, short lights and shakes of the camera (none seen yet); some effects and actions are skipped and reported |
| Body of the player | Missing | Hidden. The eyes are as high as those of its head, which is partly assumed, and bob as in its animations ([PLAYER](PLAYER.md)) |
| Characters | Partly | Calm animation graphs run so people stand and breathe, or play what their occupation is, also at chairs, benches and railings (those not seen in the game yet). They look at a player who comes near. Those who have lines answer when addressed with Use, with moving faces. They walk the routes of their level and stop, look or sit there; not tried in the game ([MOVEMENT](MOVEMENT.md)). They do not fight |
| Conversations with people | Untested | Lines, texts and answers are written and pass synthetic tests, but none was started in the game yet. Animations, moods, cameras, shops and social steps are missing |
| Health and damage | Partly | The player and people have health as in retail, and falls and scripts can hurt them. Death of the player leads back to the last checkpoint ([CHECKPOINTS](CHECKPOINTS.md)); people fall as ragdolls. Rigid rigs exchange normal impulses and can wake each other in synthetic tests. Windows game traces show falls coming to rest ([HEALTH](HEALTH.md), [RAGDOLL](RAGDOLL.md)) |
| Keypads and elevators | Partly | The camera moves to a keypad, whose screen on the device takes the code; elevators move with their doors. In the opening level the code was typed by hand and the ride to the laboratory was taken. The buttons in the cabin moved too far when used, which was fixed afterwards and not tried again. Hacking, other screens and moving bones are missing ([GAMEPLAY](GAMEPLAY.md)) |
| Newspapers and e-books | Partly | Newspapers open with articles and pictures, seen in the game; their changing headline pictures were checked only in a movie probe. E-books now read the level's title and body in the authored iReader movie, with page navigation and close checked outside the game. Articles with conditions and in-game e-book use remain unverified ([UI_PROGRESS](UI_PROGRESS.md)) |
| Weapons | Partly | A pistol shoots, reloads and hurts people by the part of the body, checked on macOS by hand and by an automatic run in two levels. On Windows only built and tested. New Game gives the automatic combat rifle, and the lift of the first level takes it out, not tried in the game. The arms and the pistol are seen, move while walking, and shots flash, push the camera, and leave marks, smoke, sparks and sounds where they hit. No other weapons, no change between two, and nobody reacts ([WEAPONS](WEAPONS.md)) |
| Augmentations, hacking | Missing | The player has energy, which only scripts use. They start with items and upgrades, but only the pistol, the combat rifle and their rounds have an effect. Inventory and augmentations have debug windows only |
| Briefings and commentary | Partly | Play with subtitles, F starts commentary if the option is on, arrow keys and Enter answer choices. Few steps are missing, and nobody has listened to them |
| Objectives | Partly | Scripts can change them; U opens the authored missions movie with live assigned data and falls back to a debug journal on failure. The mouse and the arrow keys select a mission and show its details. Manual input and refresh while open remain unchecked. No rewards, notifications or saved progression |

## Scripts

Details in [SCRIPTS](SCRIPTS.md).

| Area | State | Notes |
|---|---|---|
| Interpreter | Partly | Runs, sleeps, waits and starts scripts. A few opcodes are missing |
| Scenarios | Partly | Scripts can add objects to a level and remove them. A level loaded with `--scene` gets the chapter that the chooser of the developers gives, in Detroit levels. Their state is not saved |
| Native functions | Partly | 91 % of the shipped script functions find all they call. Some of it is only skipped and reported, because its game system is missing. Any other missing function stops the script. The opening level calls 14 that are missing, listed by use in [SCRIPTS](SCRIPTS.md) |

## Interface

Details in [UI_PROGRESS](UI_PROGRESS.md).

| Area | State | Notes |
|---|---|---|
| Main menu | Works | The retail menu in our own Flash player, without Scaleform. New Game and Exit work by keyboard and mouse |
| Options | Partly | FOV, mouse sensitivity/inversion, volumes, subtitles, prompt/reticle visibility and DX11 brightness/contrast apply and persist per user. Brightness/contrast use an Icarus approximation, not a retail match. Other values are stored but lack consumers; most video options have no values |
| Load, Tutorials of the menu, Credits, Making Of, key bindings | Missing | Nothing opens |
| HUD and pause menu | Partly | Pause/resume, exit confirmations and return to title run on both widths. The use prompt is the game's own box with the name of the target, seen only outside the game. The authored health movie receives live health and energy, the energy not seen yet. Levels and scripts choose which movies show. Subtitles use the game's own movie, untested in the game. Reticle values, the other rows of the use box, the prompts for cover, radar and shared popup services remain unfinished |
| Computers | Partly | Start-up screen, login and mailbox run. That they show on the device with the camera in front of it is not seen in the game yet. Some e-mails run a script when read, not tried in the game. Hacking, conditional e-mails, the security hub and the shop are missing ([UI_PROGRESS](UI_PROGRESS.md)) |
| Dialogs | Missing | Not integrated into the movie player |
| Gamepad | Missing | Keyboard and mouse only, in the game too |

## Sound

Details in [AUDIO](AUDIO.md).

| Area | State | Notes |
|---|---|---|
| Sound effects, music, streams | Partly | miniaudio matches FMOD in synthetic tests. Volumes, pitch, groups, reverb, automatic fire and the way through doors work in tests, nobody has listened to them. Some sound node types do nothing, music does not fade |
| Menu sounds | Partly | ActionScript cues start; the authored title background stream starts and stops with the menu. Nobody has compared their mix with retail by ear yet |
| Level change | Partly | Scripts can load another level at a spawn point, hide the HUD, fade to black, and move or hold the player. Not tried in the game; the state of a level left is not kept ([SCRIPTS](SCRIPTS.md)) |
| Tutorials in levels | Partly | Volumes offer them, Tab plays the video in the game's own movie, Esc skips it. Not tried in the game yet ([UI_PROGRESS](UI_PROGRESS.md)) |
| Cinematics | Partly | Those played in a level run their time, camera, people, objects and sound, and tell graphs and scripts about it. Voices, their subtitles and faces are written but untested in the game. Space skips them where the graphs allow it, also untested. The player is not moved ([SCRIPTS](SCRIPTS.md)). Videos: boot AMD logo and opening sequencer USM play on DX11; music, effects and English speech decode and play through XAudio2 on Windows and miniaudio elsewhere. Subtitles are only shown in tutorials. See [VIDEO](VIDEO.md) |

## Rust

Rust is optional and off by default. It has a checksum for archive paths, which is slower than the C++ one, and the Vulkan test program.

## How this is checked

* Tests with made-up data need no game files. They also run under AddressSanitizer where memory is involved.
* Runs with an installed game load all levels with their static scenery, compare frames between 32 and 64 bit, and start and quit from the menu.
* Not run lately: Rust, GNU compilers and Linux.
