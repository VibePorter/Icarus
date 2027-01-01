# Icarus repository instructions

Icarus modernizes the CDC engine incrementally. Read README.md and any current NEXT_STEPS.md before starting work. PROMPT.md contains the kickoff plan. Follow the current task and resume from verified progress.

## Preserve the reference

- Inspect Git status and the affected files first. Preserve unrelated edits, upstream attribution and working behavior.
- Keep the C++ and DX11 reference paths runnable while validating replacements. Make changes small and independently testable.
- Document stubs and missing behavior explicitly. Never silently substitute fabricated results.
- Keep proprietary game assets, local installation paths, build products and captures out of commits. Use original synthetic fixtures for portable tests.

## Rust and C++ boundaries

- Use stable Rust, Cargo and CMake. Preserve MSVC compatibility. Evaluate Clang, LTO and PGO with repeatable builds. Keep FTLC experimental and Blood outside the production runtime.
- Prefer narrow, batched C ABI calls. Consider cxx where it simplifies ownership. Match architecture, calling conventions and layouts across the boundary.
- Specify buffer lengths, lifetimes, thread safety, error handling and which side frees memory. Keep panics and C++ exceptions inside their respective languages. Document unsafe invariants.
- Keep on-disk layouts independent of native pointer width. Test offsets, bounds and alignment. Preserve x86 behavior during x64 migration.
- Select migrations using profiling or concrete correctness needs. Compare against the C++ implementation. Favor contiguous data, SIMD-friendly loops and minimal allocation or virtual dispatch in measured hot paths.

## Rebuilding behavior of retail

Work in this order for each piece of behavior:

1. **Look it up** with [tools/research](tools/research/README.md), starting with its `lookup.py`. Read the function and its callers in retail, and the shipped data it uses. Check floating point, argument order and signs in the disassembly, as decompilers get them wrong.
2. **Build it.** Keep calculations in small functions without engine dependencies. Put the retail address in a comment.
3. **Test it** with synthetic inputs, including malformed ones.
4. **Compare it with retail** before the commit if it is a calculation with clear inputs and results: geometry, curves, timing, random choices, conversions. Every difference is fixed or explained. A fix gets a synthetic test that fails without it. [docs/COMPARE.md](docs/COMPARE.md) says how, and what does not fit.
5. **Try it in the game.** Joining code, choices of our own, and anything seen or heard need this. Say what to look for and which console lines show it.

Mark each finding in the docs as guess, read, compared with retail, or seen in the running game. Passing tests of our own only show that the code does what we understood. If a comparison fits but was not done, list the function in docs/COMPARE.md. The executable, decompiled code and recorded results stay in a private workspace outside of the repository.

## Graphics and platform portability

- Keep shared engine types independent of Vulkan, DX11 and platform headers. Use explicit ownership, synchronization and capability checks.
- Use ash for native Vulkan without a DXVK runtime dependency. Keep the existing Linux reference path available until its replacement is validated.
- Validate new rendering paths with synthetic scenes, validation layers and reference captures where available.
- Allow a separate deko3d backend. Keep shader formats, device handles and platform synchronization behind backend interfaces. Avoid assuming desktop features on Switch.
- Design for ARM64, configurable worker counts, unified memory, bandwidth limits and adjustable memory budgets. Provide portable fallbacks for architecture-specific optimizations.

## Verification and continuity

- Start with focused tests for the changed subsystem. Configure standalone tests with `cmake -S tests -B <build-dir>`, build with `cmake --build <build-dir>`, and run `ctest --test-dir <build-dir> --output-on-failure`. Use `-R <test-name>` for focused checks.
- For resource and portability changes, exercise x86 reference builds and x64 standalone tests where available. Test Rust enabled and disabled when touching the integration. Cover malformed inputs, null versus missing references, shared ownership and unload/reload.
- Run AddressSanitizer for relevant C/C++ resource changes where supported. Record the compiler, architecture, flags and skipped tests. Keep graphics hardware tests separate from non-graphics sanitizer runs.
- For Rust changes run formatting checks, tests and Clippy where available. Exercise the C++ caller for ABI changes.
- For rendering changes, run available DX11 and Vulkan probes and compare readback. Enable Vulkan validation when installed. Standalone probes do not establish engine integration or Switch support.
- Validate resource changes against locally owned Director's Cut assets when available. Record missing assets or hardware as unverified.
- Run the full available suite before completing a milestone. Record exact commands and results in the topic file under docs/ (docs/README.md lists them). Keep benchmarks separate from correctness tests and compare equivalent release workloads.
- Compare equivalent workloads, hardware and optimized build settings. Report CPU and GPU costs separately. Distinguish measured improvements from hypotheses.
- Record failures, skipped checks and their reasons. Continue independent work when one path is blocked.
- Keep docs and NEXT_STEPS.md current after development milestones. docs/STATUS.md says what works and what is missing, docs/ROADMAP.md has the plans. NEXT_STEPS.md holds only open problems and what comes next, on about a page. Everything else goes in the topic file. Summarize changed files, commands, results, blockers and next steps. Never claim a platform works without testing it.