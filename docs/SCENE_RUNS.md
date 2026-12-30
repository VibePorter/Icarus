# Running installed scenes

Commands, comparisons between Win32 and x64, and memory across reloads. The newest section is first. Test counts are those of the day a section was written.

## Scenery in automatic runs

Since 2026-12-29, runs with `ICARUS_SCENE_CYCLES` or `ICARUS_SCENE_SMOKE` leave the range of visible IMFs at 0, so they neither load nor draw static scenery and report 0/7765 meshes for Sarif HQ. The interactive viewer shows all of it. With the range opened by a temporary change on 2026-12-30, one cycle of Sarif HQ loaded 7,666 of 7,765 meshes and drew the same frame on both widths. Equal frames in the usual runs say nothing about scenery.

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
