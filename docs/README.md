# Documentation

Start here:

* [STATUS.md](STATUS.md): what works, what does not, and how it was checked
* [ROADMAP.md](ROADMAP.md): the plans, and when a milestone counts as reached
* [NEXT_STEPS.md](../NEXT_STEPS.md): the current goal and the order of the work. Open problems and tasks are [issues](https://github.com/VibePorter/Icarus/issues)

Details by topic, with commands and results:

* [PLAYER.md](PLAYER.md): walking and collision
* [GAMEPLAY.md](GAMEPLAY.md): timed updates, sensors, trigger volumes, using doors and switches, states of uber objects
* [HEALTH.md](HEALTH.md): health, damage, falls and death
* [WEAPONS.md](WEAPONS.md): the pistol and the combat rifle, hits on parts of the body
* [CHECKPOINTS.md](CHECKPOINTS.md): where the game goes back to when the player dies
* [MOVEMENT.md](MOVEMENT.md): people who walk, turn and fall over
* [RAGDOLL.md](RAGDOLL.md): how people fall who die or are knocked out
* [COVER.md](COVER.md): lines to take cover at, and which one is taken
* [ENEMIES.md](ENEMIES.md): how hostile people notice the player, and the plan for fights
* [SCRIPTS.md](SCRIPTS.md): the script interpreter and native functions
* [ANIMATION.md](ANIMATION.md): animation graphs
* [AUDIO.md](AUDIO.md): sound banks, the device interface and miniaudio
* [VIDEO.md](VIDEO.md): USM video, ADX cutscene audio and playback checks
* [COMPARE.md](COMPARE.md): functions compared with those of the retail executable
* [NATIVE_DATA.md](NATIVE_DATA.md): converting 32-bit game data, and loading and unloading sections
* [SCENE_RUNS.md](SCENE_RUNS.md): running installed scenes, comparing both widths, memory across reloads
* [UI_PROGRESS.md](UI_PROGRESS.md): milestones of the UI movie player
* [tools/research](../tools/research/README.md): Ghidra, lookups in the retail exe, comparing with it, and building everything at once

Design:

* [ARCHITECTURE.md](ARCHITECTURE.md): ownership and boundaries
* [RENDERER.md](RENDERER.md): rendering paths
* [RHI.md](RHI.md): plan for a second renderer next to the DX11 one
* [PORTABILITY.md](PORTABILITY.md): relocations, 64-bit and other platforms
* [MACOS.md](MACOS.md): the native macOS build on top of DXMT
* [UI_WITHOUT_SCALEFORM.md](UI_WITHOUT_SCALEFORM.md): brief for the UI movie player

History:

* [AUDIT.md](AUDIT.md): source audit before the first change
* [BASELINE.md](BASELINE.md): toolchain setup, first benchmarks and graphics probes

## Where to write

Add a section at the top of the topic file (at the end of UI_PROGRESS.md): what changed, what comes from retail and what is assumed, commands and results, gaps, and what was not run. Then change the lines in STATUS.md that are no longer true, and replace what is done in NEXT_STEPS.md. Neither is a log. ROADMAP.md changes only when plans do.
