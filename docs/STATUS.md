# Status

What works, what does not, and how sure we are. State of 2026-12-30, on Windows. Plans are in [ROADMAP.md](ROADMAP.md), the next tasks in [NEXT_STEPS.md](../NEXT_STEPS.md).

In short: this is an engine you can start, choose New Game in and walk through a level with. It is not a playable game yet. There are no enemies, weapons, conversations, missions that progress or saved games.

* **Works**: does what is described and was checked, with tests or in an installed level.
* **Partly**: useful, but with known gaps.
* **Missing**: not there, or only declarations.

"Checked" does not mean compared with the retail game at run time. That was never done. Behavior was taken from DXHRDC.exe by reading its code.

## Platforms

| Platform | State | Notes |
|---|---|---|
| Windows 64-bit | Works | Native data structures and miniaudio. All 37 tests pass |
| Windows 32-bit | Works | The reference. Uses game data in place, FMOD or miniaudio. All 39 tests pass |
| Linux 32-bit (DXVK) | Unknown | From the original project. Not built since the changes here |
| Linux 64-bit, ARM64 | Missing | Some audio code and tests were compiled, never run |
| Nintendo Switch | Missing | Only considered in the design, see [PORTABILITY](PORTABILITY.md) |

## Loading and data

| Area | State | Notes |
|---|---|---|
| Archives and DRM files | Works | Checked reading, dependencies, reload and unload |
| Levels | Partly | Cargo SAS Hangar and Sarif HQ load, draw the same on both widths and unload. Other levels were not tried |
| Game data on 64-bit | Works | Converted from the 32-bit files. Some layouts are still unknown, see [NATIVE_DATA](NATIVE_DATA.md) |
| Moving from one level to the next | Missing | Units can be loaded by hand. Reload is tested, travelling as in the game is not |
| Saved games | Missing | |

## Graphics

| Area | State | Notes |
|---|---|---|
| Level geometry, models, materials | Partly | Drawn with DX11. Two billboard modes are missing. Not compared with retail |
| Lights | Partly | Deferred lights are drawn. The functions for shadow maps are empty |
| Post-processing, FXAA, MLAA | Partly | From the original project, not checked again here |
| Occlusion culling | Missing | Only frustum culling |
| Vulkan | Partly | A separate test program draws triangles. The engine cannot use it, see [RENDERER](RENDERER.md) |

## Player and world

Details in [PLAYER](PLAYER.md) and [GAMEPLAY](GAMEPLAY.md).

| Area | State | Notes |
|---|---|---|
| Walking, sprinting, jumping, crouching | Works | Tried by hand. Some speeds and heights are assumed |
| Collision with levels and objects | Partly | No shapes for characters. Moving objects do not collide or fall |
| Doors and switches | Partly | Most of those tried open. Objects 5076 to 5078 do not, and may not in retail either |
| Sensors and trigger volumes | Partly | See the player and objects, not enemies or bodies |
| Object states and timed updates | Partly | Many effects and actions of objects are skipped and reported |
| Body of the player | Missing | Hidden, no animation |
| Characters | Missing | They are placed but do not walk, see, talk or fight. Animations can be played from the inspector, but not chosen by the animation graph |
| Weapons, health, augmentations, hacking | Missing | Inventory and augmentations have debug windows only |
| Objectives | Partly | Scripts can change them. No rewards and no messages |

## Scripts

Details in [SCRIPTS](SCRIPTS.md).

| Area | State | Notes |
|---|---|---|
| Interpreter | Partly | Runs, sleeps, waits and starts scripts. A few opcodes are missing |
| Native functions | Partly | Those with an engine side work. A script that calls a missing one stops, and the function is reported |

## Interface

Details in [UI_PROGRESS](UI_PROGRESS.md).

| Area | State | Notes |
|---|---|---|
| Main menu | Works | The retail menu in our own Flash player, without Scaleform. New Game and Exit work by keyboard and mouse |
| Options | Partly | Can be changed, but have no effect and are not saved. Most video options have no values |
| Load, Tutorials, Credits, Making Of, key bindings | Missing | Nothing opens |
| HUD, pause menu, computers, dialogs | Missing | Other movies were not tried in the player |
| Gamepad | Missing | Keyboard and mouse only, in the game too |

## Sound

Details in [AUDIO](AUDIO.md).

| Area | State | Notes |
|---|---|---|
| Sound effects, music, streams | Partly | miniaudio matches FMOD in synthetic tests. Several sound node types do nothing, music does not fade |
| Menu sounds | Partly | They start. Nobody has listened to them yet |
| Cinematics | Missing | Each is reported and skipped |

## Rust

Rust is optional and off by default. It has a checksum for archive paths, which is slower than the C++ one, and the Vulkan test program.

## How this is checked

* Tests with made-up data need no game files. They also run under AddressSanitizer where memory is involved.
* Runs with an installed game load the two levels, compare frames between 32 and 64 bit, and start and quit from the menu.
* Those runs do not draw static scenery, so they would miss errors there.
* Not run lately: Rust, GNU compilers and Linux.
