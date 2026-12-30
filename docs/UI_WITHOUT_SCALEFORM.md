# Game UI without Scaleform: brief for the UI agent

Written on 2026-12-29. Read AGENTS.md and README.md first.

## Goal

Run the game's own UI movies with our own code. Icarus must not need Scaleform to build or run. The project owner has an SDK but does not want it used here.

This replaced an earlier plan to link the SDK. Milestones and results are in UI_PROGRESS.md.

Rules:

* Do not include, link, copy or translate anything from the SDK, and do not use it as a reference. Work from the shipped movies, the public SWF and ActionScript 2 documentation, and the behavior of the 32-bit DXHRDC.exe.
* `../MirrorsEdge-PSVita` is GPL-3.0 and `../dxhr` has no license. Read them, but do not copy code.
* Never commit movies, fonts, textures or text extracted from the game. Tests need small movies made by us.

## What to remove

The SDK is currently part of every x64 build on a machine that has its libraries next to the repository. The build finds them by itself.

| Where | What |
|---|---|
| CMakeLists.txt, x64 block for `dxhr` | SDK paths, libraries, `ICARUS_SCALEFORM`. **Keep `ICARUS_NATIVE_RESOURCES`**, which is set in the same block and which all of x64 needs |
| game/ui/CMakeLists.txt | ScaleformGFxRuntime.cpp, and the condition that drops the ImGui menu when the SDK is found |
| game/ui/Scaleform/ScaleformGFxRuntime.{h,cpp} | The whole SDK wrapper |
| spinnycube.cpp | The `ICARUS_SCALEFORM` blocks: menu setup, advance, input, draw |

Keep the frame timing, `Gameloop::RequestMainMenuAction` and `ConsumeMainMenuAction`, the `scaleformDraw` hook and the place where input is forwarded. The replacement needs them too.

To build without the SDK until then, configure with `-DICARUS_SCALEFORM_SDK=<a folder that does not exist>`. This built on x64 on 2026-12-29 with MSVC RelWithDebInfo, and uses the ImGui menu. Win32 never links the SDK.

## What the shipped movies contain

Measured on 2026-12-29 by parsing all 12,947 DRMs named in the file list, except those starting with `s_`. There are 234 different movies.

**Container.** A movie is a DTP section (type 7). It starts with a 4-byte length, then a file with the magic `CFX`: the usual SWF header, with everything after the first 8 bytes compressed with zlib. The file version is 8 (98 movies), 9 (108), 10 (26) or 17 (2). It says nothing about the version of Scaleform.

**Scripts.** All of it is ActionScript 2 bytecode. No movie has ActionScript 3 (`DoABC`).

* 164 movies have scripts, 70 have none. Together 14.9 MB, 2.8 million instructions, but only 65 different opcodes:
  `06 07 0b 0c 0d 12 14 17 18 1c 1d 23 26 2a 2b 2c 33 34 3a 3b 3c 3d 3e 3f 40 41 42 43 44 45 47 48 49 4a 4b 4c 4d 4e 4f 50 51 52 53 54 55 60 61 62 63 64 66 67 69 81 87 88 8c 8e 8f 94 96 99 9b 9d 9f`
* 124 movies contain the name `ExternalInterface`. None contains `fscommand`.
* 115 contain `gfxExtensions`, so many expect Scaleform's additions to ActionScript. Which ones they use is not known yet.
* Names found in many of the 164: `addProperty`, `attachMovie`, `createEmptyMovieClip`, `loadMovie`, `hitTest`, `lineTo`, `setInterval`, `onEnterFrame`, `Key`, `Mouse`, `TextFormat`, `filters`, and `img://` (101). In few: `Selection` (43), `ColorTransform` (22), `Sound` (12), `NetStream` (11). None contains `BitmapData`, `SharedObject` or `LoadVars`. These are only names in the string data, not proof of a call.

**Tags.**

| Tag | Movies |
|---|---|
| ShowFrame, PlaceObject2, SetBackgroundColor, FileAttributes | 234 |
| 1000, exporter information (Scaleform) | 234 |
| ExportAssets | 228 |
| 1009, external image (Scaleform) | 220 |
| DefineShape 1, 2, 3, 4 | 214, 75, 96, 83 |
| FrameLabel, DoAction | 161, 154 |
| RemoveObject2, DefineSprite | 128, 127 |
| DoInitAction, DefineEditText | 124 |
| CSMTextSettings, ImportAssets2 | 120, 118 |
| DefineScalingGrid, PlaceObject3 | 106, 99 |
| DefineFont3 | 9 |
| DefineVideoStream | 6 |
| DefineMorphShape, DefineButton2, DefineText2 | 5, 4, 1 |

There are also Metadata (169) and tag 63 (2). No movie contains bitmaps or sounds. Nearly all run at 30 frames per second. The most common sizes are 550x400, 1280x720 and 500x500.

**Images.** Tag 1009 holds an id (u32), a format (u16), width and height (u16 each), and two strings with a length byte: a name and a file name, for example `textures/shell/shl_godray_2.tga`. The pixels are textures of the engine. How a name leads to a texture section is not known yet.

**Fonts.** 118 movies import a font, from a library called `gfxfontlib.swf`. The main menu imports `$HUDFont`. The glyphs seem to be in the font movies of globaldatabase.drm: DTP 86895 (en), 86896 (jp), 86897 (ru) and 86898 (ru, 4:3). generalbank.drm has another one, 86768. How a language and a font name select one is not known yet.

**Names.** res/dtpdata.ids is wrong for some sections. DTP 87519 is a movie there named as an input map, and 86768 one named as a signal. Detect movies by content.

## The main menu

Both parts are in globaloutershell.drm:

* DTP 87220 is the movie: version 8, 1280x720, 30 fps, one main frame, 544 KB uncompressed with 313 KB of script. It has 63 external images, 48 text fields, 245 sprites, and 84 placements that clip others.
* DTP 87194 (section subtype 41) is its `.gfxres` with pointers, among them one to 87220. It also has pairs of a clip path and a prefix, such as `_root.mainMenu_mc` with `MainMenu_`, `InfoCast_`, `SaveLoadSystem_`, `DLCPopup_`, `Config_` and `TutorialViewer_`, and then text keys such as `Accept` and `Brightness`. Its layout is not known otherwise.

The prefixes probably select the movie controller for a call. `TestPrefixAndProcessMovieFunction` in Icarus does not test one yet. Check this in the executable.

The movie contains 19 of the 20 names that `NsMainMenuMovieController::ProcessMovieFunction` knows, all but `UnlockEndgameTrophy`. Working are `StartNewGame`, `ExitGame`, `CanContinue`, `IsNewGamePlusAvailable` and `CanPlayCredits`, of which the last three always answer no. The rest only print a TODO.

## Pitfalls in the current code

Found by reading, not by running it:

* `DTPDataSection::copyResourceByName` accepts only subtype 41. The menu movie has subtype 0, so it should be refused. The function also leaves the 4-byte length in front.
* It matches by the end of a path and takes the first match, which can be the wrong file. Look movies up by DTP id or through the `.gfxres`.
* `ScaleformGFxRuntime` drops the arguments of every call and returns only booleans. Calls need numbers, strings, arrays and objects.
* `ScaleformManager::LookupString` adds an entry for each unknown key and then asks for text 0.
* On x64 the `.gfxres` needs a conversion, like all data with pointers. `DTPDataSection::getConverted` caches one. Movies have no engine pointers and need none.

## Suggested approach

Write a small movie player: a SWF parser, a display list, an ActionScript 2 interpreter with 65 opcodes and the classes these movies use, and a renderer.

| Option | For | Against |
|---|---|---|
| Own player (recommended) | Runs all 164 scripted movies as shipped, small set of opcodes, no dependency | Player classes, text layout and Scaleform's additions are the real work |
| Native menu per movie, as `../MirrorsEdge-PSVita` does for Alice: Madness Returns | Quick for one screen | Has to be repeated for each movie and only imitates the original |
| Ruffle (Rust, MIT or Apache 2.0) | Existing ActionScript 2 support | Large dependency, does not know Scaleform's tags and additions, its use on consoles is open |

Give Ruffle a short look before you start, and write down why it was taken or not. The ideas worth reading in the Vita project are in its docs/UI.md and docs/UI_ORACLE.md: list what each movie needs first, and run its bytecode without graphics to log the calls it makes.

Keep the player free of D3D11 and Windows types. It gets bytes, time and input, and gives back a list of draws and calls to the game. Then most of it can be tested without a window, and Vulkan can be added later. Treat movies as untrusted: check every length, and limit nesting, script time and memory.

## Steps

Each step should work by itself and leave the ImGui menu usable until step 5 is done.

1. Remove the SDK as described above. Build x64 and Win32 and run the full tests.
2. Parser: container, tags, and a tool that lists what a movie needs. Expect 234 movies and the numbers above. Tests with synthetic and malformed files.
3. Renderer: shapes, external images, clipping, color transforms, text, 9-slice scaling. First show the main frame of the menu without scripts.
4. Interpreter: opcodes, functions and prototypes, then clips, text fields, `Key`, `Mouse`, `setInterval`. Report each missing class or method once, by name, and never return a made-up value in silence.
5. Main menu: calls in both directions, `GetMenuInfo`, text through `ScaleformManager`, mouse and keyboard. Starting a new game and quitting must work from the retail menu.
6. Loading screen and popups, then the HUD (health, energy, reticle, quick bar), then the pause menu, inventory and in-world computers.

Video in movies (6 with a stream) and Japanese text can wait.

Open questions, to settle in the executable or the data: what `gfxExtensions` turns on and which additions are used, the `.gfxres` layout, how textures and fonts are found, how `img://` works, and what `GetMenuInfo` has to return.

## Working next to the other agent

Another agent works on scripts and gameplay in the same working tree, without a branch of its own. Recent work of both is not committed, so neither of you can recover lost edits from Git.

* Yours: game/ui, the movie controllers in game/script/game (`Ns*MovieController`, `NtScaleformValue.h`), the Scaleform parts of CMakeLists.txt and spinnycube.cpp, `Gameloop::MainMenuAction`.
* The other agent's: cdcScript, cdcObjects, cdcWorld, NativeMethods, NsUberObjectBase, NsInstance and NsUnit.
* Shared, so keep edits small and read the file again before each one: spinnycube.cpp, CMakeLists.txt, tests/CMakeLists.txt, game/Main.cpp, cdcResource/DTPDataSection, NEXT_STEPS.md.
* Use your own build folders. Two builds in one folder at the same time leave old binaries behind.
* Ninja misses changed headers here because the path contains "Program Files". Build with `--clean-first` after editing one.

Scripts can now sleep and wait, and each frame processes them. The menu controller is a script object, so its script can run, but native functions of the movie controller types are mostly missing. Ask for one in NEXT_STEPS.md if a movie needs it.

## Done when

* No file in the repository refers to the SDK, and x64 and Win32 build on a machine without it.
* The retail main menu draws, reacts to mouse and keyboard, starts a new game and quits, on both widths.
* The full tests pass, with new ones for the parser and interpreter, also under AddressSanitizer.
* UI_PROGRESS.md has the commands, results, gaps and what was not run. NEXT_STEPS.md has a line on the current state.
