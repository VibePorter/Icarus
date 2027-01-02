# Running installed scenes

Commands, comparisons between Win32 and x64, and memory across reloads. The newest section is first. Test counts are those of the day a section was written.

For animation checks, set `ICARUS_SCENE_FRAMES=200` along with `ICARUS_SCENE_SMOKE` to run a longer scene cycle before capture and unload. The default remains five frames; values 1 through 10000 are accepted. The combined missions and animation worktree's 200-frame Sarif HQ runs are recorded in [ANIMATION](ANIMATION.md).

## All levels

Every level of the installed game loads, draws with its static scenery and unloads on Win32 and x64. Checked on 2026-12-30 with MSVC RelWithDebInfo, Rust off, miniaudio.

### Options

Automatic runs (`ICARUS_SCENE_CYCLES` or `ICARUS_SCENE_SMOKE`) take two more variables. Without them nothing changes, so older results stay comparable.

* `ICARUS_SCENE_SCENERY`: `1` loads and draws static scenery (IMF objects), `all` also draws what is outside of the view. `0` is the default.
* `ICARUS_SCENE_EFFECTS`: set to `1` to draw object and startup particles in a smoke run. This works independently of IMF scenery. Particle emission uses the normal runtime random generator.
* `ICARUS_SCENE_VIEW`: `spawn` looks from where the player starts, with the player's own body hidden. `x,y,z,yaw,pitch` is a fixed place with angles in degrees, of which yaw and pitch can be left out. The default is the first intro.

`Scene smoke scenery drawn: 12/34` then counts the IMF references drawn in the captured frame.

### Runner

`tools/level_runs.py` runs each level in its own process, by default three at a time with 300 seconds for each. It writes one line per level to `results.tsv`: loaded, drew, unloaded, exit code, seconds, peak memory, scenery and the first error. With names it runs only those and keeps the other lines. The output folder has to be outside of the repository.

```powershell
$env:BIGFILE = '...'    # the installed BIGFILE.000
$env:ICARUS_EXE = Join-Path $build 'dxhr.exe'
python tools/level_runs.py --list
python tools/level_runs.py --out $out
python tools/level_runs.py --out $out2 --scenery all --view spawn --cycles 2
python tools/level_runs.py --out $out sha_tym_lab_admin
```

"Drew" is `blank` if the picture has a single color. "Error" leaves out the known notices about functions that are not implemented and fields that are not converted. They remain in `NAME.err`.

### Which units are levels

`pc-w\objlist.dat` names all 746 units. The runner sorts them by what their DRM files hold:

| Kind | Units | How decided |
| --- | --- | --- |
| Level | 73 | The rest |
| Background | 11 | Has cells, and `background` in the name or `fake` at its end. Skies and distant buildings |
| Master | 10 | Has cells, and `masterunit` in the name, which is what the engine looks for. Shared objects of a chapter |
| Scenario | 632 | No scene cells (offset 50 of the level). All are called `s_...`, and scripts add them to a level |
| Missing | 20 | Listed, but the archive has no such file |

Missing are `cinefx`, `gym_det01_sq04_stoketheflames`, `gym_sha01_sq07_anarchyoffline`, `sha_city_elevatorupper`, `sha_city_up_limbclinic`, `sha_city_elevator`, `sha_city_belltower`, `sha_tym_elevator_floof_b`, `sha_tym_elevator_lower_b`, `ie_sha_city_lowerworker`, `ie_sin_omega_lab_biomec`, `ie_sin_omega_lab_gen` and eight scenarios. The portals and neighbors of the 94 units with cells name no unit outside of the list.

### Results

Units that loaded, drew a picture and unloaded, of the 94 with cells:

| Run | x64 before | Win32 before | x64 now | Win32 now |
| --- | --- | --- | --- | --- |
| Scenery, first intro, 1 cycle | 79 | 81 | 81 | 81 |
| All scenery, spawn, 2 cycles | 81 | 82 | 81 | 81 |

All 94 load, unload and exit with 0 on both widths. Before, three levels crashed on x64: `pan_starwars_bridge`, `sha_city_lowerlimbclinic` and `sha_tym_lab_admin`. The other units that are not counted have an empty picture, see below. One more is empty now because the player's body, the only thing to see, is hidden.

All pictures of the first run are the same on both widths. In the second, 186 of 188 are. Those of `dlc_cargo_ext` differ in 3 bytes by 1. The second run drew 121,716 scenery references per width. The largest level is Sarif HQ, with a peak of 1,132 MiB on x64 and 836 MiB on Win32. The 632 scenario units, loaded alone with `--kinds scenario`, also load, unload and exit with 0, with the same pictures on both widths. 125 of them show nothing.

The pictures of all 94 units were looked at. They show lit and textured places that look like the game, but were not compared with retail.

### Fixed

* **Wrong pointers on x64.** A shader library reported a buffer as large as its section, but the object is much smaller. Addresses in the memory behind it were then taken for parts of the library, and models came out without segments. This was the cause of two crashes, which came and went. Libraries hold no pointers (5,378 checked), so they no longer report a buffer.
* **DX9 data loaded too.** Choosing the language dropped the bit that selects the DX11 sections, so each of the 94 units also loaded its DX9 materials and shaders. The language now keeps the bits of the renderer.
* **Out of frame memory on x64.** The list of what to draw has a fixed size of 3 MiB, and holds mostly pointers. All scenery of `sha_tym_lab_admin` needs 3.6 MiB on x64. x64 now has 6 MiB. Win32 keeps the 3 MiB of the exe, of which 96% were used at most. Nothing handles the case that it is full.
* **Colored boxes.** Effects, volumes and markers (flag 80000 of the object) have a box as their model, which is only for the editor. Retail gives them no scene flags (0x60BCBB) and skips them (0x5C46B5). They hid much of the picture in at least 12 levels. Placed objects with a startup particle effect use the particle renderer while their editor boxes remain hidden. See [effects of objects](GAMEPLAY.md#effects-of-objects).

* **Missing lights.** Cone lights were culled with the size of a box, so they went out while their light was in view, for example on the wall that `sha_tym_lab_admin` starts with. The culling volume now has the size that is drawn.

Tests: `dx11_draw` for the libraries, frame memory, boxes and lights, `sound_layout` for the language, and `tests/level_runs.py` for the runner with damaged files. The last is part of the tools build (`cmake -S tools`).

### Units with an empty picture

They load, draw and unload without errors. From these views there is nothing to see:

* Eight of the masters: `det_fema_masterunit`, `det_sam__masterunit`, `dlc_masterunit`, `pan__masterunit`, `pic__masterunit`, `sha_city__masterunit`, `sha_tym__masterunit` and `sin_omega__masterunit`. They have objects, but no scenery. From the first intro also `det_city__masterunit`, while `pic__masterunit` shows something.
* `pic_background` only has a tiny terrain at 0,0,0.
* `sha_city_port_background`, `sha_city_lowermemorialfake` and `sha_tym_penthouse_background` lie far away. They show up from 545647,770000,250000,180, from -12009,97000,-5000 and from 92844,-100000,10600,180. The viewer draws up to 100,000 units, and parts of the port are farther away. The last one shows a pillar in flat yellow. Why is unknown.
* `pan_elevator_machinery` from the first intro, and `sha_tym_elevator_floof_a` from the spawn. The latter is only two rails of the shaft, visible from 39111,40000,30000,0.

### Glow at the edge of the view

Coronas are culled by the box of their model, although their billboards reach farther. A glow can go out while its edge is still in view. With and without culling, 16 of 94 pictures from the spawn differ, mostly in a few hundred bytes by less than 20 of 255. Only `det_sam__background` differs clearly. The bounds that retail uses are not known yet.

### Scenery without a mesh

8,340 IMF references have no file name in the game data, 99 of them in Sarif HQ. That is why it reports 7,666 of 7,765. All 120,754 with a name have a mesh.

### The two known levels

With the default settings, two cycles, four runs per width before and after: the pictures of `dlc_cargo_sas_hangar` are the same as before. Those of `det_sarifhq_rail_tutorial` differ from before because two blue boxes are gone, which hid a person and a desk. The numbers of instances, DRMs and geometry ranges did not change. Private memory with the level loaded is 9 to 45 MB lower. The second Sarif HQ picture still comes out differently in some runs, as before.

### Checks

* CTest passed 37 of 37 on x64 and 39 of 39 on Win32. Tools build: 9 of 9 on x64.
* AddressSanitizer, MSVC 19.44 Release, both widths: configured standalone tests with `/EHsc /fsanitize=address /Zi` for C++, `/fsanitize=address /Zi` for C, and `/DEBUG /INCREMENTAL:NO` for linking. `ctest --test-dir <build-dir> -R '^(sound_layout|dx11_draw)$' --output-on-failure` passed 2/2 on x64 and 2/2 on Win32. The DX11 readback used the local graphics device; it does not establish engine integration.
* A missing generated-DTP include directory initially kept the new `dx11_draw` fixture from compiling. The test target's include path was fixed, and its mock `Instance` is now constructed before use. The full standalone suites passed 37/37 x64 and 39/39 Win32; the DX11 probe passed again on both widths, including AddressSanitizer. Both engine targets linked. A fresh runner check of `pan_starwars_bridge`, `sha_city_lowerlimbclinic` and `sha_tym_lab_admin` loaded, drew and unloaded all three on both widths, with matching paired captures.
* Again after merging it with the animation, collision and script work, on 2026-12-31: 38/38 on x64 and 40/40 on Win32, 35/35 and 37/37 of the standalone tests under AddressSanitizer, and 4/4 of the runner's own tests. With scenery from the first intro, one cycle, all 94 units loaded, unloaded and exited with 0 on both widths, with the same pictures on both. 82 drew something, now also `pan_elevator_machinery`. Two cycles of the hangar, Sarif HQ and det_city_sarif and eight menu modes passed as well. The run with all scenery from the spawn was not repeated.
* Not run: Rust, GNU, Linux, FMOD, and travelling between levels.

## Scenery in automatic runs

Since 2026-12-29, runs with `ICARUS_SCENE_CYCLES` or `ICARUS_SCENE_SMOKE` leave the range of visible IMFs at 0, so they neither load nor draw static scenery and report 0/7765 meshes for Sarif HQ. The interactive viewer shows all of it. With the range opened by a temporary change on 2026-12-30, one cycle of Sarif HQ loaded 7,666 of 7,765 meshes and drew the same frame on both widths. Equal frames in the usual runs say nothing about scenery. `ICARUS_SCENE_SCENERY` above opens it.

## Memory across scene reloads

Repeated loads leaked engine memory, about 0.4 MB per hangar cycle on x64. A heap trace of six cycles assigned each surviving block to its allocation stack. The engine now frees what it owns, and the same trace finds no surviving block that engine code allocated for itself. The process heap holds 175–179 MB after each unload instead of growing.

Fixed owners:

* The garbage collector stopped after one object, because the time check mixed 64-bit and 32-bit ticks. Its free list and reused mark bits are fixed, and GCPtr releases its reference.
* ScriptSection counts references and frees scripts on both widths. Script types count their loads, so objects can keep a type past its unload. PackageBinaryLoader::RemoveLink is implemented.
* Instances, user data, uber objects, the player and AnimFragmentNode free what they allocate.
* Sound markers end their sounds immediately on unload. Plexes without an implementation delete themselves instead of being dropped.

Defects found while checking:

* RangeAllocator::SplitIntoPages wrote the page boundary link into a free block and cut the free list whenever geometry crossed into a new 10 MB page. AddressSanitizer reported a use after free when Sarif HQ unloaded. The mistake predates the scene work. Sarif HQ now stays at seven vertex pages for four loads, where the second load used to need nine.
* PCDX11StreamDeclCache copied a quarter of the constant vertex attributes. The rest was uninitialized heap memory that reached the shaders. The visible difference in the hangar was at most 2 of 255 levels.
* The render clock had no initial value.

New tests are tests/gc.cpp (`garbage_collection`) and tests/ranges.cpp (`range_allocator`). The latter checks the block and free lists after every step of 200 random sequences. Both fail with the previous code. The script, sound and animation tests now also cover unload.

Verified on 2026-12-29 with MSVC RelWithDebInfo, Rust off, miniaudio:

* CTest passed 24/24 x64 and 26/26 Win32. The seven focused tests passed under AddressSanitizer on both widths (`ctest -R 'garbage|range|^(script|anim|sound|level|intro)_layout$'`).
* Hangar, 12 cycles, and Sarif HQ, 4 cycles, exited with 0. Every frame matched between the widths, and the first frames match those from before the changes. Each unload returned to 161 DRMs, no instances and four ranges per pool.
* The engine built with `/fsanitize=address` ran 4 hangar and 2 Sarif HQ cycles on both widths without a report, and drew the same frames as the normal builds. Win32 needs `ASAN_OPTIONS=quarantine_size_mb=8:malloc_context_size=2` for Sarif HQ, otherwise it runs out of address space.

Private memory in KiB, before loading, after the first unload and after the last:

| Scene | x64 | Win32 |
| --- | --- | --- |
| Hangar, 12 cycles | 224,616 / 304,020 / 388,000 | 169,576 / 231,228 / 290,240 |
| Sarif HQ, 4 cycles | 224,476 / 543,112 / 603,340 | 169,488 / 344,372 / 418,608 |

Private memory still rises over the first cycles. A 36-cycle hangar run, made before the last three fixes, levelled off after about nine cycles and then alternated between two plateaus roughly 100 MB apart. The blocks left in the heap trace were allocated inside d3d11, the NVIDIA driver and overlay DLLs. That the driver delays its frees is an assumption, and COM reference counts were not checked. Rust on, GNU and Linux builds were not run for this change.

Found and left unchanged:

* The garbage collector is never destroyed at shutdown.

Ninja ignores headers whose path contains "Program Files". In a checkout below the Steam folder, incremental builds do not notice header edits and can link mixed class layouts. Build with `cmake --build $build --clean-first` after a header change, or configure through a directory junction outside Program Files. `ninja -t deps <object>` shows `#deps 0` when this applies.

## Direct scene launch and repeat-load measurements

`dxhr.exe --scene <unit-name>` loads the unit and its static objects, places the camera at the player spawn where the unit starts or the first intro, and keeps the viewer open. The filesystem queues the static object requests before draining them. Launch from the build directory with `BIGFILE` set to the installed archive. Windows and Linux share the argument parser. Only Windows MSVC Win32 and x64 were run here.

The Cargo SAS Hangar (`dlc_cargo_sas_hangar`, unit 120) loaded six times on each width. Both builds reported 41 instances, 15 with active animation graphs, two active sound marker handles, and available meshes for one of two IMF references. Sarif HQ loaded twice per width with 2,639 instances, 246 with active animation graphs, one active sound marker handle, and available meshes for 7,666 of 7,765 IMF references. The 624×441 RGB captures matched byte for byte between Win32 and x64 for all eight corresponding frames. Both runs for both scenes exited with status 0. The comparison used miniaudio on both widths. Sound handles were counted in the engine, and audible output was not evaluated.

The hangar exposed a real unrelocated `CALLU` binding. The native script converter preserves it without dereferencing it as a function. Unload now releases owned terrain and static buffer ranges, instance matrices, matrix state and animation graphs and poses. The range allocator merges a freed range into the free neighbor on its right. The DX11 resource fixture checks reuse and verifies that the vertex and index allocation counts return to baseline.

Each unload in both scenes returned to 161 cached DRMs, zero scene instances and four live ranges in each static buffer pool. In the hangar, each pool stayed at one allocated page throughout all six cycles. Sarif HQ used seven vertex pages on the first load and nine on the second. The pools retain their allocated pages. Hangar private memory in KiB was 169,544 before loading, 232,988 after the first unload and 275,612 after the sixth on Win32. The corresponding x64 figures were 224,832, 305,800 and 356,800. Those process measurements include the runtime, allocator and graphics driver. They show retained commit across cycles. The entry above attributes and fixes the part owned by the engine.

Use the Win32 and x64 RelWithDebInfo CMake builds below with Rust off. `cmake --build $build -j 10` and `ctest --test-dir $build --output-on-failure` passed 24/24 Win32 and 22/22 x64. With the standalone MSVC AddressSanitizer flags in NATIVE_DATA.md (Previous queue milestone), built `script_checks anim_checks level_checks` and ran `ctest --test-dir $asanBuild -R '^(script|anim|level)_layout$' --output-on-failure`. All three passed on both widths.

```powershell
# Set BIGFILE to the installed Director's Cut BIGFILE.000 before launch.
$env:ICARUS_AUDIO = 'miniaudio'
$env:ICARUS_SCENE_CYCLES = '6'
$env:ICARUS_SCENE_CAPTURE = Join-Path $build 'hangar'
Start-Process -FilePath (Join-Path $build 'dxhr.exe') -ArgumentList '--scene','dlc_cargo_sas_hangar' -WorkingDirectory $build -RedirectStandardOutput (Join-Path $build 'hangar.out') -RedirectStandardError (Join-Path $build 'hangar.err') -Wait
```

For Sarif HQ set the cycle count to two and replace the unit name and capture prefix. The smoke mode captures the fifth frame of each load with the ImGui overlay disabled. It prints the DRM, instance, geometry pool and process memory counts at load and unload. Clear `ICARUS_SCENE_CYCLES`, `ICARUS_SCENE_SMOKE` and `ICARUS_SCENE_CAPTURE` for interactive viewing.

## Windows x64 engine and installed scene

The normal Windows MSVC x64 target now uses native resources and the full resolver registry. The Win32 target still uses four-byte in-place relocations. Relocation IDs are read from the validated file buffer because some handlers expose a wrapper or have already consumed the payload. The asset run also identified a packed scene symbol table with offsets into a string pool, and a script header prototype used by the Scaleform loader.

Typed DTP accessors now cover logic inputs, pickups, objectives and missions, intermediate meshes, and the inspector’s emails, keycodes and television records. The DTP handler tracks each live record for lazy conversion and retires cached values that borrow runtime objects when their source record unloads. The object and level loaders convert uber object properties and intro data. Modular-human render references and the decompiler’s sound, action and music initializers are converted as well. Conditional email entry layout, unknown native script initializers, and unused fields flagged in earlier entries remain unverified. Only the script header’s first prototype is used by the engine and converted through that header slot.

The Sarif HQ rail tutorial was loaded twice on both widths. Each load reported unit 114, 2,467 intros and 7,765 IMF references. All 138 startup pickup records were available on each build. Both executables returned 0 after unloading the second scene. The capture uses the first intro as a fixed camera, the fifth frame after each load, the default IMF display range and no ImGui overlay. Both 624×441 RGB captures matched byte for byte between architectures on the final run. An earlier run differed in one pixel on the first load and three after reload, each by at most one RGB channel level. These were smoke runs through the engine’s existing DX11 path. They did not draw every IMF reference, audit all game assets, or measure gameplay, audio fidelity or whole-engine leaks.

Configure from the repository root in separate MSVC x86 and x64 compiler environments with Windows SDK 10.0.26100.0. Used MSVC 19.44.35229, Ninja, Rust off and both test options enabled:

```powershell
cmake -S . -B $build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl -DICARUS_TESTS=ON -DICARUS_DX11_PROBE=ON
cmake --build $build -j 10
ctest --test-dir $build --output-on-failure
# Set BIGFILE to the installed Director's Cut BIGFILE.000 before launch.
$env:ICARUS_AUDIO = 'miniaudio'
$env:ICARUS_SCENE_SMOKE = 'det_sarifhq_rail_tutorial'
$env:ICARUS_SCENE_CAPTURE = Join-Path $build 'scene'
Start-Process -FilePath (Join-Path $build 'dxhr.exe') -WorkingDirectory $build -Wait
```

CTest passed 24/24 Win32 and 22/22 x64, including all three DX11 probes. Focused MSVC AddressSanitizer tests passed 6/6 on each width. Used a separate standalone Release build with the `ic-qasan` flags in NATIVE_DATA.md, built `dtp_checks intro_checks script_checks level_checks scene_checks resource_checks`, and ran `ctest --test-dir $build -R '^(dtp|intro|script|level|scene|resource)_layout$' --output-on-failure`. Startup and scene runs used the non-sanitized builds. Captures and archive files stay outside Git.

## First Win32 startup with installed assets

The MSVC Win32 Release reference opened the local Director’s Cut archive and initially rejected 11 startup DRMs, including `globaldatabase.drm` and `globalplayerinfo.drm`. Each contained a relocation targeting the exact end of a payload. `DRMReader.h` now accepts these addresses and still rejects targets beyond the payload and writes outside the source slot. `SectionRecord::locateOwn` still requires an address inside the payload. `resource_layout` covers both local and cross-section end addresses and the first offset beyond each end.

After rebuilding `dxhr`, the same archive run loaded the startup databases and reached `spinnyCube` and shader library loading. The hidden process was stopped after a ten-second smoke test. Scene output, clean shutdown, and asset-backed x64 execution remain unverified.

Verification used MSVC 19.44.35229, Windows SDK 10.0.26100.0, Ninja, Release, Rust off and DX11 probes on. Configured Win32 with `cmake -S . -B <win32> -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl -DICARUS_TESTS=ON -DICARUS_DX11_PROBE=ON` and x64 with the same flags and `-S tests -B <x64>` in the matching compiler environments. `cmake --build <dir> -j 8` and `ctest --test-dir <dir> --output-on-failure` passed 23/23 on Win32 and 21/21 on x64. Explicitly rebuilt the engine’s `ResolveReceiver.cpp` before the asset rerun because Ninja had recorded zero header dependencies for the existing object. Set `BIGFILE` to the installed `BIGFILE.000` and launched `dxhr.exe` from its build directory. The GNU x64 DX11 suite hit an `ar` response-file error with the apostrophe in the checkout path. The MSVC runs included all three DX11 probes; no new sanitizer run was made.

Next, establish a repeatable scene and clean shutdown on Win32. For x64, migrate the remaining DTP and embedded consumers listed in NATIVE_DATA.md. `ResolveReceiver.cpp` also limits native loads to registered section types 0, 7 and 11. Verify the production registry with the native storage policy before enabling the full x64 CMake target and lifting the engine guard.

Working directory is the checkout root. Initial main at 5307a3896c45cbd9b518e823a8c103838315f9e3 had untracked AGENTS.md and PROMPT.md only. No earlier handoff. See docs/AUDIT.md, ARCHITECTURE.md, RENDERER.md, PORTABILITY.md and ROADMAP.md.
