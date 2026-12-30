# Roadmap

Where this is going. [STATUS.md](STATUS.md) says what exists today, and [NEXT_STEPS.md](../NEXT_STEPS.md) has the next few tasks.

The goal is an engine that runs Director's Cut from its own files, faster and on more systems than DXHRDC.exe. There are no dates. Milestones 1 to 4 are in a suggested order, because each needs the one before. The others can go on beside them. A milestone counts as reached when what is under "Done when" was tested, not when the code exists.

## Done

* Reading and converting game data on 32 and 64 bit, with loading, unloading and reloading
* Walking and collision in two levels
* Doors, switches, sensors and object states
* Scripts that start, sleep and wait
* Sound without FMOD
* The retail main menu without Scaleform

## 1. Scripts and options that take effect

The native functions that stop most scripts, and menu options that change something and are saved.

Done when the two levels run without scripts stopping at the functions listed in NEXT_STEPS, and an option keeps its effect after a restart.

## 2. Animation

Animation graphs, the body of the player, and characters that move.

Done when a character walks a path in a level on both widths, and the player has a visible, animated body.

## 3. Interface in the game

HUD, pause menu, conversations and computers in our own Flash player.

Done when each of them opens from the game, takes input and closes again.

## 4. Playing the first level

Characters that see and react, weapons and health, objectives with their results, saved games, and going on to the next level.

Done when the first level can be played from start to end, saved and loaded, and compared with retail.

## Alongside: all levels

Load every level of the installed game, and fix what fails. Only two were tried so far. Automatic runs also need to draw static scenery.

Done when each level loads, draws and unloads on both widths, and the exceptions are listed by name.

## Alongside: graphics and speed

* Shadow maps and occlusion culling. Both are missing today.
* A Vulkan backend beside DX11. It starts with the pass interface in [RENDERER.md](RENDERER.md), and must be measured with one and two frames in flight and compared with a captured scene before it can be selected.
* Speed: measure first. A replacement, in Rust or C++, needs the same results and a repeatable gain in frame or loading time, given as median and 95th percentile of five equal runs. Clang, LTO and PGO are judged the same way, PGO with a scene it was not trained on.

## Alongside: other systems

1. Build and run Linux again, first as it was, then 64-bit.
2. Portable tests on ARM64.
3. Switch, through a separate deko3d backend. Support is claimed only after output, memory, frame times and threads were tested on hardware.
