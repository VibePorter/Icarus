# RHI plan

Issue #26. An RHI, or rendering hardware interface, is the small set of graphics operations that a renderer needs from an API such as DX11 or Vulkan.

Decided on 2027-01-02: **the DX11 renderer stays as it is, and a second renderer gets built next to it on top of the RHI.** One of them is chosen when the game starts, with DX11 as the default. So there is always a reference that works, and no step can break the game halfway. The price: until one of them is dropped, whatever is added to drawing has to be added to both. The first version of this plan wanted to convert the DX11 renderer itself. It is in the git history.

The two renderers are:

* **DX11**, what there is now. It calls DX11 directly and never goes through the RHI.
* **RHI with Vulkan**, #27. Vulkan is the only backend for now. There is no DX11 or DX12 backend of the RHI.

The RHI is written in C++ like the engine. The Vulkan test program in `rust/crates/icarus-vulkan` is not part of it. It stays as an example that draws the same triangles as the DX11 probe, see [RENDERER](RENDERER.md).

## The layers

| Layer | What it is | Now |
| --- | --- | --- |
| Game and engine | Decide what is drawn, and talk to `CommonRenderDevice` and the other general classes of `cdcRender` | Some places still name DX11 classes, see step 1 |
| Renderer | Passes, materials, lights, order of drawing | `PCDX11RenderDevice` and its classes. The second renderer will be another `CommonRenderDevice` |
| RHI | Buffers, images, shaders, states, passes, draws | Only the kinds of primitives (`RhiGeometry.h`) |
| Backend | One API | None yet. Vulkan is the only one planned |

`CommonRenderDevice` is not the RHI. It knows scenes, materials and lights, which no backend should have to know.

## Order

1. **The engine stops naming DX11.** Outside of `cdcRender` nobody casts to `PCDX11` classes or includes their headers, and the renderer is created in one place. The game draws as before.
   1. Done: poses, model instances, materials, window and creation in `cdcWorld`, `game` and `cdcGameShell`. `cdcRender/Renderer.cpp` is the one place that creates a renderer. `game/Main.cpp` still hands the DX11 device to `spinnycube.cpp`, and goes with it
   2. Done: `postprocessing`. It asks for its targets, blur and antialiasing through `CommonRenderDevice`
   3. `spinnycube.cpp`. Done: starting, recording and showing a frame. Left: the debug windows, the captures for smoke runs and the test objects at the start
   4. Movies, device screens, HUD and video share `ID3D11` images. They get a neutral reference to an image, with a rule for how long it lives
2. **Shaders for Vulkan.** The shaders of the game are compiled for DX11 (DXBC), and Vulkan needs SPIR-V. This comes first because nothing of the game can be drawn without it. To settle: an existing translator or our own, its license, and whether it runs at load time. Translated shaders come from the game, so they stay out of the repository.
3. **The RHI with its Vulkan backend**: device, window, buffers, images, states, passes, and a triangle with a shader of our own. Its calls are chosen when the second renderer needs them, not ahead of that.
4. **The second renderer**, behind a start option: depth and level geometry, then materials, lights, effects, postprocessing. What it can't draw yet is missing, and does not fall back to DX11.
5. **Menus, HUD, video and the debug windows on Vulkan.** They draw with DX11 today and can't share its device, so they need the neutral image of step 1 and a way to draw through the RHI.

## Checks

* Each step: the four test suites with the DX11 probes (`dx11_triangle`, `dx11_resources`, `dx11_draw`), and both game builds.
* From step 4 on, both renderers draw the same made-up scenes offscreen and a test compares the pixels, with a small tolerance because the APIs round differently. That does not prove that a whole level looks the same.
* The Vulkan tests need a driver. Without one they say that they were skipped, and don't count as passed.
* An image stays valid until the GPU last used it. Tests cover resizing, unloading and a video that changes frames.
* CPU time for recording and GPU time get measured apart, with the same scene and settings, before anybody claims that one renderer is as fast as the other.
