# Icarus

![Screenshot](/res/screenshot2.webp)

Icarus rebuilds the engine of Deus Ex: Human Revolution Director's Cut in C++, for 32-bit and 64-bit Windows. It runs with the files of your own copy of the game, which are not included. It continues [cdcEngineDXHR](https://github.com/rrika/cdcEngineDXHR) by rrika.

**It is not a playable game yet.** You can start the retail main menu, choose New Game and walk through a level.

| Works | Partly | Missing |
|---|---|---|
| Main menu, with New Game and Exit | Options: FOV, mouse, volumes, subtitles and DX11 brightness/contrast apply and persist | Enemies, weapons other than a pistol and a combat rifle, hacking |
| Walking, jumping, crouching | HUD: live health movie, reticle layer and Use prompts | Conversations and radar |
| Loading, drawing and unloading all levels | Doors, switches, sensors, object states | Animated characters and player body |
| Native 64-bit data | Scripts: many native functions missing | Saved games, travelling between levels |
| Pause/resume, confirmed quit and return to title | Sound and music; collision; NPCs idle and some object animation graphs run | Shadows, cinematics, gamepad |

U opens the game's missions movie with live assigned missions and objectives. If it cannot load, a debug journal opens instead. The mouse and the arrow keys select a mission and show its details. Input by hand and updates while the screen stays open remain unchecked. More script functions, animation and shared HUD composition come next. Vulkan, Linux and other systems are longer plans.

* [Status](docs/STATUS.md): every area in detail
* [Roadmap](docs/ROADMAP.md): the plans
* [Next steps](NEXT_STEPS.md): the current goal. The tasks are [issues](https://github.com/VibePorter/Icarus/issues)
* [Contributing](CONTRIBUTING.md): how to take a task
* [All documentation](docs/README.md)

# Where the code comes from

Code here is decompiled with IDA Pro and manually cleaned up, uninlined and rewritten to use templates. It is not a matching decompilation, and there is no workflow to merge the functions here with functions from the binary. The .exe contains class names as part of RTTI (see objtree.txt) but there has been no source leak. There has however been a *debug info leak* for Tomb Raider (2013). It's a different game, but uses a similar engine. This debug info contains:
- file names and line numbers
- function and class names
- function signatures (argument and return types)
- struct layouts (including inheritance and template names)

The first commit to integrate information from Tomb Raider is dated 14 July 2022. Some parts have no correspondence to Tomb Raider, for example everything in the 'camera', 'input' or 'postprocessing' subdirectory.

# Where things are

| Folder | Contents |
|---|---|
| `spinnycube.cpp` | The main loop and the debug windows |
| `cdcFile`, `cdcResource` | Archives, loading and unloading |
| `cdcWorld`, `cdcObjects`, `cdcCollide` | Levels, objects, collision |
| `cdcScript`, `cdcNative` | Script interpreter and native functions |
| `cdcRender`, `cdcScene`, `postprocessing` | Drawing with DX11 |
| `cdcAnim`, `cdcSound` | Animation and sound |
| `game` | What is specific to Deus Ex. `game/ui/Movie` is the Flash player of the menu |
| `camera`, `input` | Cameras, keyboard and mouse |
| `rust` | Optional Rust code and a Vulkan test program |
| `tests`, `tools` | Tests that need no game files, and programs to inspect movies |
| `tools/research` | Scripts for Ghidra, for reading the retail exe and archives, and for comparing with them |

# How to build (Linux 32-bit binary on Linux)
Neither Linux build was tried since Icarus split from the original project. They may need fixes.

This build uses DirectX 11 through the [dxvk-native](https://github.com/Joshua-Ashton/dxvk-native) project. CMake will automatically download and build the sources.

    git clone https://github.com/rrika/cdcEngineDXHR.git
    cd cdcEngineDXHR
    mkdir native_build
    cd native_build
    cmake .. -DNATIVE_BUILD=ON
    make
   
# How to build (Windows 32-bit binary on Linux)
This build requires the Windows SDK. There exists a Rust tool named [xwin](https://jake-shadle.github.io/xwin/) that can download it on non-windows systems. See the [rustup instructions](https://rustup.rs/) for how to install Rust. Once that is done you can build and run xwin.

    cargo install xwin --locked
    xwin --accept-license --arch x86 splat
    mv .xwin-cache/splat winsdk # need this specific folder name
    # rm -rf .xwin-cache # if you want

The CMake build of this project expects to be in a directory adjacent to `winsdk`.

    git clone https://github.com/rrika/cdcEngineDXHR.git
    cd cdcEngineDXHR
    mkdir build
    cd build
    cmake ..
    make

# How to build on Windows

From an MSVC developer prompt targeting x64 or x86, configure with CMake and Ninja. Use a separate build directory for each architecture.

    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build build

Ninja does not track headers below "Program Files", which includes the default Steam folder. There, add `--clean-first` after changing a header.

The x64 build uses native resource layouts and miniaudio by default. The Win32 reference defaults to the bundled FMOD library.

# How to run
This project requires a copy of Deus Ex: Human Revolution Director's Cut to run. In the installation location you will find a number of files:

    BIGFILE.000
    BIGFILE.001
    BIGFILE.002
    ...
    DXHRDC.exe

Run the binary as follows:

    export BIGFILE=path/to/game/BIGFILE.000
    ./dxhr     # for linux build
    ./dxhr.exe # for windows build

From the build directory, pass a unit name to open it directly:

    .\dxhr.exe --scene det_sarifhq_rail_tutorial

Without it, the main menu opens. With it, the viewer loads the unit and its static objects, then places the camera at the player spawn where the unit starts, when it has one. All levels load, but only `det_sarifhq_rail_tutorial` and `dlc_cargo_sas_hangar` were walked through. `python tools/level_runs.py --list` names them.

| Key | Action |
|---|---|
| Tab | Look around with the mouse, or free the pointer for the debug windows |
| Escape | Free the pointer |
| W, A, S, D | Walk |
| Left Shift, Space, C | Sprint, jump, crouch |
| E | Use a door or switch you look at |
| I | Inventory, as a debug window |
| N | Change between walking and a flying camera |

In Visual Studio you can [set the environment](https://stackoverflow.com/questions/100543/) to `BIGFILE=C:/path/to/game/BIGFILE.000` in the project properties. If you have installed the game through Steam on windows/wine, the files will be detected automatically.

# How to test

The tests need no game files:

    cmake -S tests -B build-tests -DCMAKE_BUILD_TYPE=RelWithDebInfo -G Ninja
    cmake --build build-tests
    ctest --test-dir build-tests --output-on-failure

[SCENE_RUNS](docs/SCENE_RUNS.md) describes automatic runs with an installed game. Contributors, human or not, should read [AGENTS.md](AGENTS.md) for the rules on game files, tests and documentation.
