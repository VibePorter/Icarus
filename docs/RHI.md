# RHI plan

Issue #26. An RHI, or rendering hardware interface, is the small set of graphics operations that a renderer needs from an API such as DX11 or Vulkan.

Decided on 2027-01-02: **the DX11 renderer stays as it is, and a second renderer gets built next to it on top of the RHI.** One of them is chosen when the game starts, with DX11 as the default. So there is always a reference that works, and no step can break the game halfway. The price: until one of them is dropped, whatever is added to drawing has to be added to both. The first version of this plan wanted to convert the DX11 renderer itself. It is in the git history.

Vulkan is a later backend of the RHI, in #27.

## The layers

| Layer | What it is | Now |
| --- | --- | --- |
| Game and engine | Decide what is drawn, and talk to `CommonRenderDevice` and the other general classes of `cdcRender` | Some places still name DX11 classes, see step 1 |
| Renderer | Passes, materials, lights, order of drawing | `PCDX11RenderDevice` and its classes. The second renderer will be another `CommonRenderDevice` |
| RHI | Buffers, images, shaders, states, passes, draws | Only the kinds of primitives (`RhiGeometry.h`) |
| Backend | One API | None yet |

`CommonRenderDevice` is not the RHI. It knows scenes, materials and lights, which no backend should have to know.

## Order

1. **The engine stops naming DX11.** Outside of `cdcRender` nobody casts to `PCDX11` classes or includes their headers, and the renderer is created in one place. The game draws as before.
   1. Poses, model instances, window and creation: `cdcWorld`, `game`, `cdcGameShell`
   2. `postprocessing`
   3. `spinnycube.cpp`: the frame first, the debug windows last
   4. Movies, device screens, HUD and video share `ID3D11` images. They get a neutral reference to an image, with a rule for how long it lives
2. **The RHI with a DX11 backend.** It takes over the device that exists, so the menus can go on drawing on it, and the shaders of the game work as they are. Its calls are chosen when the second renderer needs them, not ahead of that.
3. **The second renderer**, behind a start option: depth and level geometry, then materials, lights, effects, postprocessing. What it can't draw yet is missing, and does not fall back to DX11.
4. **Vulkan**, #27. The shaders of the game are DXBC and have to be translated first.

## Checks

* Each step: the four test suites with the DX11 probes (`dx11_triangle`, `dx11_resources`, `dx11_draw`), and both game builds.
* From step 2 on, both renderers draw the same made-up scenes offscreen and a test compares the pixels. That does not prove that a whole level looks the same.
* An image stays valid until the GPU last used it. Tests cover resizing, unloading and a video that changes frames.
* CPU time for recording and GPU time get measured apart, with the same scene and settings, before anybody claims that one renderer is as fast as the other.
