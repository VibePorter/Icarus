# Rendering paths

## Lights that change (2027-01-01)

A light can have an animation of its color and size and one of its direction (`game/LightAnimation.h`). Both are in the data of the light, at E4, each with a playback (loops, speed, offset, and how it goes from key to key) and keys. About 300 of the 1295 lights of the first level start with one. Before, they all stood still.

* Scripts start, stop and replace them on one light (`deferredlight`) or a group (`deferredobjgroup`), see [SCRIPTS](SCRIPTS.md). A replaced animation does not start one that was off, as in retail.
* Ours works the state out anew from the time, while retail remembers the last key. The formulas give the same, see [COMPARE](COMPARE.md).
* A light that turns is culled with a box around all of its positions. Retail turns the box in every frame (0x6EDE30).
* A light whose color or size is zero is not drawn.
* Not done: lens flares, the flash of weapons and the drawing of the inspector do not change with the animation.

Tests: `light_animations`, `dx11_draw` (the volume of a turning light), and the data in `intro_layout`, `level_layout` and `dtp_layout`. All four suites pass (x64 51, Win32 53, with AddressSanitizer 47 and 49; MSVC 19.44, RelWithDebInfo, Rust off). The first level ran for its 600 frames, and all 94 units of `tools/level_runs.py` load, unload and exit with 0 on both widths, 82 with a picture. The pictures are the same on both, apart from 5 bytes of `dlc_cargo_ext`. Nobody has looked at it in the game yet.

## Views out of a level (2026-12-31)

What is seen through windows is a level of its own, named `<something>_background`: the city, the sky dome and lights. For `det_sarifhq_rail_tutorial` it is `det_sarifhq_background`. Portals in the terrain of a level lead to it, and it uses the same coordinates.

* `STREAM_LoadBackgrounds` loads these with the level the player starts in, and they are unloaded with it. HACK: retail loads every level that a portal leads to when the player comes near, also those with rooms and people. Here the name decides, and distances and signals of portals are ignored.
* The far plane is the one of the level (`UnitData` 0x30) if that is further than the 100000 units used before. The city ends about 570000 units away.
* Cell groups have two more lists of terrains, called void and exterior in the source. Both are now drawn like the terrains of cells (0x5CA2F0). In the opening level the first one has missing parts of its rooms.
* The city is one terrain with about 7,300 pieces. Terrains of background levels are culled by their nodes, others are drawn whole as before.

Checks: `scene_layout` (both lists, empty, absent and malformed), `level_layout` (portals, repeated and missing names, unload) and `game_values` (doors) are part of CTest 46/46 x64 and 48/48 Win32, and AddressSanitizer 42/42 and 44/44, MSVC 19.44 RelWithDebInfo, Rust off. The engine was only compiled: nobody has seen the city yet, and neither its cost per frame nor the memory was measured.

Static DX11 trace under cdcRender. PCDX11DeviceManager.cpp obtains D3D11CreateDevice. game/Main.cpp passes the device and immediate context to spinnyCube. PCDX11ModelDrawable.cpp chooses PCDX11Material SetupDepthPass, SetupShadowPass, SetupBloomPass or SetupSinglePass and inspects materialBlob->dword18 bit 11 for double rendering. Preserve pass selection and stream declarations before translating pipeline keys. shaders/PCDX11Shader.h handles a 16-byte DXBCWrapper and raw bytecode. PCDX11VertexShader.cpp and PCDX11PixelShader.cpp create D3D shaders. DXBC cannot be passed directly as SPIR-V.

PCDX11StateManager.cpp binds VS/PS constant buffers, pixel resources, render targets, viewport, depth/stencil and blend state. Check its sky depth split separately. PCDX11Pool.cpp maps dynamic storage including WRITE_DISCARD. Model and immediate drawables issue DrawIndexed. spinnycube.cpp calls drawRenderLists and renderContext->present. PCDX11RenderContext.cpp forwards syncInterval to Present. ImGui_ImplDX11_RenderDrawData is another direct dependency.

## Reproducible first interface

Select the standalone executable. Each owns its API and exposes a process exit status for the same offscreen contract. No engine switch yet. tests/triangle.cpp compiles original HLSL using vertex ID. rust/crates/icarus-vulkan uses ash directly and Naga to turn triangle.wgsl into SPIR-V. No surface, DXVK, game shaders, descriptors or vertex buffers. The Vulkan probe requires a graphics queue, 1.3 dynamic rendering, linear RGBA8 color support and coherent host-visible image storage. It transitions undefined → color attachment → general, waits for completion and reads by subresource offset and row pitch. Guards unmap and release dependencies before device and instance teardown. DX11 copies to staging and maps for read.

Both use a 64 by 64 RGBA8 UNORM target, full viewport, depth range 0 to 1, D32 float cleared to 1, LESS with writes enabled, no culling and one sample. DX11 selects each triangle through a vertex constant buffer. Vulkan selects it by first vertex. The green far-only control catches a missing second primitive. Red at z 0.25 wins against green at 0.75 in both orders. Half-alpha red over opaque blue uses source alpha and inverse source alpha for RGB and one and inverse source alpha for alpha. The two interior samples (32,32) and (16,48) must match. Allow 127 or 128 in the blended red and blue channels. Background (0,0) and (16,16) stays blue. These four points check orientation and selected pixels, leaving full image equivalence open.

MSVC x86 and GNU x64 DX11 and GNU x64 Vulkan passed all five cases. Vulkan requires a blend-capable linear color format and optimal D32 attachment support. Each case recreates its resources. With --require-validation the probe fails if the layer is missing or if debug utils receives an error, including during teardown. The Intel UHD 630 run with Khronos 1.4.363.0 produced no warnings or errors. No engine scene has been compared.

## Primitive topology boundary

`cdcRender/RhiGeometry.h` defines the primitive topologies currently submitted by the engine. The immediate drawing path converts legacy flags and input counts into an API-neutral geometry description in `ImmediateGeometry.h`. DX11 converts the topology to its native constant at the input-assembler binding. Model, terrain, immediate and fullscreen drawing all use the same typed binding.

The geometry description preserves the existing source quad counts and the strip convention, where input count means vertices. An undersized strip has zero triangles. DX11 still owns quad index expansion and native targets. The existing pass ordering is preserved. Pass descriptions and the UI and video paths still need their own migration steps.

`render_geometry` exercises the portable count rules. `dx11_draw` checks the native topology transitions and the existing synthetic scene readback. MSVC built both games and passed 53 x64 tests and 55 Win32 tests, plus 49 and 51 in the standalone AddressSanitizer suites.

The [RHI plan](RHI.md) says how a second renderer gets built next to this one, and in which order.

## Next implementation

Use a backend-independent pass description with target ID, viewport, clear, depth and blend state, shader IDs and draw ranges. Keep native objects private. Prefer optimal images and a staging buffer for wider support. Check synchronization2 before enabling it. Replace queue idle with configurable frame slots, per-slot command and descriptor pools, mapped upload rings with noncoherent flushes, and fence-based retirement. Cache pipelines by shader, layout, format and fixed state, segregating persisted blobs by device and driver. Reflect bindings against pass data. Use timestamp queries only with valid bits and timestampPeriod, retrieve after fence completion. Require capability checks and measured wins before indexing descriptors, indirect draws or async compute. Compare submission CPU time and GPU duration independently.

