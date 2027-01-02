# RHI plan

Issue #26 covers the boundary between the engine and Direct3D 11. The RHI, or rendering hardware interface, is the small set of graphics operations the engine can ask a backend to perform. The engine should still choose what to draw, which passes to use, and what order they run in. DX11 should still produce the same images. A Vulkan backend is a separate task, #27. A render pass is one stage of drawing, such as writing depth or blending transparent surfaces. A render target is the image that a pass writes into.

## Where a frame goes today

| Part of the frame | Current owner | What would move behind the RHI |
| --- | --- | --- |
| Device and window setup | `PCDX11DeviceManager` creates the device. `game/Main.cpp` passes the device and immediate context to `spinnyCube`. | Device creation stays in DX11. The application receives a frame and surface interface. |
| Scene submission | `CommonRenderDevice`, `CommonScene` and `RenderPasses` collect and order work. DX11 drawables select material passes and bind state through `PCDX11StateManager`. | The scene keeps ordering and pass selection. Backend commands bind targets, state, shaders and draw ranges. |
| Movies, screens and video | `Dx11MovieRenderer`, `EngineMenu`, `DeviceScreen`, `TutorialHud` and `VideoPlayer` share native image views. `FrameImages` keeps views alive for the frame. | A backend-owned image reference and explicit upload, sampling and retention rules. Movie playback and decoding remain engine jobs. |
| Back buffer and display | `PCDX11RenderContext` owns the swap chain, resize, and presentation. `spinnycube.cpp` also calls the DX11 ImGui backend and reads textures for captures. | A surface interface for resize and present. The backend owns native ImGui setup and readback. |

`CommonRenderDevice` is an engine renderer facade with scene state, material factories and allocators. Reuse its scene-facing entry points where they fit. Making every method part of the RHI would carry engine policy into each backend.

## Migration order

1. **Record the DX11 baseline.** Build x86 and x64 and run the existing `dx11_triangle`, `dx11_resources` and `dx11_draw` probes. Save expected offscreen samples and establish repeatable timing on the same adapter and build settings. Choose a representative gameplay scene and menu sequence for later acceptance. Record which parts are already covered by synthetic tests.
2. **Introduce a narrow command and resource vocabulary.** Start with topology, draw ranges, texture and depth formats, viewport, clears, target binding and image ownership. Translate native values in one backend boundary. Keep serialized material and shader identifiers intact. The small topology experiment is a candidate first patch for this step.
3. **Move one image producer and consumer together.** Start with decoded video upload and its use by a movie or screen. Specify who owns the image, how row pitch is supplied, and when it may be released. Then migrate the other movie surfaces, device screens, HUD, brightness pass and ImGui adapter. Exercise resize, frame reuse and unload to catch stale image references.
4. **Move scene pass submission.** Describe one pass at a time with its targets, load or clear behavior, viewport and depth range, pipeline state, shader IDs and draw commands. Start with a pass covered by the offscreen probe. Preserve existing ordering and high-risk details such as sky depth, alpha bloom and the order of translucent draws. Leave asset decoding and material decisions in the engine.
5. **Validate the DX11 boundary before adding an engine Vulkan path.** Audit native types outside the backend and repeat parity and timing checks. Use the existing standalone Vulkan probe to test the small graphics contract separately. DXBC shader bytes are specific to DX11. Shader translation and support for the game's bindings belong in the Vulkan work.

## Acceptance checks

- **Correctness.** Synthetic triangle, resource and draw probes pass on both Windows builds. Compare gameplay and menu captures against the DX11 baseline with matching settings and camera state. Keep comparisons deterministic by disabling or controlling random effects and use the same readback format on both sides.
- **Lifetime.** Cover repeated resize and level unload, a video changing frames, and a screen retaining an image through submission. A reference must stay valid through its last GPU use. Record which component owns it and when the backend can retire it.
- **Boundary.** The application, game UI and scene callers use neutral types. The DX11 backend, its adapter code and dedicated probes own native handles and headers.
- **Cost.** Measure CPU frame recording and submission separately from GPU time. Use repeated samples after warm-up with the same scene, resolution, adapter and VSync settings. Report the baseline spread and compare like-for-like work before claiming parity. Avoid interpreting present wait as GPU draw time.

Use `python tools/research/build.py tests` for the four Windows suites and the DX11 probes. Use `python tools/research/build.py game` for the two game builds. The [renderer notes](RENDERER.md) list what the existing offscreen probes verify.

The first review should agree on the baseline and image ownership rules. Choose concrete method signatures when converting the first caller, so they reflect what the engine actually needs.
