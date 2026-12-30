# First builds and graphics probes

Toolchain setup, the first benchmarks and the standalone DX11 and Vulkan probes. Mostly history. The newest section is first. Test counts are those of the day a section was written.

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

Rust checks passed. The archive comparison is recorded in NATIVE_DATA.md. Graphics follow-up is a common pass description and optimal color attachment with staging readback. The probes remain independent of engine rendering.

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
