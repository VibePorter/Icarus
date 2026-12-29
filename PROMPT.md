# Icarus development kickoff

Work in the existing [cdcEngineDXHR](https://github.com/rrika/cdcEngineDXHR) checkout. Read AGENTS.md, README.md, current Git status and NEXT_STEPS.md if present. Resume verified work without repeating completed phases.

Improve runtime performance through incremental C++ modernization, selective Rust migration and a native Vulkan backend independent of DXVK. Preserve the DX11 reference path and plan for a future ARM64 Nintendo Switch backend.

## 0. Audit the repository

Trace the executable from its CMake target through startup, resource loading, rendering and shutdown. Check compiler requirements, Windows dependencies, middleware, threading, memory management, serialization, shader formats, material representation and 32-bit layout assumptions. Find stubs, TODOs, placeholders and hardcoded behavior. Separate code that runs from code merely present in the tree. Cite paths and symbols for findings.

Create or update these documents.

- `docs/AUDIT.md` tracks verified features, unknowns, incomplete subsystems and blockers.
- `docs/ARCHITECTURE.md` maps subsystem dependencies, ownership and proposed Rust boundaries.
- `docs/ROADMAP.md` gives milestones, dependencies and measurable acceptance criteria.
- `docs/PORTABILITY.md` records ABI, pointer width, alignment, platform and ARM64 constraints.
- `docs/RENDERER.md` traces DX11 calls, shader inputs, resource bindings and the native Vulkan plan.

## 1. Establish a baseline

Attempt the unmodified upstream build first. Use the documented Windows x86 configuration on Windows. Record revision, tools, commands, working directory, inputs and results. Distinguish configuration, compilation, linking and execution. If assets or tools are unavailable, record the exact blocker and continue independent work.

Add repeatable tests and optional Tracy instrumentation. Capture CPU and GPU timings, peak memory and allocation counts where possible. Record workloads and settings for fair comparisons.

## 2. Integrate Rust

Connect a stable Cargo workspace under `rust/` to CMake without breaking the original C++ build. Match the Rust target to the host executable ABI, including x86. Verify a C++ caller can link and exercise the Rust code.

Choose one small, independently testable subsystem using audit evidence. Keep its C++ reference and compare outputs on ordinary, boundary and invalid inputs. Benchmark equivalent release builds. Document what changed and retain a reproducible fallback.

Candidate crates under `rust/crates/` include `icarus-core`, `icarus-math`, `icarus-resource`, `icarus-jobs`, `icarus-render`, `icarus-vulkan` and `icarus-platform`. Create each as needed. Evaluate glam, Rayon and Criterion against measured requirements.

## 3. Start native Vulkan

Isolate the smallest useful rendering interface. Implement a Rust backend with ash that calls Vulkan directly. Keep DX11 selectable for comparison. Start with synthetic geometry and original test shaders. Clear a target, draw a triangle and verify output by readback or capture. Check validation messages and resource cleanup. Compare viewport, depth and blend behavior with the reference.

Plan explicit resource lifetimes, pipeline caching, descriptors, persistently mapped uploads, synchronization, configurable frames in flight and GPU timestamps. Evaluate Vulkan 1.3, dynamic rendering and synchronization2. Gate descriptor indexing, indirect drawing and async compute on capabilities and measured benefits.

## 4. Validate 64-bit portability

Track pointer truncation, integer casts, fixed offsets, alignment assumptions and uses of sizeof(void*). Separate fixed-width serialized fields from native pointers. Add layout assertions and fixture tests before changing representations. Validate x86 and x64 independently.

## 5. Prepare for Switch

Review the shared interfaces against a possible deko3d backend. Account for ARM64 NEON, unified memory, bandwidth, thread budgets and low-overhead submission. Document platform-specific gaps and what requires hardware verification.

## Execution and handoff

Proceed beyond planning. Attempt the audit, baseline, Cargo integration and first Rust subsystem in this session. Continue with the next achievable milestone. Update NEXT_STEPS.md with reproducible commands, results, unresolved blockers and the next concrete test. Report modified files, build and test status, measured performance changes and the next milestone.