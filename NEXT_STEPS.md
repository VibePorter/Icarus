# Icarus handoff — 2026-12-29

Working directory is the checkout root. Initial main at 5307a3896c45cbd9b518e823a8c103838315f9e3 had untracked AGENTS.md and PROMPT.md only. No earlier handoff. See docs/AUDIT.md, ARCHITECTURE.md, RENDERER.md, PORTABILITY.md and ROADMAP.md.

## Native models

The x64 test build now converts each dtp::Model referenced by an object, with its segment lists and bone map header. ObjectSection owns the results and converts a model referenced twice once. Segment counts, bone counts and block sizes are checked. x86 still overlays the payload and does not check them.

Verified on 2026-12-29 with the same matrix and commands as below: 7/7 CTests on MSVC Win32 Rust off and on, MSVC x64 Rust on and GNU x64 Rust off, 6/6 under AddressSanitizer on x86 and x64. Both engine binaries reached the missing BIGFILE diagnostic. tests/object.cpp compares fields and segments on both widths and covers five malformed models, an unknown pointer, a model without a segment list and a repeated model.

Known limits, native build only:

* The nine untyped Model pointers (serialized at 0, 10, 14, 18, 2C, 44, 48, 4C and 50) have no users and are omitted and logged when present.
* renderMesh is a runtime object. Tests use a stand-in address because no native render resource handler exists yet.
* Bone map entries, HInfo and animations are borrowed serialized bytes. HInfo has no definition in the tree.
* oldNumSegments is checked against oldSegmentList even when a segment list replaces it. Confirm with real assets that this is not too strict.

Next independent test: audit RenderResourceSection and the render mesh headers for serialized pointers, then build a synthetic mesh fixture that needs no device. Material, script and animation sections also remain.

## Native object base data

The x64 test build now converts dtp::ObjectBaseData into a native structure owned by ObjectSection. Scalars are copied in runs whose lengths are checked at compile time. The sound, animation graph and hosted animation graph arrays become native arrays. Object and base data share one model table. Oversized or unreachable arrays reject the resource there. x86 still overlays the payload and does not check these three arrays.

Work continues on branch native-resources. 192c0f1 holds everything up to the previous section.

Verified on 2026-12-29 with the same matrix and commands as below: 7/7 CTests on MSVC Win32 Rust off and on, MSVC x64 Rust on and GNU x64 Rust off, 6/6 under AddressSanitizer on x86 and x64. Both engine binaries reached the missing BIGFILE diagnostic. tests/object.cpp checks the converter's offsets against the x86 layout at compile time, compares field values on both widths and covers null array elements and oversized counts.

Known limits, native build only:

* animationsC4 (serialized at 0xC4, unknown length, no users) is omitted and logged when present. So is an Object field 0x54 that points to a different block.
* SoundPlex and AnimStateGraph targets are still serialized bytes. Including soundplex.h or animationstategraph.h in an x64 build fails a static_assert. TuneDataPtr is untyped, so casts of it are not guarded.

## References into dependencies

The native build now constructs objects whose base data or model table lives in a direct or indirect dependency. ResolveReceiver links each new SectionRecord to its dependencies' records, and SectionRecord::locate searches its own sections first, then those. The parent holds references to its dependencies until after its record is released, so the borrowed records stay valid. x86 uses the same lookup, so dependency blocks are now bounds checked there too.

A reference into a loaded resource that is not a dependency is still refused in the native build, because nothing keeps that memory alive. x86 still accepts it, as before.

Verified on 2026-12-29 with the same matrix and commands as the next section: 7/7 CTests on MSVC Win32 Rust off and on, MSVC x64 Rust on and GNU x64 Rust off, 6/6 under AddressSanitizer on x86 and x64. Both engine binaries reached the missing BIGFILE diagnostic. New cases in tests/object.cpp: direct dependency, diamond through two intermediates, dependency requester leaving first, malformed dependency block and unrelated resource. No asset or load time results.

## Object construction

ObjectSection now constructs through a checked view of its DTP reference (cdcResource/ObjectData.h) on both widths. In the native test build it converts the 0x8C-byte payload into a separate native Object and builds a native model pointer table. The x86 engine still overlays the payload. Slot bookkeeping moved unchanged from ObjectManager.cpp to cdcObjects/ObjectTracker.cpp so tests can link it, apart from the lifetime fixes below.

Behavior changes in the x86 engine, none exercised with game assets:

* An object is freed when its last owning record releases it. Before, releasing the requesting ResolveObject freed it even while another DRM held it, or the first release did when nothing had requested it.
* Cancelling a request clears the tracker's ResolveObject pointer in every state and frees the slot only if no data arrived. The old condition left a dangling pointer for pending requests and orphaned loaded objects. Failed requests drop the tracker's reference.
* An unresolved DTP reference (filtered target or no relocation) becomes null. Before, the raw word was used as an address.
* Base data shorter than 0x130 bytes, model or animation arrays past the end of their section and more than 65535 animations now fail the whole resource. Payloads too short to hold trackerID are skipped as rejected sections.

Verified on 2026-12-29: 7/7 CTests on MSVC Win32 Release with Rust off and on (inside the engine build), MSVC x64 standalone with Rust on and Zig GNU x64 standalone with Rust off. MSVC AddressSanitizer passed 6/6 on x86 and x64 without the DX11 probe. Both engine binaries exited 1 at the missing BIGFILE diagnostic. Rust sources did not change, so cargo test, fmt and Clippy were not rerun. The Vulkan probe was not rerun.

tests/object.cpp builds DRM bytes independently of the engine layout. It compares the reader under both storage policies in the x86 binary, for fresh and cached blocks, and covers missing, null, filtered, shifted and truncated references, count overflow, scalar fields around every widened pointer, two owners released in either order, three cancellation orders and a failed request. requestObject itself is mirrored in the test because ObjectManager.cpp needs the UI and game shell.

Slot tables, 1,024,000 fixups over 256 sections and 16 MiB of payload, retained heap bytes per slot: x64 21.62 before and 16.04 after sizing each table once, x86 16.21 before and 12.03 after. Each serialized slot is 4 bytes, so this fixture (one word in four a pointer) costs about 98% of the payload on x64 and 73% on x86. Real pointer density is unknown. Load times were too noisy to compare (identical binaries ranged from 72 to 197 ms). Repeat timing on an idle machine. Run slot_storage from the build tree. It is not a CTest.

Run after the environment setup below, once per tree. Trees can build and test concurrently.

~~~powershell
cmake --build $dir -j 3
ctest --test-dir $dir -j 3 --output-on-failure
~~~

The sanitizer trees also need the matching bin/Hostx64/x86 or x64 directory on PATH, otherwise tests exit with 0xc0000135.

Known limits:

* A shared object keeps pointers resolved by its first owner. If those point to generic sections, which are allocated per record, they dangle once that owner goes. Both widths. Unknown whether real assets do this.
* Native Object omits the pointer table at 0x1C (unknown length) and logs when one is present.
* Other requesters' references to an asynchronously failed ResolveObject still leak.

## Native resource consumers

The production queue now runs in the standalone x64 test executable with ICARUS_NATIVE_RESOURCES defined only on queue_checks. It uses GenericSection and DTPDataSection. Resolve.cpp retains an unconditional x86 guard for the complete engine. The Win32 builds still write four-byte slots. Both use the same ResolveObject accessors. See docs/PORTABILITY.md.

Verified 6/6 CTests in MSVC Win32 Release with Rust off and on, MSVC x64 standalone with Rust on, and Zig GNU x64 standalone with Rust off. MSVC AddressSanitizer passed 5/5 non-graphics tests on each width. Both engine binaries launched to the missing BIGFILE diagnostic. The game database and ImGui callers compiled but could not be exercised in a scene. No runtime speed claim. Zig x64 with Rust on hit duplicate ___chkstk_ms in compiler_rt and Rust compiler_builtins when linking the expanded queue. Use MSVC for the tested Rust-enabled x64 path.

Run from the checkout root after setting up the temporary MSVC environment below. For x64 the matching Tools.HostX64.TargetX64, English resources, CRT.x64 desktop and store, and ASAN.X64 packages came from the same VS catalog and Microsoft.Windows.SDK.CPP.x64 10.0.26100.8249 from NuGet. Alternatively use the x64 Native Tools prompt with Ninja and Rust on PATH and omit the temporary PATH and LIB overrides.

~~~powershell
$env:PATH="$vc/bin/Hostx64/x64;$env:PATH"
$env:LIB="$vc/lib/x64;$sdk/um/x64;$sdk/ucrt/x64"
$dir="$env:TEMP/ic-msnative"
cmake -S tests -B $dir -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl -DICARUS_RUST=ON -DICARUS_DX11_PROBE=ON
cmake --build $dir -j 6
ctest --test-dir $dir --output-on-failure
~~~

For x64 sanitizer checks use the AddressSanitizer commands below with ic-asan64, build all targets and run CTest without the name filter. The x86 sanitizer directory is ic-qasan.

The linked-file fixture in tests/queue.cpp covers local, cross-section, domain ID, wrapped pointer and resolved-null slots. It checks untouched native payload bytes, duplicate generic IDs, both unload orders, a shared DTP target and rejected incompatible sizes. The count-prefixed ID list rejects pointer fields and oversized counts without modifying the caller's prior output.

The object audit planned here is recorded above. The rest of the game still requires x86.

## Previous queue milestone


The Release Win32 builds passed 6/6 CTests each with Rust OFF and ON. The standalone GNU x64 build passed 5/5, including GenericSection. resource_queue uses the x86 resolver and is gated by pointer width. Both engine binaries started and exited 1 requesting BIGFILE.000. No asset-backed timing or gameplay results.

tests/queue.cpp uses temporary DRM files, the real HackFileSystem, resolver, generic handler, relocation adapter and debug index. Test setup supplies the filesystem accessor, handler registry, path prefix and game callback. Coverage includes cancellation before drain, path reuse, shared cache entries, short reads, waiting for two dependencies, cancelling a waiting parent, child failure, a dependency cycle, missing input, missing parent at retry, malformed input and a callback releasing its own reference. tests/sections.cpp covers duplicate generic IDs, stale handles and out-of-range writes. The queue is single-threaded.

Run the Win32 environment setup below first. MSVC AddressSanitizer passed both focused tests. Use Release for CMake compiler probes because this temporary toolchain lacks the debug sanitizer library.

~~~powershell
$dir="$env:TEMP/ic-qasan"
cmake -S tests -B $dir -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release -DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl "-DCMAKE_CXX_FLAGS=/EHsc /fsanitize=address /Zi" "-DCMAKE_C_FLAGS=/fsanitize=address /Zi" "-DCMAKE_EXE_LINKER_FLAGS=/DEBUG /INCREMENTAL:NO"
cmake --build $dir -j 5 --target queue_checks section_checks
ctest --test-dir $dir -R 'resource_queue|section_lifetime' --output-on-failure
~~~

Generic and DTP integration results are recorded above. Pending work includes shutdown with undrained requests and auditing gameplay callers that assume successful creation.

## Section ownership and reload

Five CTests passed per configuration on MSVC Win32 Release with Rust off and on and standalone GNU Windows x64 with Rust on. Both Win32 executables reached the missing BIGFILE diagnostic. The commands below rebuild each tree with its respective toolchain. For a focused rerun use the existing build trees from the checkout root.

~~~powershell
foreach ($dir in "$env:TEMP/ic-win","$env:TEMP/ic-winrust","$env:TEMP/ic-loader64") {
    ctest --test-dir $dir -R section_lifetime -V
}
~~~

tests/sections.cpp drives the shared SectionRecord loader with mock ResolveSection handlers. It tests zero as a valid domain, rejected and filtered sections, missing handlers, cache sharing, all four supported relocation kinds, null versus absent slots, repeated clear, destruction, and reload at a different address. The x86 build also checks in-place writes and DRMIndex lookup after one of two owners retires. These checks cover synchronous section ownership. They do not prove asynchronous cancellation or production middleware cleanup.

Queue and generic handle work is recorded above.

## Resource decoder and relocation checks

The two Win32 Release engine builds linked. Four CTests passed per configuration on MSVC x86 Rust OFF and ON, and standalone Windows GNU x64 Rust ON. Use the Win32 commands below or rerun the existing build trees from the checkout root with the documented compiler environment. The standalone tests now need both C (bundled miniz) and C++.

~~~powershell
foreach ($dir in "$env:TEMP/ic-win","$env:TEMP/ic-winrust","$env:TEMP/ic-loader64") {
    ctest --test-dir $dir --output-on-failure
}
~~~

cdcResource/DRMReader.h and ResolveReceiver.cpp separate CDRM unpacking, DRM layout validation and x86 materialization. tests/resource.cpp covers actual miniz compression, bad chunk lengths, corrupt streams, every truncated prefix of the two fixtures, unaligned input, invalid sections, counts, dependency termination, patch limits, four-byte sentinels, target arithmetic overflow and simulated addresses above 4 GiB. See docs/PORTABILITY.md for the relocation inventory. No runtime speed claim. The plan allocates a record per fixup, so measure memory with large resources.

Compatibility assumptions still need licensed assets. Empty section tables, nonzero type 3 counts, offsets equal to the target length, empty CDRM chunks and unequal raw chunk lengths are rejected. Queued invalid resources now fail before registration. An empty result retries only when dependencies are outstanding. The separate synchronous helper still exits on file I/O failure.

The synthetic handler milestone is recorded above. Keep the pointer guard until native consumers can use the side table.

## Asset-independent archive rewrite

Use the Win32 commands below. Each configuration now runs five CTests. For the standalone x64 test use the GNU reproduction below with a fresh build directory and replace zig cc with zig c++ in the compiler wrapper to supply the standard library. Run CMake from the temporary directory with an absolute tests source path if the Zig compiler probe emits a file named "-".

The MSVC Win32 Release engine rebuilt and reached the missing asset message with Rust OFF and ON. All three CTests passed in each and on standalone GNU x64 with Rust ON. tests/loader.cpp exercises the production readIndex, pathCrc32, lookupEntry and request queue with temporary two-part files. Cases cover mixed case, lengths 0/1/255/256/4096, missing parts, truncated header and index, zero and excessive counts, unterminated prefix, unsorted keys, part overflow, duplicate language masks, missing last match, payload delivery and short reads. No game assets or rendered scene involved.

Median ns per 64-byte checksum from five 500,000-call batches in the Rust-enabled binaries, checksum 350a2110. MSVC x86 bit loop 352.75, C++ table 94.73, Rust table 103.91. GNU x64 bit loop 293.72, C++ table 92.97, Rust table 114.22. The default C++ implementation now uses the table. The original unsigned bit loop remains the oracle and ICARUS_RUST still selects Rust. No load-time or frame-time claim.

ArchiveFileSystem owns typed arrays and opens only referenced parts within the existing nine-part limit. HackFileSystem reports short reads as status 4. FileSystem::processUntil stops on failure. FSHelper_ReadFile returns null for missing optional IDs and reports and exits on a failed required read because its consumers assume success. Next test payload extent and offset arithmetic using compressed and uncompressed fixtures before tightening those rules. Verify real part sizes, masks, compression and reload requirements when assets are available.

## Current status — Win32 builds restored

Both Release x86 engines compiled and linked with MSVC 19.44.35219 and Ninja. Both launched and exited 1 with “specify path to BIGFILE.000 through BIGFILE environment variable”. Neither registry view of Steam App 238010 had an installation entry. The next engine test requires a licensed Director's Cut archive set. Set BIGFILE to its first part, run the reference first, record a fixed scene, camera, resolution, sync and load sequence, then repeat with Rust. Do not compare game timings until scene output agrees. No game frame or memory figures are available.

The VS generator still fails discovery. An isolated x86 toolchain is staged under TEMP, without changing either Visual Studio installation. For a permanent environment use an x86 Native Tools prompt with Windows SDK and Ninja and omit the temporary VC and SDK overrides. The temporary packages were extracted by ic-ms.py under TEMP from the installed VS 2022 catalog (14.44.17.14 Tools.HostX64.TargetX86 and English resources, CRT headers, x86 desktop and store libraries, hashes checked) and Microsoft.Windows.SDK.CPP plus .x86 10.0.26100.8249 NuGet packages. These tools are disposable and outside Git.

The original HEAD was exported with git archive into TEMP/ic-up. Windows tar skipped the Linux-only FMOD .so symlink. Ninja configured that tree, then cl failed with C3861 in game/LogicInput.cpp and C2397 in spinnycube.cpp. The working tree selects __assume(0) on MSVC and uses an unsigned all-ones sentinel. The existing WIN32 redefinition warning in cdcSound/Sample.h remains.

~~~powershell
$b="$env:TEMP/ic"
$vc="$b-ms/Contents/VC/Tools/MSVC/14.44.35207"
$sdk="$b-ms/c"
$inc="$sdk/Include/10.0.26100.0"
$env:PATH="$vc/bin/Hostx64/x86;$sdk/bin/10.0.26100.0/x64;$HOME/.cargo/bin;$env:TEMP/ictools/cmake/data/bin;$env:TEMP/ictools/bin;$env:PATH"
$env:INCLUDE="$vc/include;$inc/ucrt;$inc/shared;$inc/um;$inc/winrt"
$env:LIB="$vc/lib/x86;$sdk/um/x86;$sdk/ucrt/x86"
$env:RUSTUP_TOOLCHAIN="stable-x86_64-pc-windows-msvc"
foreach($mode in 'OFF','ON'){
  $dir=if($mode -eq 'OFF'){"$b-win"}else{"$b-winrust"}
  cmake -S . -B $dir -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl -DICARUS_TESTS=ON -DICARUS_DX11_PROBE=ON "-DICARUS_RUST=$mode"
  cmake --build $dir -j 6
  ctest --test-dir $dir -V
}
& "$b-win/dxhr.exe"
# After the reference run, repeat with "$b-winrust/dxhr.exe".
~~~

Both configurations passed both CTests. MSVC /O2 x86 synthetic CRC median over the same five batches below was 353.08 ns C++ bit loop and 103.81 ns Rust table (3.40x). This isolates the checksum only. The x64 GNU harness also passed both tests.

## Validated graphics probes

DX11 and native Vulkan passed near-only, far-only, both depth orders and half-alpha over blue. Sampled center and lower-left RGBA values were red, green, red, red and (128,0,128,255). Both background samples remained blue. Vulkan x64 Intel UHD 630 API 1.3 reported zero validation warnings and errors including teardown. The named layer is required by the command below. TEMP/ic-val/mingw64/bin contains the MSYS2 x86_64 validation layer 1.4.363.0, matching SPIRV-Tools, libgcc and libstdc++ 16.2.0. Use a matching installed Vulkan SDK layer if temporary files have expired.

~~~powershell
$env:VK_LAYER_PATH="$env:TEMP/ic-val/mingw64/bin"
$env:PATH="$env:VK_LAYER_PATH;$env:TEMP/ictools/mingw64/bin;$env:PATH"
$env:RUSTUP_TOOLCHAIN="stable-x86_64-pc-windows-gnu"
$env:CARGO_TARGET_DIR="$env:TEMP/ic-cargo"
Push-Location rust
cargo +stable fmt --all --check
cargo test --locked --workspace
cargo clippy --workspace --all-targets -- -D warnings
cargo run --locked -p icarus-vulkan -- --require-validation
Pop-Location
~~~

Rust checks passed. The archive comparison is recorded above. Graphics follow-up is a common pass description and optimal color attachment with staging readback. The probes remain independent of engine rendering.

## Historical kickoff record

### Original generator failure

Before source changes, CMake 4.5.2 failed configuration at project on line 27 with “could not find any instance of Visual Studio” for the command below. README names VS 2019, absent here. VS 2022 and 18 installations were visible to vswhere but only x64 host/target cl tools were found under VC/Tools and the usual Windows Kits/10/Lib directory was absent. No engine compile, link, execution or game timing. BIGFILE unset, Steam detection untested. Retry with VS 2022 Desktop C++ x86 tools and Windows SDK, then test the default reference before Rust. Use a fresh build directory per configuration.

~~~powershell
cmake -S . -B "$env:TEMP/ic-base" -G "Visual Studio 17 2022" -A Win32
cmake --build "$env:TEMP/ic-base" --config Release
# Set BIGFILE to a licensed Director's Cut BIGFILE.000 before launch.
& "$env:TEMP/ic-base/Release/dxhr.exe"
~~~

Next independent GPU test is to rerun the Vulkan command with Khronos validation installed, capture stderr through shutdown, then add overlapping depth and blend fixtures. Check docs/ROADMAP.md for pass criteria.

## Standalone reproduction on this machine

Installed user Rust 1.101.0 via rustup without modifying PATH. Temporary tools outside the checkout include pip cmake 4.5.2, ninja 1.13.2, ziglang 0.13.0 and MSYS2 x64 GNU binutils 2.47 with runtime DLLs. Temporary files can be evicted. Rust GNU host needs working GNU dlltool and as before the bundled tools. An initial substitute import generator produced a crashing binary. Rebuilding libloading and windows-sys using GNU binutils fixed it. Use a clean Cargo target directory if changing tools.

~~~powershell
$b="$env:TEMP/ic"
$env:PATH="$HOME/.cargo/bin;$env:TEMP/ictools/cmake/data/bin;$env:TEMP/ictools/mingw64/bin;$env:TEMP/ictools/bin;$env:TEMP/iczig/ziglang;$env:PATH"
$env:CARGO_TARGET_DIR="$b-cargo"
rustup target add --toolchain stable-x86_64-pc-windows-msvc i686-pc-windows-gnu x86_64-pc-windows-gnu i686-pc-windows-msvc
$env:RUSTUP_TOOLCHAIN="stable-x86_64-pc-windows-msvc"
'' | Set-Content "$b-empty.cpp"
$empty="$b-empty.cpp".Replace('\','/')
foreach($a in 'x86','x86_64'){
  Set-Content "$b-cc-$a.cmd" "@set args=%*`r`n@zig cc -target $a-windows-gnu %args:-Wl,-v=%"
  Set-Content "$b-$a.cmd" "@set args=%*`r`n@zig c++ -target $a-windows-gnu %args:-Wl,-v=%"
  $dir="$b-verify$a"
  foreach($on in 'OFF','ON'){
    cmake -S tests -B $dir -G Ninja "-DCMAKE_C_COMPILER=$b-cc-$a.cmd" "-DCMAKE_CXX_COMPILER=$b-$a.cmd" -DCMAKE_BUILD_TYPE=Release "-DCMAKE_CXX_STANDARD_LIBRARIES=" "-DCMAKE_EXE_LINKER_FLAGS=$empty" -DCMAKE_CXX_FLAGS=-fno-exceptions "-DICARUS_RUST=$on" -DICARUS_DX11_PROBE=ON
    cmake --build $dir
    ctest --test-dir $dir -V
  }
}
Push-Location rust
cargo +stable fmt --all --check
$env:RUSTUP_TOOLCHAIN="stable-x86_64-pc-windows-gnu"
cargo test --workspace --locked
cargo clippy --workspace --all-targets -- -D warnings
cargo run --locked -p icarus-vulkan
Pop-Location
~~~

Zig wrapper strips unsupported linker verbosity for ABI detection. Passing a blank translation unit at link avoids duplicate Zig and Rust stack probes. No exceptions needed by these standalone checks. Normal MSVC standalone alternative, unverified here, is cmake -S tests -B build-tests -A Win32 -DICARUS_RUST=ON -DICARUS_DX11_PROBE=ON followed by Release build and ctest -C Release. Use x64 separately. At root ICARUS_TESTS enables the harness, ICARUS_RUST selects Rust CRC for dxhr. Both default off. Optional ICARUS_TRACY requires a configured Tracy::TracyClient package and instruments benchmark batches only. Untested here.

## Results

* C++ fallback and Rust comparisons passed x86 and x64 CTest. Header fixture, known CRC, null and oversized rejection, lengths 0 through 4096 including unaligned binary data. Actual engine path wrapper and proprietary files were not exercised. Rust workspace tests (CRC and shader), formatting and strict Clippy passed.
* QPC elapsed time per 64-byte hash, median of five alternating batches of 500,000, deterministic seed 42, offsets 0 through 1023, checksum 350a2110. Intel CPU reported 2.10 GHz, Zig -O3 and Cargo release, no Tracy. Benchmark before adding the DX11 probe and -fno-exceptions. x86 C++ bit loop 340.66 ns vs Rust table 117.27 ns (2.91x). x64 306.59 vs 121.02 ns (2.53x). Includes FFI, excludes path folding, file reads and rendering. Algorithm and language both changed. No game speedup established. Peak working set sampled 400 ms into separate combined runs was 5,070,848 bytes x86 and 3,809,280 bytes x64. No allocation counter or GPU timestamps yet.
* DX11 hardware readback passed x86 and x64. Native ash x64 debug draw passed on Intel UHD Graphics 630 Vulkan 1.3 with four matching samples. Khronos layer unavailable, validation messages and leak checks outstanding. No engine Vulkan integration or ARM64 run.
