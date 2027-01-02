# UI movie player progress

Milestones of the player described in UI_WITHOUT_SCALEFORM.md. New milestones go at the end.

## Main-menu loop work

Frame timing remains measured and clamped to 250 ms. The previous external middleware experiment has been removed. The independent player plan below supersedes it.

### Replacement UI plan (supersedes the SDK plan above)

Follow docs/UI_WITHOUT_SCALEFORM.md. The owner requests an independent movie player and prefers no Ruffle dependency. No SDK code, headers, libraries or reference material may be used for the replacement. SDK discovery, linkage and the wrapper have been removed; no replacement code is derived from them.

The independent reader now validates movie container and tag framing. Rendering and AVM1 execution remain outstanding.
1. Completed removal of SDK discovery, linkage and the wrapper; restored the ImGui menu. Preserve native resource conversion, frame timing, menu action requests and backend-neutral draw/input hooks. Build x64 and Win32 and run the suites in separate build directories.
2. Implement a bounded reader for the length-prefixed CFX movie container and SWF tags, plus a movie inventory tool. Identify movie bytes by content and DTP ID, not path suffixes. Use original synthetic fixtures and malformed-input tests.
3. Implement a portable display list and draw commands. Add shapes, external texture bindings, clipping, color transforms, imported fonts/text and scaling grids. Display the retail main frame before enabling scripts.
4. Implement AVM1/ActionScript 2 execution and required player classes incrementally, with instruction, allocation and recursion limits. Trace missing methods explicitly. The 65-opcode inventory limits scope but does not establish that runtime compatibility is small.
5. Connect movie callbacks with their arguments and return values, localization and input. Resolve the gfxres layout, controller prefixes, GetMenuInfo, fonts, textures and img:// from shipped data, public format documentation and retail behavior.
6. Verify retail menu drawing, mouse/keyboard, new game and exit on both widths; then extend to loading screens, popups and HUD. Record exact checks and remaining gaps here.

Ruffle is not selected: the owner prefers an independent player and the proposed portable parser/interpreter/render-command boundary supports that direction. No Ruffle integration or compatibility evaluation was performed during this review.

### Independent movie reader milestone, 2026-12-29

Removed the experimental wrapper files and build discovery. Kept `ICARUS_NATIVE_RESOURCES`, the measured game clock, menu action queue, draw hook and input forwarding location. The fallback menu is drawn on no-scene startup and its New Game / Exit requests are consumed by the loop. The fallback's controller is attached before initialization, and its ImGui Begin/End pairing is fixed. The erroneous suffix-based DTP file opener was removed. Shared gameplay/script/resource conversion changes were preserved.

Added `game/ui/Movie/MovieFile.{h,cpp}`, `tools/movie_inspect.cpp`, a standalone `tools/CMakeLists.txt`, and original synthetic `tests/movie.cpp` fixtures. The reader handles raw FWS/CWS/GFX/CFX, the movie length prefix, signed RECT, frame timing, short and long tags, nested sprites, and opaque engine metadata. It has byte/tag/depth limits and rejects malformed framing and zlib data without replacing the previous output. Unknown tag bodies are not semantically validated. Rendering and script execution are not implemented.

Important correction to the brief: the length prefix bounds the compressed movie, not the whole DTP section. In local DTP 87220 the section is 197,904 bytes, its movie slice is 180,211 bytes, the decompressed movie is 543,708 bytes, and trailing metadata is 17,689 bytes. The new inspector accepts all five movie sections in `globaloutershell.drm`; the main menu reports version 8, 1280x720, 30 fps, one root frame, 245 sprites, 48 edit-text fields and 63 external image tags. Metadata layout remains unknown. Assets and extraction outputs stayed in the temporary directory.

Verification with MSVC 19.44, RelWithDebInfo, Rust off:

* Engine x64 and Win32 builds completed using miniaudio (`ENABLE_FMOD=OFF`). Both no-scene executables remained running with a game window after seven seconds and closed through `CloseMainWindow`. Menu clicks and scene transitions were not exercised. This is the ImGui fallback, not the retail movie.
* x64 standalone full suite passed 25/25 before subsequent concurrent gameplay edits. Win32 passed 26/27; `object_construct` could not build because `tests/object.cpp:246` refers to `Segment::pad30`, absent in the current shared header. That test/header belongs to the concurrent gameplay work and was left untouched. No full-suite success is claimed for the final shared tree.
* The final parser test passed on x64 and Win32 and under AddressSanitizer on both. ASan requires the corresponding MSVC `bin/Hostx64/x64` or `bin/Hostx64/x86` directory in PATH. An initial run without it failed to locate the runtime DLL; reruns passed.
* The independent tools build and its parser CTest passed on x64. No Linux, Vulkan, ARM64 or console build was run. No script interpreter tests exist yet.

Reproduce with separate build directories (the names below were placed under `$env:TEMP`):

```powershell
cmake -S tools -B <movie-tools> -G "Visual Studio 17 2022" -A x64
cmake --build <movie-tools> --config RelWithDebInfo
ctest --test-dir <movie-tools> -C RelWithDebInfo --output-on-failure
<movie-tools>/RelWithDebInfo/movie_inspect.exe <uncompressed-globaloutershell.drm>
cmake -S tests -B <tests64> -G "Visual Studio 17 2022" -A x64
cmake --build <tests64> --config RelWithDebInfo
ctest --test-dir <tests64> -C RelWithDebInfo --output-on-failure
# Repeat in a separate directory with -A Win32.
# For the parser ASan build, add both:
# -DCMAKE_CXX_FLAGS=/fsanitize=address -DCMAKE_C_FLAGS=/fsanitize=address
# Build target movie_checks and run ctest -R movie_parser.
cmake -S <source-junction> -B <engine64> -G "Visual Studio 17 2022" -A x64 -DENABLE_FMOD=OFF
cmake --build <engine64> --config RelWithDebInfo
```

Actual directories: `icarus-ui-engine64`, `icarus-ui-engine86`, `icarus-ui-tests64`, `icarus-ui-alias86`, `icarus-ui-asan64`, `icarus-ui-asan86`, and `icarus-ui-tools`. Builds used a source junction `icarus-source` in the temporary directory to avoid the install path's apostrophe breaking MSBuild library expressions; an initial Win32 test build using the original path failed in the FMOD targets. Do not reuse another agent's build directory.

Next: extend the inspection tool with bounded image/font/import and AVM1 requirement readers, reproduce the complete 234-movie inventory, then implement the display list and static main-menu draw commands. The current tool lists tag counts, accepts raw movies or uncompressed DRM, and does not unpack BIGFILE/CDRM itself. No dependency on Ruffle was introduced.

### Movie requirements and corpus census, 2026-12-29

Added `Requirements.{h,cpp}` beside the portable reader. It decodes external-image declarations, imports/exports and embedded font headers; scans DoAction/DoInitAction and their nested Function/Function2, With and Try bodies; counts opcodes and collects static string operands. It limits instructions, nesting and copied strings/names. It preserves the previous result on failure. Clip/button event scripts, most opcode operands, branch destinations and font glyph bodies are still outside this analyzer. These findings do not establish executable UI support.

`movie_inspect` now prints those requirements and accepts `--summary` and `--list <paths.txt>`. `tools/movie_census.py` reads the installed BIGFILE and a supplied file list, unpacks CDRM with bounds checks, discovers length-prefixed movies by content, deduplicates payloads and invokes the C++ analyzer via temporary files. It does not download tools, commit assets, or use external runtime code. Temporary movie payloads are deleted automatically. Inspection reports can include game text and must stay outside the checkout.

The local scan completed with **12,947 listed/scanned DRMs, zero missing entries, zero extraction errors, 234 unique movie payloads, and zero C++ analysis errors**. Results match the UI brief: versions 8/9/10/17 have 98/108/26/2 movies; 164 movies have timeline/init scripts; those contain 14,927,518 bytes and 2,810,915 non-End AVM1 instructions across 65 opcodes. No AS3 tags. 220 movies contain external-image tags, 118 ImportAssets2, nine DefineFont3, and six DefineVideoStream. Main-menu DTP 87220 has 54,925 instructions in 313,009 timeline/init script bytes and imports `$HUDFont` from `../../gfxfontlib.swf`.

Commands/results (MSVC 19.44, RelWithDebInfo, Rust off):

```powershell
cmake --build <movie-tools> --config RelWithDebInfo
ctest --test-dir <movie-tools> -C RelWithDebInfo --output-on-failure
python -B tools/movie_census.py <BIGFILE.000> <bigfile.filelist> <movie_inspect.exe> > <report-outside-checkout>
# Separate tools builds: -A x64 and -A Win32, both with
# -DCMAKE_CXX_FLAGS=/fsanitize=address -DCMAKE_C_FLAGS=/fsanitize=address
# Add matching MSVC bin/Hostx64/{x64,x86} to PATH before ASan CTest.
```

Tools CTest passed parser/requirements plus the Python census framing tests (2/2). C++ checks cover original image/import/font records, nested function/with/try actions, malformed lengths and strings, invalid Push types, bad tag ranges and resource limits. Both widths passed the requirements tests under ASan. Full suite attempts against the concurrently changing shared tree were not green: x64 passed 23/26 (object_construct and script_exec failed, game_values could not link); Win32 passed 25/28 (script_exec and sound_layout failed, game_values could not link). The value_checks linker error is unresolved FSHelper_ReadFile. These are in concurrent gameplay/resource tests and were left unchanged; no full-suite pass is claimed. Engine binaries were not rebuilt or launched during this analysis-only step. Vulkan, Linux, ARM64 and console checks were not run.

Temporary directories used: `icarus-ui-tools`, `icarus-ui-analysis-asan64`, `icarus-ui-analysis-asan86`; corpus output `icarus-ui-census.out/.err` is outside the checkout. The corpus file list was the locally available Director's Cut list used for the earlier brief, with `s_` entries excluded. The scan deduplicates full DTP payloads, including trailing engine metadata.

Next: implement the dictionary and shape/placement readers, then a portable display list producing static draw commands for the main menu. External-image-to-engine-texture binding, imported-font resolution, clipping/text rendering and the AVM1 interpreter are still required before the retail menu can be displayed and used. Ruffle and middleware dependencies remain absent.

### Shape dictionary and static display list, 2026-12-29

Added `game/ui/Movie/DisplayList.{h,cpp}` with bounded bit/byte readers for RECT, MATRIX, color transforms and DefineShape 1/2/3/4. Shape geometry keeps directed straight/quadratic edges, left/right fill and stroke indices, new-style offsets, solid/gradient/bitmap styles and Shape4 stroke/winding parameters. It does not tessellate or draw those shapes. Geometry uses twips and remains independent of Windows, D3D11 and Vulkan.

The dictionary owns shapes and sprite timelines and recognizes other character definitions as unsupported render types. `firstFrame` applies PlaceObject 1/2/3, move/update semantics and RemoveObject 1/2, orders by depth and recursively expands sprite first frames with composed matrices and color transforms. Mask commands have separate begin/build, content activation and end phases. Text/images and unknown characters emit unsupported commands and diagnostics. Filter payloads are bounded/skipped and flagged for pending rendering; blend modes and clip event scripts are diagnosed. Event bytecode, imported character resolution and later frames are not executed. Crossing mask ranges are rejected instead of approximated. Recursive sprite placement, instance expansion, command count, style count, edge/shape-record budgets and coordinate overflow are checked. Errors leave the caller's prior result intact.

The inspection tool accepts `--frame`; the census wrapper accepts an optional final `--frame` argument. All five `globaloutershell.drm` movies produced static command lists. Main-menu DTP 87220: **80 shapes, 1,204 edges, 245 sprites, 957 commands, 182 pending-render/effect diagnostics**. A full non-s_ archive rescan read all 12,947 DRMs and all 234 unique movie payloads successfully built dictionaries and first-frame command lists, with no extraction or C++ errors. This checks every shape definition but only the placements reached by static first-frame expansion, not all later frames or script-created clips. No rendered image or retail-menu interaction is claimed.

Verification: MSVC 19.44 RelWithDebInfo, Rust off. Portable tools CTest passed 3/3 (parser/requirements, display list, Python census). The same three tests passed under ASan on x64 and Win32. Original synthetic display fixtures cover solid fills and quadratic edges, negative translations, depth ordering, show-frame boundaries, moves/removals, nested sprite scaling/color transforms, mask phases, invalid crossing masks, malformed/truncated shapes, duplicate character IDs, unsupported characters, recursion and budgets. Full engine-test builds completed: x64 CTest passed 27/27; Win32 passed 28/29 with `sound_layout` aborting at the voice-count assertion (`voices.m_nVoices == 0`). That concurrent sound test was left unchanged. No engine launch, GPU rendering, Linux, ARM64 or console check was run for this portable-data change.

Commands (existing independent directories below `$env:TEMP`):

```powershell
cmake --build <movie-tools> --config RelWithDebInfo
ctest --test-dir <movie-tools> -C RelWithDebInfo --output-on-failure
<movie-tools>/RelWithDebInfo/movie_inspect.exe --summary --frame <local-movie-or-uncompressed-DRM>
python -B tools/movie_census.py <BIGFILE.000> <bigfile.filelist> <movie_inspect.exe> --frame > <report-outside-checkout>
# ASan tools builds: icarus-ui-analysis-asan64 and icarus-ui-analysis-asan86.
# Full suites: icarus-ui-tests64 and icarus-ui-alias86.
```

Reports are `icarus-ui-static-shell.txt`, `icarus-ui-static-census.out/.err` and `icarus-ui-display-suite{64,86}.ctest` outside the checkout. No assets, extracted strings or captures were added to the repository. Next: construct fill contours and tessellate the shape draws, bind external textures/imported fonts, and connect a static rendering backend. The retail main menu still requires text/masks/effects rendering and AVM1 execution before it becomes usable.

### Fill tessellation and CPU preview, 2026-12-29

Added `Tessellation.{h,cpp}` and `RasterPreview.{h,cpp}` to the portable UI code. The tessellator joins exact endpoints, reverses left-fill edges, flattens quadratic curves adaptively, splits scan bands at edge intersections and emits triangles using even-odd or nonzero winding. It supports holes, concave contours and self intersections. Budgets cover directed/flattened segments, triangles, curve depth and pair/band work; malformed/open contours fail without replacing output. Default tolerance is five local twips. Runtime performance has not been profiled, and the pairwise intersection pass is intended as a bounded correctness reference.

The CPU renderer produces transparent RGBA pixels for solid and linear/radial gradient fills, inherited color transforms, normal source-over alpha and nested binary masks. It uses one sample per pixel and top-left triangle coverage, unions per-fill coverage to prevent diagonal alpha seams, and caches tessellation using the largest instance's screen scale. Pixel/work/triangle/cache/mask limits are enforced. Bitmap fills, focal gradients, stroke rasterization, text, external assets, filters and non-normal blend modes remain missing and diagnosed. Unsupported characters are omitted rather than replaced with invented content. This backend is a standalone CPU reference; the game frame loop and GPU renderer do not call it yet.

Added `tools/movie_preview.cpp` to write local movie previews as PNG, and `movie_inspect --mesh` / census `--mesh` to exercise all shape definitions. All five outer-shell movies passed mesh construction. The main menu's complete dictionary yields 158 fill contours and 1,833 triangles at default tolerance. The full corpus scan read 12,947 DRMs without missing entries/extraction errors; all 234 unique movie payloads tessellated successfully: **4,243 shapes, 172,473 original edges, 20,508 contours, 582,872 triangles**. Counts are summed across movie dictionaries; shared shapes are not globally deduplicated.

Generated and visually inspected a 640x360 PNG from local main-menu DTP 87220. It is effectively black/transparent with the current supported paints, and is not a useful retail-menu image. The preview reported 948 shape draws, 50 cached triangles for reached shapes, and 223,281 nontransparent pixels. Text/images and script-controlled startup state remain absent; the relative contribution of missing paints versus visibility scripts has not been established. A map-selector preview was likewise black/transparent. No on-screen retail-menu success is claimed. Outputs stayed outside the checkout and no extracted assets were committed.

Original synthetic `tests/movie_render.cpp` covers analytic area for squares, holes, concavity and self intersections; quadratic-curve area; both winding rules; invalid fill references/open contours; segment/triangle/work limits; alpha seams within and across fills; source-over blending; masks and nested mask intersections; linear-gradient sampling; color transforms; unsupported bitmap behavior; invalid mask sequencing, NaNs, dimensions and transactional failures.

Verification: MSVC 19.44 RelWithDebInfo, Rust off. Portable tools passed 4/4 CTest, also under ASan on x64 and Win32. Full suite attempts passed x64 28/28 and Win32 29/30; the remaining Win32 `sound_layout` voice-count assertion is outside this UI change and was left untouched. The full engine executable was not rebuilt/launched, and no DX11/Vulkan GPU readback, Linux, ARM64 or console check was run. CPU image inspection and synthetic pixel assertions do not establish retail visual fidelity.

```powershell
cmake --build <movie-tools> --config RelWithDebInfo
ctest --test-dir <movie-tools> -C RelWithDebInfo --output-on-failure
<movie-tools>/RelWithDebInfo/movie_preview.exe <local-length-prefixed-movie> <output-outside-checkout.png>
<movie-tools>/RelWithDebInfo/movie_inspect.exe --summary --mesh <local-uncompressed-DRM>
python -B tools/movie_census.py <BIGFILE.000> <bigfile.filelist> <movie_inspect.exe> --mesh > <report-outside-checkout>
```

Actual external outputs: `icarus-mainmenu-static.png/.log`, `icarus-mapselector-static.png/.log`, `icarus-ui-shell-mesh.log`, `icarus-ui-mesh-census.out/.err` and `icarus-ui-tess-suite{64,86}.ctest` below the temporary directory. ASan tools directories remain `icarus-ui-analysis-asan64` and `icarus-ui-analysis-asan86` with the matching compiler runtime directory in PATH. Next: external texture/imported font binding and text layout, then engine rendering integration and AVM1 startup to make the menu visible and interactive. No Ruffle or middleware dependency was added.

### Texture/font bindings and first startup execution, 2026-12-29

Added `Assets.{h,cpp}` and `Startup.{h,cpp}`. The texture table after main-menu CFX bytes contains 63 fixed 260-byte name/ID records. Their ID fields are the targets of DRM kind-4 references to resource section type 5. All 63 IDs resolve to PCD9 texture payloads in the raw outer-shell DRM. The remaining counted table is preserved as `other` and its runtime role is not inferred. Resource binding compares full normalized names (only slash/case and `.tga` normalization); no basename or suffix search is used. Reads are from original disk bytes, not relocated pointers.

The texture decoder validates headers/ranges and converts top-mip BC1, BC2, BC3 and selected 32-bit pixel formats into owned straight-alpha RGBA. The raster backend supports repeating/clamped and nearest/smoothed bitmap fills, interpolating premultiplied samples and preserving logical dimensions independently of physical texture sizes. For example, resource 9418 has a 32x128 physical image but a 128x512 movie declaration. The preview tool caps aggregate decoded texture pixels and samples only covered bounds instead of scanning the entire canvas per fill; the old full-canvas loop exhausted its raster budget when textures were enabled.

The new texture-bound 640x360 PNG was visually inspected: **the game's logo and gold triangular background are visible**, replacing the previous black-only result. All 63 image declarations bound and decoded. This remains a standalone partial static CPU rendering with no text layout or script execution applied to its scene. Normal compositing substitutes no claimed filter/blend fidelity: required blend mode 8 and other effects are still diagnosed. No interactive menu, in-engine window output or retail screenshot comparison is claimed.

Font parsing retains Font2/3 headers, glyph code tables, bounded SHAPE byte slices, layout metrics, advances and kerning; text rendering remains pending. The supplied font movie had no `$HUDFont` export. Tracing globaldatabase DTP 86845 established the configuration alias `$HUDFont` -> `DeusEx3_Hud`. The new alias reader uses bounded same-section relocation offsets and selects language 0 / variant 0 for the tool. Aliases with non-default style/transform fields fail explicitly. With local movie DTP 86895 supplied, the main menu's one font import resolves against two fonts and 1,480 glyph records. Font choice is explicit input to the preview tool; no operating-system font fallback or guessed family substitution is introduced. Other locale variants remain unverified.

The AVM1 diagnostic starts executing bytecode instead of only counting it. It has bounded temporary objects/prototypes, basic Object/Array construction, properties, functions, registers, captured constant pools, primitive arithmetic, traces, inheritance and instruction-boundary-checked branches. Instruction/decode/call-depth/stack/object/property/string budgets are enforced. Missing opcodes and native methods stop with a precise report. Empty discard instructions are tolerated and counted; other stack underflows halt. Function closure scopes/coercions/player builtins are incomplete, so this is deliberately a bootstrap diagnostic, not yet the persistent movie runtime or a full AS2 interpreter.

Retail main-menu execution reaches **59 instructions, 13 objects, offset 227311 (decompressed movie bytes), opcode 0x69 / ActionExtends**. It then stops because the MovieClip superclass constructor/player behavior is missing. **Zero initializers and zero root action blocks complete.** The object arena is released after reporting; these partial mutations do not drive the preview. The next startup work is a persistent MovieClip scene graph/native surface, followed by additional builtins/opcodes as encountered. Do not paper over this blocker with a generic Object placeholder.

Verification: MSVC 19.44, RelWithDebInfo, Rust off. Portable tools CTest passes 6/6, including new asset/startup tests, and all six pass under ASan on x64 and Win32. Original fixtures cover resource table truncation and exact name binding; BC1/2/3 blocks and alpha cases; font offsets/code tables/aliases; missing locale and unsupported alias styles; logical/physical bitmap scaling and premultiplied alpha filtering; startup arithmetic/function arguments/captured pools; malformed branches/stacks/operands; missing native functions and 1,000 bounded random bytecode inputs. Full shared-tree attempts passed x64 29/30 and Win32 30/32. `game_values` could not link on either width because `RegisterActorSensors` is unresolved in concurrent gameplay work; Win32 `sound_layout` also failed the existing voice-count assertion. These were left unchanged. No complete-suite pass is claimed for this shared-tree state.

```powershell
cmake --build <movie-tools> --config RelWithDebInfo
ctest --test-dir <movie-tools> -C RelWithDebInfo --output-on-failure
<movie-tools>/RelWithDebInfo/movie_preview.exe <mainmenu.cfx> <preview-outside-checkout.png> --resources <globaloutershell.raw.drm> --font <font86895.cfx> --font-config <globaldatabase.raw.drm>
<movie-tools>/RelWithDebInfo/movie_startup.exe <mainmenu.cfx>
# movie_startup intentionally returns 1 for the current unsupported MovieClip superclass.
```

External artifacts below the temporary directory: `icarus-menu-bound.png/.log` (the current visible artwork preview), `icarus-menu-textures.png/.log`, extracted local `icarus-font-*.cfx`, raw `icarus-ui-globaldatabase.raw.drm` and `icarus-ui-bindings-suite{64,86}.ctest`. The raw DRM and font extraction was local and used the existing archive/DRM formats; no assets were fetched or added to Git. GPU rendering, full engine launch, audible output, non-English fonts, Linux, ARM64 and console runs were not exercised. Next: glyph outline/text rendering and the real MovieClip object model, then root startup/event progression and engine-loop integration. Ruffle and SDK dependencies remain absent.

### Persistent clip instances and glyph text, 2026-12-29

Added `Movie/Scene.{h,cpp}` and `Movie/Text.{h,cpp}`. `MovieScene` owns a bounded first-frame instance tree with persistent IDs, parent/child/depth lookup, translation/alpha/visibility/name/text state, empty dynamic clips, frame-one sprite attachment and subtree removal. Removed IDs never alias replacements within a load. Scene initialization and snapshots are transactional; aggregate scene strings have an eight-million-byte cumulative allocation budget. Snapshots retain IDs for per-instance text overrides. Play/stop flags are stored, but time advancement and later-frame navigation are still missing. Registered clip constructor dispatch, scale/rotation decomposition and timeline-owned clip removal remain explicitly rejected by native bindings.

`MovieRuntime` now owns a copied movie, dictionary, scene and AVM1 arena until reload/destruction. Loading is transactional, startup is attempted once per load, and partial state remains available after an unsupported operation halts execution. Actual scene instances are lazily bound to script objects, with MovieClip prototypes/native methods and plain TextField `.text` properties. The old `runStartup` script-only temporary diagnostic remains available for isolated fixtures. `movie_startup` uses the persistent runtime, and `movie_preview --startup` renders its retained partial scene while printing the halt report. Neither tool skips missing native calls.

The dictionary parser now decodes bounded DefineEditText fields. Glyph SHAPE records reuse the shape parser with one implicit fill and no line styles. Text layout supports plain UTF-8 BMP characters, font metrics and kerning, explicit line breaks, margins/indentation and left/right/center alignment. Geometry expansion caches glyph/color combinations and clips each field with a rectangle mask. It is transactional and bounded by glyph, edge, character-ID and command budgets. HTML, wrapping, password/autosize fields, justification, complex shaping, text format changes, variable-name synchronization, static DefineText and interactive selection/input are not implemented. Unsupported fields are diagnosed, never replaced with operating-system fonts. The current two-pixel gutter/baseline placement is a reference implementation, not a retail-fidelity measurement.

Retail main-menu DTP 87220 now reaches **178 instructions and 86 script objects**, stopping at decompressed byte offset **230721**, opcode **0x52 / ActionCallMethod**, missing **`addProperty`**. This passes the earlier missing MovieClip superclass, but **zero initializers and zero root action blocks complete**. All 63 texture bindings and the one English font import resolve. All **1,480 glyph outlines** in font movie 86895 decode. The preview with partial startup renders 966 shape draws / 286 cached triangles at 640x360; remaining paint diagnostics are blend mode 8, strokes and HTML text character 367. The image was visually inspected; it has the game's logo/background and limited authored text, not the interactive main-menu choices. x64 and Win32 ASan runs produced byte-identical PNGs. No full engine launch, GPU rendering, retail screenshot comparison, non-English font validation, Linux, ARM64 or console run was performed.

Verification: MSVC 19.44, RelWithDebInfo, Rust off. Portable tools pass **7/7**, and ASan tools pass **7/7 on x64 and Win32**. Full standalone suites pass **31/31 x64 and 33/33 Win32** after clean rebuilds. Initial incremental runs had incompatible old/new Dictionary and DrawCommand layouts, causing display-test crashes and an ASan container report; clean rebuilding every translation unit resolved those reports. The initial Win32 sound assertion also passes in the clean full build; no sound/gameplay code was changed by this UI milestone. Always use `--clean-first` after shared header/layout changes here, including the junction-based build directories. Original `tests/movie_runtime.cpp` covers persistent script mutations and reloads, halt retention, dead handles, attachment/removal, text parsing/truncation, glyph decoding/budgets, UTF-8 rejection, kerning/alignment/multiline layout, transactional expansion and masked CPU pixels. The corpus rescan read all 12,947 DRMs without extraction errors; all 234 movie dictionaries/first-frame traversals still pass with DefineEditText decoding enabled.

```powershell
cmake --build <movie-tools> --config RelWithDebInfo --clean-first --parallel 4
ctest --test-dir <movie-tools> -C RelWithDebInfo --output-on-failure
<movie-tools>/RelWithDebInfo/movie_startup.exe <mainmenu.cfx>
# Exit 1 currently means the explicitly reported addProperty blocker.
<movie-tools>/RelWithDebInfo/movie_preview.exe <mainmenu.cfx> <preview-outside-checkout.png> --resources <globaloutershell.raw.drm> --font <font86895.cfx> --font-config <globaldatabase.raw.drm> --startup
python -B tools/movie_census.py <BIGFILE.000> <bigfile.filelist> <movie_inspect.exe> --frame
# Clean build and CTest repeated in icarus-ui-analysis-asan64 / -asan86,
# with the matching MSVC ASan runtime directory on PATH.
# Full standalone suites: icarus-ui-tests64 and icarus-ui-alias86.
```

External artifacts below the temporary directory: `icarus-menu-runtime.png/.log`, `icarus-menu-runtime-x64.png/.log`, `icarus-menu-runtime-x86.png/.log`, `icarus-ui-runtime-census.out/.err`, `icarus-ui-runtime-{tools,asan64,asan86,suite64,suite86}.ctest` and their clean-build logs. Assets/previews stayed outside the checkout; no SDK or Ruffle dependency was introduced. Next: implement accessor properties (`addProperty` plus inherited getter/setter invocation), dispatch registered clip constructors, then continue startup to the next measured missing builtin/opcode. HTML/text formatting, child timeline actions/events, timer/input dispatch and the game bridge must follow before engine rendering/input can replace the fallback menu.

### AVM1 accessor properties, 2026-12-30

Implemented `Object.prototype.addProperty` in `Movie/Startup.cpp`. Object properties now carry either a data value or getter/setter descriptors. Registration validates the property name and callable getter/setter, returns false for invalid signatures, accepts a null setter for read-only access, and replaces an existing own property. Reads/writes traverse prototypes and invoke callbacks with the original receiver as `this`. Read-only writes are ignored; setter return values are discarded. Descriptors are copied before invoking script, allowing reentrant replacement. Callback recursion shares ordinary call-depth and instruction/allocation budgets. Name/property charges include accessor descriptors; replacing one does not consume another property slot. Explicit own-property definitions for local declarations/parameters, literal fields, function prototypes and internal argument properties avoid accidentally invoking inherited setters. Native display property replacement remains rejected rather than silently ignored. Full property flags, enumeration/deletion, watchpoints and coercion/closure completeness are still pending. Reference: the public AS2 Object language reference linked in the movie README; no SDK/player implementation was consulted.

Original accessor fixtures were added to `tests/movie_startup.cpp`: inherited getters/setters on two distinct instances, receiver isolation, ignored setter returns, read-only writes, data/accessor replacement, invalid arguments preserving existing descriptors, root GetVariable/SetVariable dispatch, a getter replacing its own descriptor, recursive getter/setter limits, property-budget accounting and a real MovieClip accessor updating retained native translation. Existing malformed/random-bytecode checks remain enabled.

Retail main-menu DTP 87220 passes the former `addProperty` blocker and now reaches **218 instructions / 87 script objects**, stopping at decompressed byte offset **230917**, opcode **0x3d / ActionCallFunction**, missing **`ASSetPropFlags`**. Both x64 and Win32 ASan startup runs produce the same diagnostic with no sanitizer report. **Zero initializers and zero root action blocks complete**; this change does not establish a usable main menu. No rendering/backend, input, engine launch or asset-binding behavior was changed or revalidated in this milestone.

Verification: MSVC 19.44, RelWithDebInfo, Rust off. Portable tools pass **7/7**, ASan tools pass **7/7 on x64 and Win32**, and the full standalone suites pass **31/31 x64 and 33/33 Win32**. This changes only private implementation types in Startup.cpp, so no shared header layout change or clean rebuild was needed. No parser/census rescan or GPU/retail screenshot comparison was needed for the interpreter-only change. Linux, ARM64 and consoles remain unverified. Relevant commands:

```powershell
cmake --build <build-dir> --config RelWithDebInfo --parallel 4
ctest --test-dir <build-dir> -C RelWithDebInfo --output-on-failure
<movie-tools>/RelWithDebInfo/movie_startup.exe <local-mainmenu.cfx>
# Startup currently returns 1 for the explicitly reported ASSetPropFlags blocker.
# Applied to icarus-ui-tools, icarus-ui-analysis-asan64 / -asan86,
# and full suites icarus-ui-tests64 / icarus-ui-alias86 below the temp directory.
# ASan runs use their matching MSVC runtime directory on PATH.
```

The standalone tools' MSVC startup-test target now explicitly enables `/EHsc`, matching the root test target and avoiding the C4530 unwind warning with the larger accessor fixtures. Tools and both ASan suites were rebuilt/retested after this build-only adjustment. External build/test logs: `icarus-ui-accessors-build.log`, `icarus-ui-accessors-{tools,asan64,asan86,suite64,suite86}.build/.ctest` below the temporary directory. No proprietary assets or generated captures were added. Next measured startup task: implement actual `ASSetPropFlags` property attributes and honor them in property operations; do not install a no-op. Registered clip constructor dispatch, child actions/events, HTML/text formatting, timers/input, the game bridge and engine rendering integration remain necessary afterward.

### AVM1 property flags, deletion and enumeration, 2026-12-30

Implemented `ASSetPropFlags` in `Movie/Startup.cpp` with real descriptor attributes: DontEnum (1), DontDelete (2) and ReadOnly (4). It accepts explicit comma-separated names, names from an InitArray/Array instance, or null for all existing own script properties. The optional fourth argument clears flags before the third argument sets them; setting wins when masks overlap. Missing and inherited selections do not create properties or alter prototypes. Unknown flag bits and unsupported selector/native-display operations halt explicitly. The native returns undefined. The flag reference is linked in the movie README; no SDK or third-party player source was used.

Writes, local definitions and accessor replacement honor read-only state and preserve existing descriptor flags. A protected inherited descriptor prevents an instance write from shadowing it. Read-only accessor writes do not invoke setters. Added ActionDelete/Delete2 and Enumerate/Enumerate2: deletion honors DontDelete; enumeration snapshots visible script/child names across prototypes, suppresses duplicates and hidden shadows, and never invokes getters. Builtins and function constructor/prototype links start hidden. Array length is hidden and InitArray now carries its Array prototype/type. DefineLocal2 preserves an existing local instead of resetting it. The implementation retains the existing incomplete path/closure-scope model; full native display property reconfiguration/deletion and extended/version flags are not implemented. Enumeration order was unspecified until 2026-12-31 (see the missions list below). Native property traversal has a separate work counter bounded by the startup instruction limit; stack/string/selection budgets also apply.

Added original synthetic fixtures to `tests/movie_startup.cpp`. They exercise all 512 low-bit initial/set/clear combinations through actual writes, enumerations, deletes and reads; comma and both array selector paths; missing/inherited selections; omitted clear masks; accessor write/replacement/deletion protection and restoration; hidden shadows; Delete2/Enumerate; unsupported inputs; operand-stack and property-work exhaustion. Existing accessor, random/malformed bytecode and runtime tests still run. Assets were not embedded in tests.

Retail main-menu DTP 87220 passes `ASSetPropFlags` and now reaches **311 instructions / 110 script objects**, completing **one initializer**. It halts at decompressed byte offset **232202**, opcode **0x49 / ActionEquals2**, status **loose mixed-type equality not implemented**. **Zero root action blocks complete**. x64 and Win32 ASan startup runs produce the same diagnostic with no sanitizer report. No successful menu startup or interactive rendering is claimed. This interpreter change did not alter rendering, fonts, textures, input or engine integration; those paths were not revalidated.

Verification: MSVC 19.44, RelWithDebInfo, Rust off. Portable tools pass **7/7**, and ASan tools pass **7/7 on x64 and Win32**. Full shared-tree builds completed, but CTest passed **30/32 x64 and 31/34 Win32**. Both widths have a 60-second `collision` timeout and `game_values` assertion at line 555 (sensor movement/collision expectations). Win32 also fails `level_layout` at line 348 (`!!level == valid`). These are outside the UI targets and coincide with concurrent collision/gameplay/level changes; their causes were not diagnosed or modified here. No complete-suite pass is claimed. Shared-header layouts were not changed by this task, so the UI implementation was rebuilt incrementally. Linux, ARM64, consoles, graphics/backend probes and full game launch remain unverified.

```powershell
cmake --build <build-dir> --config RelWithDebInfo --parallel 4
ctest --test-dir <build-dir> -C RelWithDebInfo --output-on-failure
<movie-tools>/RelWithDebInfo/movie_startup.exe <local-mainmenu.cfx>
# Startup now returns 1 for the explicitly reported mixed-type equality blocker.
# Applied to temp builds icarus-ui-tools, icarus-ui-analysis-asan64 / -asan86,
# and full suites icarus-ui-tests64 / icarus-ui-alias86.
# ASan runs use their matching MSVC runtime directory on PATH.
```

External logs: `icarus-ui-propflags-build.log` and `icarus-ui-propflags-{tools,asan64,asan86,suite64,suite86}.build/.ctest` below the temporary directory. No assets/captures, SDK or Ruffle dependencies were added. Next measured startup task: implement ActionEquals2 mixed-type coercions with original tests, then continue to the next explicit missing behavior. Registered clip constructor dispatch, child actions/events, HTML/text formatting, timers/input, the game bridge and engine rendering integration still follow.

### AVM1 mixed-type equality, 2026-12-30

Implemented ActionEquals2 coercions in `game/ui/Movie/Startup.cpp`: null equals undefined; boolean operands convert numerically; numbers compare against numeric strings; same-type numbers/strings/booleans compare by value and objects by identity. NaN never equals anything, and positive/negative zero compare equal. ActionStrictEquals retains type-sensitive comparison without callbacks. Object/primitive equality resolves inherited/accessor-supplied valueOf and then toString, invokes callable hooks with the original receiver and stops at the first primitive return. Each hook is resolved immediately before its call, allowing an earlier callback to replace a later descriptor. Null/undefined and object/object comparisons do not invoke hooks. Native property work, callback recursion, instruction and allocation limits remain enforced.

Primitive string-to-number conversion now uses validated decimal/hex grammar and locale-independent C++17 from_chars. It trims supported UTF-8 whitespace, handles signed Infinity, exponent overflow/underflow and signed zero, and rejects partial numbers, signed hex and C-specific hexadecimal floats/infinity spellings. This helper also serves existing numeric arithmetic/conversion/display-assignment paths. Default native object/array/function/clip conversion methods, primitive boxing, Date conversion and legacy movie-version semantics remain unimplemented/unverified. Objects without a supported primitive-producing hook halt explicitly; no generic object string or guessed value is substituted. Other object coercion paths are still incomplete. Public AS2/ECMA references are linked in the movie README; no SDK or third-party player source was used.

Added original synthetic fixtures in `tests/movie_startup.cpp`: an 11-by-11 primitive matrix for both loose and strict equality, both numeric-string operand orders, decimal/hex syntax, Unicode whitespace, NaN/infinities/zero, overflow/underflow, object identity, hook receiver/prototype/accessor behavior, non-callable hooks, hook replacement during conversion, primitive-return short-circuiting, explicit conversion failures and recursive/looping callback limits. The existing accessor/property-flag, malformed/random-bytecode and persistent-runtime fixtures remain enabled. The first instruction-limit fixture hit the separate decode limit through repeated recursive function decoding; it was changed to a loop inside the conversion hook to exercise instruction exhaustion independently. Final runs pass.

Retail main-menu DTP 87220 passes the equality blocker and now reaches **325 instructions / 110 script objects**, completing **one initializer**. It halts at decompressed byte offset **232255**, opcode **0x53 / ActionNewMethod**, status **unsupported AVM1 opcode 83**. Both x64 and Win32 ASan startup runs report the same result with no sanitizer report. **Zero root action blocks complete**; the menu is not usable yet. Rendering/font/texture/input/engine-integration paths were not changed or revalidated.

Verification: MSVC 19.44, RelWithDebInfo, Rust off. Portable tools pass **7/7**, and ASan tools pass **7/7 on x64 and Win32**. Full standalone suites pass **32/32 x64 and 34/34 Win32** in the current shared tree. The collision/game_values/Win32 level_layout failures recorded in the previous UI milestone now pass; this task did not modify those subsystems or diagnose their prior failures. Only private interpreter types/implementation and startup tests changed, so incremental builds were sufficient; no shared-header layouts changed. Linux, ARM64, consoles, graphics/backend probes, full engine launch and retail comparison remain unverified.

```powershell
# All paths below are existing external build/asset directories.
foreach ($build in @('icarus-ui-tools', 'icarus-ui-analysis-asan64', 'icarus-ui-analysis-asan86', 'icarus-ui-tests64', 'icarus-ui-alias86')) {
    cmake --build "$env:TEMP\$build" --config RelWithDebInfo --parallel 4
    ctest --test-dir "$env:TEMP\$build" -C RelWithDebInfo -j 4 --output-on-failure
}
# For each ASan architecture, prepend the matching MSVC runtime before testing:
# <MSVC 14.44.35207>/bin/Hostx64/x64 or .../x86, respectively, on PATH.
& "$env:TEMP\icarus-ui-analysis-asan64\RelWithDebInfo\movie_startup.exe" "$env:TEMP\icarus-ui-87220.cfx"
& "$env:TEMP\icarus-ui-analysis-asan86\RelWithDebInfo\movie_startup.exe" "$env:TEMP\icarus-ui-87220.cfx"
# Both startup diagnostics return 1 for the explicitly reported NewMethod blocker.
```

External logs: `icarus-ui-equality-{tools,asan64,asan86,suite64,suite86}.build/.ctest` and `icarus-ui-equality-{asan64,asan86}.startup` below the temporary directory. No proprietary assets, generated captures or dependencies were added. Next measured startup task: implement ActionNewMethod with real method lookup, instance/prototype initialization and constructor return semantics, tested independently of ActionNewObject. Then continue to the next explicit missing behavior. Registered clip constructors, child actions/events, HTML/text formatting, timers/input, the game bridge and engine rendering integration remain necessary.

### The main menu in the engine, 2026-12-30

The engine starts with the retail main menu, on x64 and Win32. It is read from the game archive, drawn with D3D11, and reacts to keyboard and mouse. New Game loads the first level and Exit Game ends the program. This entry also covers steps between the last entry and this one that were not recorded: the rest of the opcodes, clip classes, input, `MoviePlayer`, `MenuHost`, `Dx11MovieRenderer` and `EngineMenu`. The end of [game/ui/Movie/README.md](../game/ui/Movie/README.md) describes the parts as they are now.

What was added to finish it:

* **Interpreter**: timers, `try`/`catch`/`finally`/`throw`, `TargetPath`, `SetProperty`, `swapDepths`, text field `autoSize`, boxed primitives and `MovieClipLoader`. Every opcode in the menu movie is now supported. Writes of NaN to position, scale and alpha are ignored.
* **Missing functions** no longer stop the movie. They give undefined, as in Flash, and are named once. Unknown opcodes, damaged code and limits still stop it.
* **Scaling grids** (tag 78): buttons keep their corners. Before, labels stuck out of them.
* **Options** have values, see `MenuSettings.h`.
* **Sounds**: `PlaySound` starts the sound at that position in the list of the movie's descriptor.
* **Speed**: decoded code and timeline frames are kept. On this machine a menu frame took about 11 ms of script and timeline work before and takes about 4.5 ms now. The slowest of 10,000 took 19 ms on x64 and 34 ms on Win32. These are single runs of RelWithDebInfo builds, two of them at the same time. GPU time and drawing in the engine were not measured.
* **Shapes beside the stage** are dropped in `MoviePlayer::frame` before either renderer sees them. In the main menu that is 1499 of 1837 draws. 84 frames of the software renderer, taken while keys moved through the menu, are the same to the byte as before. The GPU renderer on Windows was not measured.

Taken from DXHRDC.exe and the shipped data:

* `Math.min(a, b)` and `Math.max(a, b)` give `b` when either is NaN (0x904a00, 0x904990). Spinners need this before they have options.
* The field of view is a position: 0 to 5 for 75 to 100 degrees. The list comes through a callback while the request still runs (0x7df1bb).
* `PlaySound` uses only the number (0x7315f7, 0x729600). The count is at 8 in the descriptor and the list at 0xc. It holds data ids.
* Starting values and ranges of the options.

Assumed: `loadClip` of a file we do not have reports `URLNotFound`, and an interval runs at most once per frame.

Checks. The runs use MSVC 19.44, RelWithDebInfo, Rust off:

```sh
cmake --build <build> --clean-first
ctest --test-dir <build> -j 4 --output-on-failure
# AddressSanitizer builds: the collision, script, sound, object and all movie tests
# In the engine, with BIGFILE set and ICARUS_AUDIO=miniaudio:
ICARUS_MENU_SMOKE=idle dxhr    # also newgame, exit, back
# Without the engine, see the README of game/ui/Movie:
movie_menu <outershell> <database> <locals> out.png --wait 10000
```

* CTest: 37/37 x64, 39/39 Win32. AddressSanitizer: 21/21 on both, including all seven movie tests. `tests/movie_script.cpp` is new. It found that a timer with a plain function stopped the movie, which is fixed.
* The four engine runs pass on both widths. `newgame` loads the level and runs 90 frames of it. `back` opens New Game, returns and exits. The menu frames are identical: checksum `f8be4241e9278f4e` at frame 60 and `dbbd8d330e127bb8` at 120. The runs ignore real mouse and keyboard, because touching the window made two of them fail.
* One captured engine frame was looked at: buttons, labels and background are right.
* `movie_menu` visited every page by keyboard, changed sliders, switches and spinners, started a game as Normal and as Hard, and used mouse clicks and the wheel (x64). 10,000 idle frames on both widths ended with the same picture and no growth in objects.
* Hangar and Sarif HQ draw the same frames as before.

Gaps:

* Options are not saved and change nothing in the engine. Volumes do not affect sound.
* The video page and the language settings have no service behind them. They are reported as `no such service`.
* Load is disabled, because there are no saved games. Tutorials, Credits, Making Of and the key bindings open nothing. Their movies or services are missing, and stderr names them.
* Sounds start, but nobody listened to them. The default volume of sounds is still unknown, see [AUDIO.md](AUDIO.md).
* Not drawn: blend modes 2 and 8, strokes, and turning in 3D (`_xrotation`). Edges are not smoothed.
* Tutorials called `concat` on something that was no array here. That was `arguments`, which is an array since 2026-12-31.
* Only this movie runs. The HUD, pause menu, computers and other movies were not tried, and the language is English.

Not run: comparison with the retail menu side by side, real mouse and keyboard in the last build, a gamepad, other window sizes than 624x441 in this build, FMOD, Rust, GNU, Linux and Switch.


### First in-game screens, 2026-12-30

The movie loader now selects an explicit movie data ID (default 87220 retains the main menu). `globalscaleformdatabase.drm` supplies the in-game screens. In-engine health-bar 87489 and reticle 87499 run as independent transparent layers after a level loads. No health, ammo, equipment, target or radar values are sent. Their own authored empty state can therefore be invisible. This is not a complete HUD: there is no shared movie hierarchy/API registration or radar layer yet. Controller movie 87480 starts independently in the diagnostic tool, but is not the engine's HUD compositor.

Escape in gameplay opens authored PC pause movie 87518, releases the cursor, stops gameplay time and script/scenario processing, and keeps the UI ticking. Resume restores control. The pause movie is drawn above editor overlays, with letterboxing. Its texture remains alive through submission of the frame that resumes gameplay; deleting it immediately after queuing AddImage caused an access violation and was corrected. Escape also dismisses the screen. Save/load availability queries return false because those services do not exist. Popup-dependent actions, return to title, settings effects and complete pause audio remain unfinished. ExitGame is forwarded if the movie reaches that service, but its confirmation flow has not been validated. Audio playback is not globally suspended by this change. No manual desktop input test was made.

Two loading assumptions blocked these movies: resource counts begin at the next four-byte boundary after the compressed movie, and movie descriptors can be embedded inside another DTP section. The resource reader now uses the container's actual alignment, accepts repeated identical named references, rejects conflicting IDs, and reads strings/sounds relative to each descriptor. The English font library is also registered at the observed four-parent import URL. Null/undefined AVM1 enumeration produces only its null sentinel, allowing the root HUD controller to enumerate its absent parent. Synthetic checks cover all resource padding lengths, invalid padding, enumeration, and sound descriptors at section offset zero and offset 0x100. `movie_menu --movie <id>` exposes the same loader for diagnostics.

Verified MSVC 19.44, RelWithDebInfo, Rust off. Clean engine builds were followed by final source rebuilds after header changes (the source-junction dependency issue still applies). Full standalone suites passed 34/34 x64 and 36/36 Win32 in the shared gameplay tree. Movie tools passed 7/7 before adding movie_script to their CMake tests; AddressSanitizer tools including movie_script passed 8/8 on each width. The ASan builds were cleaned for shared movie layouts before the final targeted changes. Engine UI smoke runs on each width returned 0: New Game loaded det_sarifhq_rail_tutorial, the test opened pause after five world frames, accepted Resume after sixty UI frames, and completed ninety world frames excluding the paused interval. Frame-120 DX11 backbuffer captures matched byte for byte between widths and were visually inspected. This uses the application's input handler and renderer readback, not OS keyboard/mouse automation. Pause ambience sound 87419 is unavailable; shared HUD registration, optional child controller calls, object.concat and popup movie requests remain reported.

Commands (all build directories and captures are external):

```powershell
cmake --build "$env:TEMP/icarus-ui-engine64" --config RelWithDebInfo --clean-first --parallel 4
cmake --build "$env:TEMP/icarus-ui-engine86" --config RelWithDebInfo --clean-first --parallel 4
# Final incremental rebuild after the changed sources/headers settle.
# For each architecture, launch from its build directory with BIGFILE set:
$env:ICARUS_MENU_SMOKE = 'pause'
$env:ICARUS_SCENE_CAPTURE = Join-Path $env:TEMP 'icarus-ui-pause-engine64'
# Start-Process <build>/RelWithDebInfo/dxhr.exe -WorkingDirectory <build> -PassThru;
# retain its Handle, WaitForExit(), inspect ExitCode.
foreach ($build in @('icarus-ui-tests64','icarus-ui-alias86')) {
    cmake --build "$env:TEMP/$build" --config RelWithDebInfo --clean-first --parallel 4
    ctest --test-dir "$env:TEMP/$build" -C RelWithDebInfo -j 4 --output-on-failure
}
# Matching MSVC ASan runtime on PATH for each width:
# cmake --build <asan-tools> --config RelWithDebInfo --clean-first --parallel 4
# ctest --test-dir <asan-tools> -C RelWithDebInfo --output-on-failure
```

Logs: temporary `icarus-ui-hud-{engine64,engine86,tools,asan64,asan86,suite64,suite86}*` and `icarus-ui-pause-engine{64,86}*`. No assets or captures were added to the repository. No animation graph files were changed by this UI work. Next: shared HUD movie/API composition, real data bindings as gameplay systems become available, popup movies and complete pause actions, then manual input/audio checks. Linux, ARM64, consoles, retail visual equivalence and GPU timing were not tested.


### Pause confirmations, return to title and interaction prompts, 2026-12-30

`PauseSession.h` connects Exit Game and Exit to Main Menu to the confirmation window already exported by pause movie 87518. The first request queues `mainPauseMenu_mc.loadWindowId(10, {actionIdOnConfirm: 0 or 1})` after the current event returns. The script constructs Window_Popup, supplies its localized question/buttons, and processes accept/cancel. The host centers the window using its measured bounds and ancestor transforms, dims the windows behind it, and restores them after cancellation. Only a matching second request from that live window commits the action. Pointer targeting and clip mouse-move handlers are restricted to the modal subtree while it is live; mouse events are routed to its authored doHitTestClick/doMouseMove methods. This fixes a reproduced click-through where Cancel also activated Exit underneath. The subtree restriction is cleared when the popup is removed. Duplicate confirmations are delivered once. A held accept key cannot accept the new window; release and a fresh press are required. The Win32 boundary also rejects repeated accept messages while confirmation is shown. Escape reaches the script's topmost window, so it cancels confirmation before it can resume gameplay.

Return to title is a new deferred Gameloop action. At the next frame boundary, it clears terrain render instances, destroys scenarios, unloads streamed levels, releases resources and UI references into them, clears objective/sticky/pickup state, and constructs a fresh main menu. New Game reloads objectives and the level. It does not create save data. The inspector's selected mission moved out of a function-static slot so it can be cleared before objective destruction. Existing unrelated gameplay and animation edits remain intact.

Visual inspection also exposed an authored sample health value of 100. The health movie is now kept off the world overlay until real health data is available; its standalone loader remains supported. The reticle layer remains unbound. Editor mouse/navigation input is disabled behind the pause modal.

The world interaction hint now displays the actual bound action key and localized Use (string 13744) in a readable panel. It is generated from the existing nearest usable target picker each frame and uses the same target for the existing action input. No hint is drawn while paused, typing, looking away or out of range. Player-facing object-name metadata has not been verified; the hint deliberately has no target name and does not expose internal asset names. The research probes did not establish a name field and were removed. The underlying picker still uses the existing box/occlusion/range/facing/script checks; this work does not change doors' behavior or claim retail raycast equivalence.

Original synthetic movie-script fixtures exercise modal input isolation/restoration, deferred open/accept, cancel/reopen, the two distinct actions, wrong-action rejection, duplicate rejection, held-key/release handling, bounds-based centering under a scaled/translated parent, and restoring the lower window's alpha. Tools and ASan tools passed 8/8 on x64 and Win32. Full standalone suites passed 34/34 x64 and 36/36 Win32 in the shared tree (MSVC 19.44, RelWithDebInfo, Rust off). Synthetic native DX11 fill/mask/straight-alpha checks passed on hardware and WARP; the debug layer is unavailable (debug=0). The interpreter now has a pointer-subtree API for modal targets. An asset-backed x64 ASan run exposed a stack overflow at pause startup. Splitting native dispatch out of ordinary recursive script calls reduced stack use without raising the process stack reserve or relaxing VM limits. Clean ASan tools passed 8/8 on both widths after this fix; each also loaded the owned pause movie and ran keyboard open, mouse Cancel, reopen and mouse Accept with one confirmed action and no sanitizer report. The resulting CPU captures matched byte for byte. Relevant engine sources and full suites were rebuilt after the final interpreter change.

The opt-in engine smoke runner now has modes pause, pause-cancel, pause-title, pause-exit, pause-mouse and prompt. The pause cases cover repeated resume, repeated cancel/reopen before resume, two title/New Game cycles with zero live streamed units on each title return, confirmed quit, and mouse cancel/reopen/accept through the engine's client-coordinate input path. All six modes returned 0 on both widths. The prompt case finds a real usable section in the installed Sarif HQ scene, positions a test camera, observes `[E] Use`, then moves out of range and checks that the target is cleared. These are application input/scene tests and GPU backbuffer readbacks, not OS desktop automation or manual play. The test camera is confined to the prompt mode.

```powershell
# Existing external MSVC engine builds, both architectures:
cmake --build "$env:TEMP/icarus-ui-engine64" --config RelWithDebInfo --parallel 4
cmake --build "$env:TEMP/icarus-ui-engine86" --config RelWithDebInfo --parallel 4
# With BIGFILE set to the installed archive, launch from each build directory:
foreach ($mode in @('pause','pause-cancel','pause-title','pause-exit','pause-mouse','prompt')) {
    $env:ICARUS_MENU_SMOKE=$mode
    $env:ICARUS_SCENE_CAPTURE=Join-Path $env:TEMP "icarus-ui-actions-$mode-64"
    # Start-Process <build>/RelWithDebInfo/dxhr.exe -WorkingDirectory <build> -PassThru;
    # retain its Handle, WaitForExit(), inspect ExitCode. Repeat for Win32.
}
foreach ($build in @('icarus-ui-tests64','icarus-ui-alias86')) {
    cmake --build "$env:TEMP/$build" --config RelWithDebInfo --parallel 4
    ctest --test-dir "$env:TEMP/$build" -C RelWithDebInfo -j 4 --output-on-failure
}
# Movie tools: same commands for icarus-ui-tools and icarus-ui-analysis-asan64/86.
# For ASan prepend the matching MSVC Hostx64/x64 or Hostx64/x86 runtime to PATH.
& "$env:TEMP/icarus-ui-tools/RelWithDebInfo/movie_menu_dx11.exe"
$env:ICARUS_MOVIE_WARP='1'
& "$env:TEMP/icarus-ui-tools/RelWithDebInfo/movie_menu_dx11.exe"
```

Pause-confirmation GPU captures matched across architectures. Prompt-panel pixels matched; the complete world frames differed, and gameplay time in these UI runs uses measured frame time, so they do not establish whole-world rendering equivalence. Captures were visually inspected. Logs/captures remain external: `icarus-ui-pause-actions-*`, `icarus-ui-actions-final-<mode>-<width>*`, `icarus-ui-confirm-asan64/86*`. The diagnostic `movie_menu` uses the same confirmation policy for movie 87518 and adds `--catalog <key-or-exact-text>` for inspecting its bound localization. No proprietary assets, extracted scripts or captures were added. Remaining work includes the shared popup-system movie used by settings, complete HUD composition, verified target names, save/load, settings persistence, pausing audio and manual keyboard/mouse checks. Existing optional controller, object.concat and unavailable ambience diagnostics remain visible. Linux/ARM64/consoles and a retail visual comparison are unverified.


## Applied settings and live objectives journal (2026-12-30)

Title, pause and overlay movie hosts now share one `MenuSettings` model. `SettingsStore` loads physical values from `%LOCALAPPDATA%/Icarus/settings.cfg` on Windows (XDG/HOME fallback on non-Windows, not tested here). `ICARUS_SETTINGS_FILE` overrides the file for isolated tests. Saves debounce for 0.3 seconds of quiet and flush on orderly exit; no change means no write. The bounded, versioned text format rejects unknown/duplicate keys, nonfinite values, invalid booleans and out-of-range values transactionally. A damaged existing file is backed up as `.invalid[.N]` before replacement. A temporary sibling is flushed/closed, then replaced with `MoveFileExW(REPLACE_EXISTING | WRITE_THROUGH)` on Windows. Orphan temporary files are ignored. This is not a tested power-loss guarantee or concurrent-profile merge mechanism.

The engine consumes horizontal FOV 75?100 degrees as vertical projection radians at the current aspect ratio. Mouse sensitivity scales the old response around the default 64; X/Y sensitivity and Y inversion apply as well. Subtitle visibility gates the existing stream-caption path; it does not add conversations or fix caption lifetime. ShowPrompts/ShowReticle gate the existing HUD layers. Other stored options still need engine consumers, including brightness/contrast, aim assist, vibration and objective locators. Difficulty persists as a preference; full difficulty-dependent gameplay is not implemented.

`AudioMix.h` supplies game-thread-owned effects/music/dialog gains. Every `VoiceImpl::Update` applies its category gain through the backend channel API, including voices that are already playing. Wave voices default to effects; explicit music streams use music; SoundPlex streams carrying subtitle metadata use dialog. Untagged dialogue/music may remain on effects. Backend routing is tested with a recording device; manual listening and complete authored category classification remain open. Audio still plays during pause.

`ObjectivesView` is a read-only native journal: the normal Input_Objectives binding (U on the current Windows defaults) opens/closes it, Escape and its Close button close it, and current/finished tabs select missions. It displays localized mission/objective names, descriptions, states and primary/secondary groups. Unassigned/deleted entries stay hidden; an empty manager shows an honest empty state. Selection retains a stable mission data ID, resolves it each frame and resets on title return. The journal pauses gameplay input/time, releases the pointer and restores the previous camera-control mode. A fresh New Game can have no assigned mission because scenario startup/progression remains incomplete. The authored movie 87479 was inspected locally but stops on an unsupported `<b>` HTML tag in its PC legend (byte 93469/opcode 79); mixed rich text/font runs are still required before integrating that movie. No style is silently discarded.

Changed sources: `MenuSettings`, `SettingsStore`, `MenuHost`, `EngineMenu`, new `ObjectivesView`, `spinnycube.cpp`, the voice/stream category boundaries, CMake source lists, diagnostic `movie_menu`, and synthetic movie/audio/native-method tests. The animation agent's files were preserved.

Verification used MSVC 19.44, RelWithDebInfo, Rust disabled, x64 and Win32. Both engine builds were cleaned first after shared class/header changes; the final source edits were rebuilt incrementally. Final full suites passed **34/34 x64**, **36/36 Win32**; tools **8/8**. Both movie ASan suites passed **8/8**, and separate ASan native-method/audio checks passed **2/2** on each architecture. MSVC AddressSanitizer used `/fsanitize=address /Zi`, matching Hostx64/x64 or Hostx64/x86 runtime on PATH. The first Ninja sanitizer rebuild lacked the MSVC INCLUDE environment and failed to find standard headers; rerunning under the matching `vcvarsall.bat` fixed it. An initial persistence test incorrectly assumed Windows must report a nonexistent child of a regular file as a load error; it now verifies the material behavior: saving fails and preserves the obstructing file. No production workaround was added for that assertion.

```powershell
foreach ($build in @('icarus-ui-engine64','icarus-ui-engine86','icarus-ui-tests64','icarus-ui-alias86','icarus-ui-tools','icarus-ui-analysis-asan64','icarus-ui-analysis-asan86')) {
    cmake --build "$env:TEMP/$build" --config RelWithDebInfo --clean-first --parallel 4
}
# Following final source edits, build again without --clean-first.
foreach ($build in @('icarus-ui-tests64','icarus-ui-alias86','icarus-ui-tools','icarus-ui-analysis-asan64','icarus-ui-analysis-asan86')) {
    ctest --test-dir "$env:TEMP/$build" -C RelWithDebInfo -j4 --output-on-failure
}
# Each from the matching MSVC developer environment (x64 or x86):
cmake --build "$env:TEMP/icarus-native-x64-debug-asan" --target audio_checks native_checks --parallel 3
ctest --test-dir "$env:TEMP/icarus-native-x64-debug-asan" -R '^(native_methods|audio_checks)$' --output-on-failure
cmake --build "$env:TEMP/icarus-native-msvc86-asan" --target audio_checks native_checks --parallel 3
ctest --test-dir "$env:TEMP/icarus-native-msvc86-asan" -R '^(native_methods|audio_checks)$' --output-on-failure
& "$env:TEMP/icarus-ui-tools/RelWithDebInfo/movie_menu_dx11.exe"
$env:ICARUS_MOVIE_WARP='1'
& "$env:TEMP/icarus-ui-tools/RelWithDebInfo/movie_menu_dx11.exe"
```

Persistence fixtures exercise two movie hosts sharing values, normalization/projection, file round trips, rejected malformed/duplicate/future inputs without partial mutation, recovery backup, orphan temporary files and a blocked destination that retains its original content. Audio checks change three gains independently while recorded voices play. Native-method fixtures exercise real manager transitions and journal filtering with original synthetic resource data.

The locally installed authored Options/Audio screen was navigated using `movie_menu --settings <temporary-profile> --key 40 --key 13 --key 40 --key 13`, then five Left presses, three Down presses and Right. It wrote MusicVolume=102 and Subtitle=0. A fresh diagnostic process reopened the same screen without altering the file. Fresh x64 and Win32 engines then loaded that exact profile: music gain 0.797, subtitles off, default mouse gain 1 and horizontal FOV 75. Separate profiles with FOV 90, mouse raw 128, effects/music/dialog 96/32/64 and subtitles off produced vertical FOV 1.230458 at 624x441, mouse gains 2/2 and category gains 0.75/0.25/0.5. Real profile files were never used by automation.

Both engines passed the new `ICARUS_MENU_SMOKE=objectives` mode. It injects the bound objectives input at the producer boundary, tests an empty journal, closes by the binding, assigns one installed objective **only in this opt-in test session**, reopens a populated journal and closes with Escape. Checks assert paused time/control and capture frames 300/301 with `ICARUS_SCENE_CAPTURE`. The installed objective displayed its real localized name/description. These are application input checks, not OS desktop automation or manual play. Empty/populated 624x441 captures were visually inspected on x64. Across widths their whole frames differed in 7545/587 pixels respectively; the translucent background includes a world using measured time, so no pixel-equivalence claim is made. Six previous modes (`pause`, `pause-cancel`, `pause-title`, `pause-exit`, `pause-mouse`, `prompt`) also returned 0 on both widths with isolated nondefault settings. DX11 hardware and WARP fixture probes both passed with debug=0. `git diff --check` passed (existing line-ending warnings only).

Logs/captures/profiles remain outside the checkout: `icarus-ui-settings-*`, `icarus-ui-authored-*`, `<build>-settings*.build/test`, and `<native-build>-ui-settings.build`. Missing language services, shared settings popups, controller callbacks, `object.concat`, unavailable pause ambience and targeting services remain visible diagnostics. Graphics API validation layers, manual listening/input, Linux, ARM64 and consoles remain unverified. Shared HUD composition, authored rich text, unsupported option consumers and mission progression/notifications/save games remain open.

## Check of settings and objectives, and the missions screen (2026-12-30)

The settings and journal work above was verified on the tree with the animation changes, on x64 and Win32:

* The smoke modes pause, pause-cancel, pause-title, pause-exit, pause-mouse, prompt and objectives passed, each with its own settings file.
* In movie_menu, Options opens from the pause movie, and so do its four pages. Field of view set there to 90 was saved and used by a fresh engine (x64). A damaged file was reported and left in place.
* Automatic runs (scene and menu smoke, scene cycles) now ignore the settings of the player unless ICARUS_SETTINGS_FILE is set. Before, their pictures depended on them.

The journal drawn with ImGui is for debugging only. The game has its own screen, movie 87479 of globalscaleformdatabase.drm. A temporary prototype ran it with made-up data and was removed. What it showed:

* `_root.MainMissionsLog` has `addMission(id, index, title, description, category, contentState, state)`, `addObjective(missionId, id, title, description, category, state, isOptional)` and `IScaleformInterface_onControllerReady()`.
* DXHRDC.exe (0x7F6E70 to 0x7F7450) skips missions and objectives that are not assigned. For a mission it passes its data id, Mission::getMissionIndex, name, description, 1 for a main mission and 2 for a side quest, m_dword18, and 6 if it is the active one, else its state. Then for each of its objectives: the id of the mission, its own id, name, description, 1 if primary else 2, its state and 0.
* The player stops at the `<b>` of the key legend (`<font color="#CC841B"><b>F1</b></font> null`), which needs more than one style in a text field.
* It draws nothing while blend mode 2 (layer) is reported as unsupported. Drawn as normal, the lists and objectives appear.
* With both let through, some text is cut off: the title and descriptions of the right panel, and the first letter of objective names. The cause is not known.
* It asks for `HasMissionsCompleted`, which was missing.

Left to do: mixed styles and bold, the layer blend mode, the clipped text, the feed from ObjectiveManager, keys and closing in the engine. Not checked: manual keyboard and mouse use, sound levels by ear, how retail looks.

## Missions movie integration (2026-12-30)

The U binding now opens movie 87479 from the installed archive. `MissionsData.h` copies assigned missions and objectives from `ObjectiveManager` into bounded, pointer-free rows. `EngineMenu` calls the movie's `addMission`, `addObjective` and controller-ready methods, and supplies `HasMissionsCompleted`. The player handles rich text runs and bold text, and the DX11 and CPU renderers handle the layer blend path. The movie can be closed with U or Escape. Initialization or rendering failure falls back to the existing debug journal. The opt-in objectives smoke mode opens empty and populated movies, closes both, and captures the CPU movie preview and engine frame.

MSVC 19.44 RelWithDebInfo builds linked for x64 and Win32. The standalone suites passed 37/37 x64 and 39/39 Win32; movie tools passed 8/8. Installed-asset objectives smoke runs completed both open/close rounds on x64 and Win32, with a populated list. The x64 capture shows the mission row, but no mission detail panel. An automatic click at client coordinate (170,145) did not establish selection. `showMissionInfo` is currently acknowledged without behavior, and the movie reports a missing `object.onListClosed` function. Selection, detail display, live updates while open, and manual keyboard/mouse checks remain open. No retail visual comparison or sound listening was done. Captures and logs are under the external `icarus-missions-screen-work-20261230` directory.

Follow-up tracing narrowed the selection problem. The click lands on `missionItem0_mc` at movie coordinate (349,205); its clip has `onRollOver` but no `onPress` or `onRelease`. The movie tracks that clip in `list_mc.m_currentlySelectedItem`. The global Mouse broadcaster has two listeners with `onMouseDown` handlers. `MainMissionsLog.m_infoBoxReady` and `m_listReady` are true; `missionInfo_mc` exists, is visible, and has `displayInfo`. An Enter key changed the row's label from Inactive to Active and requested the unsupported `MissionsLog_ToggleMission` service, but did not show details. Right key, a click on the arrow, and direct diagnostic calls to the selected item's `open` and `mousePressed` methods also left the detail panel blank. Exporting its cyclic mission object through the host value API fails by design. A temporary VM-internal call passed that same object from `getMission()` to `displayInfo()` without export or errors, but the panel still remained blank. All temporary probes were removed from source. Next inspect `displayInfo`'s changes to the info clip's display subtree and its draw commands, then compare the runtime frame to the authored movie's expected timeline state.

## Main checkout integration (2026-12-30)

The missions screen and animation work were merged with the main checkout's equipment and augmentation changes, leaving all changes unstaged. Clean MSVC 19.44 RelWithDebInfo engine builds linked on x64 and Win32 with `ICARUS_TESTS=ON` and `ICARUS_DX11_PROBE=ON`. `ctest --test-dir <build> -j 4 --output-on-failure` passed 37/37 x64 and 39/39 Win32. With the installed archive set as `BIGFILE`, `ICARUS_MENU_SMOKE=objectives` opened and closed empty and populated missions on both widths. The mission detail panel remains incomplete as described above. Logs and captures stayed outside the checkout.

## Mission details (2026-12-31)

Work continued in a separate worktree based on `057898b` with the main checkout's existing unstaged source changes copied into it. The main checkout was not changed. The live scene trace found that `infobox_mc.info0_mc` already held the installed mission title, primary objective title and description after controller-ready. `infobox_mc` itself remained at alpha 0 through the populated smoke run, which explained the blank panel. After mission data loads, the engine now reveals that authored parent panel when at least one mission is assigned; the empty journal still leaves it hidden. This does not establish how the retail controller animates the panel.

The first visible capture exposed compressed and clipped text. DefineEditText's signed indent was read as unsigned (`-4` became `65532`), and the movie VM treated TextField `_width`/`_height` writes as matrix scaling. Parsing the signed indent and resizing the TextField layout box instead leaves the mission title, objective title and full description readable. Synthetic runtime checks cover the signed indent and verify that dimension writes resize the box without scaling the field. The populated CPU captures were visually inspected on both x64 and Win32; the x64 DX11 engine capture also showed readable details over the world. An opt-in two-mission smoke run on each width assigned two installed missions and injected a click on the first row. Both captures showed the first mission's details. A separate x64 run clicked the second row and showed the second mission's distinct objective details. A Down key diagnostic did not switch rows. Live updates, the `showMissionInfo` callback, manual input, retail visual comparison and other platforms remain unverified.

MSVC 19.44, RelWithDebInfo, Ninja, Rust disabled for engine builds. Build products, settings, logs and captures stayed under external `<build64>`, `<build86>`, `<engine64>`, and `<engine86>` directories. Commands (the engine commands ran after `VsDevCmd.bat -arch=amd64` or `-arch=x86`):

```powershell
cmake -S tests -B <build64> -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DICARUS_DX11_PROBE=ON
cmake --build <build64> -j 4
ctest --test-dir <build64> -j 4 --output-on-failure  # 38/38
cmake -S tests -B <build86> -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DICARUS_DX11_PROBE=ON
cmake --build <build86> -j 4
ctest --test-dir <build86> -j 4 --output-on-failure  # 40/40
cmake -S . -B <engine64> -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DICARUS_TESTS=ON -DICARUS_DX11_PROBE=ON -DICARUS_RUST=OFF
cmake --build <engine64> --target dxhr -j 4
cmake -S . -B <engine86> -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DICARUS_TESTS=ON -DICARUS_DX11_PROBE=ON -DICARUS_RUST=OFF
cmake --build <engine86> --target dxhr -j 4
$env:BIGFILE = '<installed archive>'
$env:ICARUS_MENU_SMOKE = 'objectives'
$env:ICARUS_SETTINGS_FILE = '<external temporary profile>'
$env:ICARUS_SCENE_CAPTURE = '<external capture prefix>'
Start-Process -FilePath <engine64>\dxhr.exe -WorkingDirectory <engine64> -Wait -PassThru  # exit 0
Start-Process -FilePath <engine86>\dxhr.exe -WorkingDirectory <engine86> -Wait -PassThru  # exit 0
# For a two-mission run, set ICARUS_MISSION_SMOKE_TWO=1 before either Start-Process call.
git diff --check  # passed
```

The one- and two-mission smoke runs opened and closed their journals, and reported `Journal smoke: bound-key and Escape cycles passed`. No AddressSanitizer run was needed for these text layout and menu changes; no resource lifetime code was changed. Rust, Vulkan and Switch paths were not exercised.

Again after merging it with the faces and the first level trace, on 2026-12-31: 39/39 CTests on x64 and 41/41 on Win32, the standalone tests under AddressSanitizer 36/36 and 38/38, and all 94 units of `tools/level_runs.py` with the same pictures on both widths. Both journal runs passed on both widths, and the details of the first mission were looked at in their pictures.

## Live health HUD (2026-12-31)

The engine now loads the authored health movie 87489 alongside the existing
reticle layer. `HealthSystem` exposes read-only base, extra and maximum extra
health. `EngineMenu::setHealth` sends those three values to the movie's
`initHealth` method once and `SetHealth` when they change. It runs before the
movie is drawn, so the authored sample value is never shown as player health.
The existing plain number remains a fallback if the health movie fails to
load, update or render. The movie's energy bar was hidden at first and gets
the energy of the player since 2027-01-01 (`EngineMenu::setEnergy`), which has
not been looked at in the game. The checks below are from before that. The health and reticle remain
independent overlay players, not a complete shared HUD compositor.

Inspection of the locally installed movie found the methods and counter at
`_root.mainHealthBar_mc.healthBar_mc`. In an external diagnostic run, calling
`initHealth(100,0,0)` then `SetHealth(25,0,0)` changed the visible counter from
`100` to `025`; the energy clip stayed hidden for another 30 frames. Its
picture was inspected outside the checkout. This establishes that the movie
accepts live values, not the retail timing or full health bar behavior.

MSVC 19.44, RelWithDebInfo, Ninja, Rust disabled. From the corresponding x64
and x86 developer shells:

```powershell
cmake -S . -B <build-dir>/ui-health-engine64 -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DICARUS_TESTS=ON -DICARUS_DX11_PROBE=ON -DICARUS_RUST=OFF
cmake --build <build-dir>/ui-health-engine64 --target dxhr movie_runtime movie_script health_checks -j 4
ctest --test-dir <build-dir>/ui-health-engine64 -R "movie_runtime|movie_script|health" --output-on-failure
# Repeat with <build-dir>/ui-health-engine86 in the x86 shell.
# For the installed run, set BIGFILE to the owned archive and set
# ICARUS_MENU_SMOKE=prompt, ICARUS_HEALTH_HUD_SMOKE=1,
# ICARUS_AUDIO=silent, ICARUS_SETTINGS_FILE to an external profile.
# For readback, set ICARUS_SCENE_CAPTURE to an external capture prefix.
# Start dxhr.exe from its build directory with Start-Process -Wait -PassThru.
```

The focused tests passed 3/3 on each width. Installed prompt smoke runs exited
0 on x64 and Win32, reported the health movie active with base `100`, extra
`0`, maximum extra `100`, and completed the 90-world-frame prompt checks.
External x64 and Win32 frame captures were inspected: the health counter
appears at the upper left and the sample energy cells are absent. A 108x32
pixel crop around the HUD at frame 140 was not byte-identical across widths
(2068/3456 RGB pixels differed, maximum channel difference 27), so visual
inspection does not establish exact readback equivalence. The movie still reports
missing `IRegisterApiPathUpdate` and `IRegisterGlitchObject`; reticle targeting
services are also missing. No manual damage/regeneration check or retail HUD
comparison was performed. Captures, raw movie data and logs stayed outside
the checkout.

Full engine builds and suites passed after the change: 45/45 CTests on x64,
47/47 on Win32. The DX11 standalone probes are included in those counts. The
same three focused tests passed 3/3 under MSVC AddressSanitizer Debug on each
width, without graphics hardware tests in those sanitizer runs:

```powershell
cmake --build <build-dir>/ui-health-engine64 -j 4
ctest --test-dir <build-dir>/ui-health-engine64 -j 4 --output-on-failure
# Repeat with <build-dir>/ui-health-engine86 in the x86 shell.
cmake -S tests -B <build-dir>/ui-health-asan64 -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS="/fsanitize=address /Zi"
cmake --build <build-dir>/ui-health-asan64 --target movie_runtime movie_script health_checks -j 4
ctest --test-dir <build-dir>/ui-health-asan64 -R "movie_runtime|movie_script|health" --output-on-failure
# Repeat with <build-dir>/ui-health-asan86 in the x86 shell.
git diff --check
```

No Vulkan engine path, Linux, ARM64 or Switch run was made for this HUD change.

## DX11 brightness and contrast consumer (2026-12-31)

The saved Options Brightness and Contrast values now affect the final DX11
image after all engine draw lists and before Present. `DisplayAdjustment`
copies the backbuffer into a temporary shader resource, draws a full-screen
triangle back into it, and restores the DX11 bindings it changes. The copy is
recreated on frame size or format changes; no swap-chain backbuffer is retained
across resize. Default Brightness `0.05` and Contrast `0.5` skip the pass,
preserving the original image and its cost.

The transformation is an explicit Icarus approximation in normalized display
RGB: `(source - 0.5) * (Contrast / 0.5) + 0.5 + Brightness - 0.05`, clamped to
`[0, 1]`. Alpha is preserved. The retail transfer curve and color space have
not been measured. The pass supports single-sample BGRA8/RGBA8 DX11 targets;
unsupported targets report an error. macOS uses the same pass with compiled
shaders ([MACOS](MACOS.md)). On other builds, nondefault values are reported as
unavailable. The UI slider and persistence code already existed.

The work started from `057898b` in a separate `ui-brightness-contrast` worktree,
then the branch advanced to `1ed263b` after the main repository gained the
video, cinematic, health and movement changes. Only one conflict in the main
loop's smoke-mode variables needed resolution. No other worktree was edited.

The focused WARP test uses original synthetic 2x2 pixels to check neutral byte
identity, changed RGB with unchanged alpha, invalid input and restored render
target/viewport. A replacement 3x1 target checks recreation after resize. It
passed on x64 and Win32. Both engine widths initially
passed installed idle-menu runs with neutral and adjusted isolated profiles.
Within one frame, neutral before/after hashes were
`f8be4241e9278f4e`/`f8be4241e9278f4e`. Brightness `0.1`, Contrast `0.8`
gave `f8be4241e9278f4e`/`6a28a90da6986eb4`. The same pair appeared on
both widths. Profiles, build products, logs and any captures stayed outside
the checkout. These checks show that saved values reach DX11 output; they do
not compare picture quality with retail.

MSVC 19.44, RelWithDebInfo, Ninja, Rust disabled. Commands for each width,
using the corresponding `VsDevCmd.bat -arch=amd64` or `-arch=x86` shell:

```powershell
cmake -S tests -B <build-dir>/ui-contrast-tests64 -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DICARUS_DX11_PROBE=ON
cmake --build <build-dir>/ui-contrast-tests64 --target display_adjust -j 3
ctest --test-dir <build-dir>/ui-contrast-tests64 -R display_adjust --output-on-failure
cmake -S . -B <build-dir>/ui-contrast-engine64 -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DICARUS_TESTS=ON -DICARUS_DX11_PROBE=ON -DICARUS_RUST=OFF
cmake --build <build-dir>/ui-contrast-engine64 -j 3
ctest --test-dir <build-dir>/ui-contrast-engine64 -j 3 --output-on-failure
# Repeat with tests86/engine86 from the x86 developer shell.
# For the installed menu run, set BIGFILE, ICARUS_MENU_SMOKE=idle,
# ICARUS_DISPLAY_SMOKE=1, ICARUS_AUDIO=silent, and ICARUS_SETTINGS_FILE
# to each isolated neutral and adjusted profile before starting dxhr.exe.
```

On `1ed263b`, full engine and standalone builds and CTests passed: 46/46 on
x64 and 48/48 on Win32 in each build tree. Commands were the engine commands
above and `cmake --build <build-dir>/ui-contrast-tests64 -j 3` followed by
`ctest --test-dir <build-dir>/ui-contrast-tests64 -j 3 --output-on-failure`,
repeated with `tests86` from the x86 shell. The installed idle-menu runs also
passed on both widths. Neutral paired frame hashes were
`336d3d7a99606a3f`/`336d3d7a99606a3f`; with Brightness `0.1` and Contrast
`0.8`, they were `336d3d7a99606a3f`/`d9e9dd8a67a84bce`. The pair matched
across widths. The older hashes above are from the earlier base and are not
expected to match these after the intervening engine changes.

MSVC AddressSanitizer Debug builds of `display_adjust` passed 1/1 on x64 and
1/1 on Win32. For each corresponding developer shell:

```powershell
cmake -S tests -B <build-dir>/ui-contrast-asan64 -G Ninja -DCMAKE_BUILD_TYPE=Debug -DICARUS_DX11_PROBE=ON -DCMAKE_CXX_FLAGS="/fsanitize=address /Zi"
cmake --build <build-dir>/ui-contrast-asan64 --target display_adjust -j 2
ctest --test-dir <build-dir>/ui-contrast-asan64 -R display_adjust --output-on-failure
# Repeat with asan86 from the x86 developer shell.
$env:CARGO_TARGET_DIR = '<build-dir>/ui-contrast-cargo'
cd rust
cargo run --locked -p icarus-vulkan -- --require-validation
```

The standalone Vulkan probe passed its five synthetic cases with Khronos
validation enabled. It does not exercise this DX11 UI effect or establish
Vulkan engine integration. Manual viewing, Linux, ARM64, Switch and a retail
color comparison remain unverified.

## Combined UI changes in the main checkout (2026-12-31)

The staged health HUD work from `ui-health-hud` and brightness/contrast work
from `ui-brightness-contrast` were applied to main at `648ae70`. Their source
changes did not conflict. README, STATUS, NEXT_STEPS and this topic file were
combined so they describe both consumers. The unrelated untracked files in
main and the two source worktrees were left alone.

Reviewed again on top of the hands and faces of cinematics (`721caee`): 46/46
CTests on x64 and 48/48 on Win32, and under AddressSanitizer 42/42 and 44/44
plus `display_adjust` on both widths. The game was not started for this. The
health movie rounds down: 99.97 shows as `099`, and 0.4 as `000`.

MSVC 19.44, RelWithDebInfo, Ninja, Rust disabled for the engine. Combined
standalone focused builds and CTests passed 4/4 on x64 and 4/4 on Win32
(`display_adjust`, `movie_runtime`, `movie_script`, `health`). Both combined
`dxhr` executables linked. Installed idle-menu runs with isolated neutral
profiles exited 0 on both widths. Their paired frame hashes were
`336d3d7a99606a3f`/`336d3d7a99606a3f`. With Brightness `0.1` and Contrast
`0.8`, both widths produced
`336d3d7a99606a3f`/`d9e9dd8a67a84bce`. Installed prompt runs exited 0 on
both widths, completed 90 world frames and reported the health movie active
with base `100`, extra `0`, maximum extra `100`.

AddressSanitizer Debug focused checks passed on both widths: 3/3 movie and
health tests, and a separate 1/1 WARP display adjustment test. The tests
must run from the corresponding MSVC developer shell; a rerun without that
environment stalled and was stopped, then all checks passed with the proper
environment. The unchanged standalone Vulkan probe passed its five synthetic
cases with Khronos validation enabled. This does not test a Vulkan engine UI.

```powershell
cmake -S tests -B <build-dir>/ui-integration-tests64 -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DICARUS_DX11_PROBE=ON
cmake --build <build-dir>/ui-integration-tests64 --target display_adjust movie_runtime movie_script health_checks -j 4
ctest --test-dir <build-dir>/ui-integration-tests64 -R "display_adjust|movie_runtime|movie_script|health" --output-on-failure
cmake -S . -B <build-dir>/ui-integration-engine64 -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DICARUS_TESTS=ON -DICARUS_DX11_PROBE=ON -DICARUS_RUST=OFF
cmake --build <build-dir>/ui-integration-engine64 --target dxhr -j 4
# Repeat with tests86/engine86 from the x86 developer shell.
# For installed checks, set BIGFILE to the owned archive, ICARUS_AUDIO=silent,
# and ICARUS_SETTINGS_FILE to an isolated profile. Set ICARUS_MENU_SMOKE=idle
# and ICARUS_DISPLAY_SMOKE=1 for paired frame readback; use
# ICARUS_MENU_SMOKE=prompt and ICARUS_HEALTH_HUD_SMOKE=1 for the health run.
cmake -S tests -B <build-dir>/ui-integration-asan64 -G Ninja -DCMAKE_BUILD_TYPE=Debug -DICARUS_DX11_PROBE=ON -DCMAKE_CXX_FLAGS="/fsanitize=address /Zi"
cmake --build <build-dir>/ui-integration-asan64 --target display_adjust movie_runtime movie_script health_checks -j 3
ctest --test-dir <build-dir>/ui-integration-asan64 -R "movie_runtime|movie_script|health" --output-on-failure
ctest --test-dir <build-dir>/ui-integration-asan64 -R display_adjust --output-on-failure
# Repeat with asan86 from the x86 developer shell.
$env:CARGO_TARGET_DIR = '<build-dir>/ui-contrast-cargo'
cd rust
cargo run --locked -p icarus-vulkan -- --require-validation
```

Full integrated engine suites passed 46/46 on x64 and 48/48 on Win32 with
`cmake --build <build-dir>/ui-integration-engine64 -j 4` then
`ctest --test-dir <build-dir>/ui-integration-engine64 -j 4 --output-on-failure`,
repeated for `engine86` from the x86 shell. Full standalone suites passed
46/46 on x64 and 48/48 on Win32 with
`cmake --build <build-dir>/ui-integration-tests64 -j 4` then
`ctest --test-dir <build-dir>/ui-integration-tests64 -j 4 --output-on-failure`,
repeated for `tests86` from the x86 shell. Adjusted prompt runs also exited 0
on both widths, reported the live health movie and changed the paired menu
frame to the same adjusted checksum above. Manual damage and regeneration,
retail color and HUD comparison, Linux, ARM64 and Switch remain unverified.

## Missions list order and keyboard selection (2026-12-31)

Down moved the selection up the missions list and Up moved it down. The list
starts at index 0, attaches its rows from the last index to the first and stacks
each row when its `onEnterFrame` runs. Flash runs the newest clip first, so row 0
ends up on top. `MovieRuntime` ran the oldest first, which put row 0 at the
bottom. It now runs the newest clip first. The list also collects its missions
with `for..in`, which sorted ids by name here and now gives the newest first.
The mission added last is therefore on top.

`EngineMenu` also replaced the list's `m_controller` with host services. The
movie sets this itself: the controller is `MainMissionsLog`, whose own
`showMissionInfo` fills the details and whose `onListReady` fades the panel in.
So there is no `showMissionInfo` for the engine to implement. The replacement,
the clip binding and the forced panel alpha are gone. Instead `EngineMenu` plays
two frames before it adds the missions, because the movie attaches its list and
panel in the first one.

With no missions the movie goes to a frame label that does not exist, which
stopped it. Flash ignores that, and so does `MovieRuntime` now.

This was found and checked in a temporary probe that runs the installed movie
through `MoviePlayer` with 0, 1, 2 and 3 made-up missions: the first row is
selected with its details, Down and Up go to the next row and stop at the ends.
Pictures of the main menu, options, pause menu and health display were the same
before and after the change (17 pictures, x64). `movie_startup` has new checks
for both orders and for missing labels.

`ICARUS_MISSION_SMOKE_KEYBOARD=1` together with `ICARUS_MENU_SMOKE=objectives`
assigns two missions and sends Down in the engine. It fails unless the details
start with the first row and go to the second. An earlier version only asked for
a change of text and passed with the wrong direction. The engine run was not
repeated with this version.

MSVC 19.44, RelWithDebInfo, Ninja, Rust disabled: 46/46 CTests on x64 and 48/48
on Win32. AddressSanitizer: 42/42 on x64 and 44/44 on Win32. Input by hand, the
finished missions tab and updates while the screen is open were not checked.
Adding a mission again for an existing id and calling controller-ready lost its
details in an earlier probe, so refreshing needs more work.

## Subtitles in the game's own movie (2026-12-31)

Spoken lines are drawn by movie 87504 (`MainSubtitles`) of
`globalscaleformdatabase.drm` instead of an ImGui window. The movie wraps and
centres the text, sizes its box up to about three lines and fades. Longer texts
are cut off by the movie itself. `EngineMenu::setSubtitle` calls its `AddLine`
and `Clear`. If the movie fails, a plain box shows the text. The movie is placed
twice in the bundle with the same tables, so the loader now accepts that.

`game/Subtitles.cpp` chooses the text, as retail does (0x810750):

* A sound names a text, a kind from 0 to 7, and whether it is shown at all
  (byte 6). A lower kind is more important: it removes the others, and less
  important lines are refused. Among equals the newest is shown, and the one
  before comes back when it ends. A line ends with its voice.
* `First.//(2.5)\Second.//(4)\Third.` is shown in pieces by the time of the
  voice, so it stands still with it. 771 of the installed texts are like this
  and used to show the marks. A few have malformed times, which are read as
  `atof` does. Tags such as `@MD:` stay, as in retail.
* A line is hidden while its voice is too far away: at a volume of 0.06 or less,
  until it is 0.09 again. The volumes of the options do not count.

Differs from retail: lines that a conversation movie would show appear here too,
as that movie is missing. During a briefing retail refuses kinds above 1, which
is not done. The order of the kinds is a list in the global database, which is
0 to 7 in the installed game and taken as that. Subtitles inside videos are
still missing.

Fonts: the English font has only placeholder outlines for letters such as `ę`
and `ś`. The table in 86845 has another font for Polish, Russian and Japanese,
with styles that the reader does not support. It always takes the English row.
This affects all movies.

Checks: `subtitles` covers pieces, malformed times, importance, returning lines,
the end and clock of voices, pauses and distance; `movie_script` a movie that is
placed twice. A temporary probe ran the installed movie with short, long and
two-line texts and cleared it. 14 pictures of the main menu, options and pause
menu are the same as before (x64). MSVC 19.44, RelWithDebInfo, Ninja, Rust
disabled: CTest 47/47 x64 and 49/49 Win32, AddressSanitizer 43/43 and 45/45. One
x64 test crashed first because of an outdated object file and passed after
compiling its files again. The game was not run, so drawing in the engine was
only compiled.

## Keypads (2026-12-31)

Using a keypad opens the game's own keypad movie, for example the one in Sarif
HQ that takes 0451. cdcObjects/ObjectScreen.cpp keeps which screen is open and
decides whether a code is right. EngineMenu shows the movie and takes the input:
mouse, digits, and Escape to leave. The world goes on behind it. The object then
gets a trigger: 0x14 if the player left, 0x15 for the right code, 0x1A to hack.
The code is a DTP record that the level gives the object, which can also be a
localized text.

The movie player needed some fixes for it: frame labels ignore the case, a
`goto` without a target does nothing, a clip as text is its path, fonts of
imported libraries, and the face, letter spacing and kerning of HTML text.

The device showed nothing at first (2027-01-01): the shader of these screens
(`computer_scaleform`) takes the corner and size of the visible part from the
first instance parameter, which was zero. DeviceScreen now sets it to the whole
picture. The fix was not seen in the game yet.

As in retail the movie is on the device itself and the camera moves in front of
it (game/ui/DeviceScreen.cpp, 0x6A1C50). SectionProp says where: + 0x110 is the
bone of the camera, which looks at the marker with the id + 0x11C with the horizon
level (0x6A1A50, 0x828660), and the distance between the bones
+ 0x114 and + 0x118 along x is the field of view, 1 cm for each degree (0x6A4CF0).
For the keypad of Sarif HQ that is about a metre away with 50 degrees. The
movie is instance texture 1 of the materials that ask for it. The mouse is a ray
at the triangles with these materials, whose texture coordinates say what it
points at (cdcObjects/ScreenView.cpp, cdcRender/MeshTriangles.cpp). If an object
has no such bones or material, the movie is a square in the window and the
console says so.

Differs from retail: the camera takes 0.4 s, a made-up time, the mouse doesn't
turn it, and bones that move the screen on its model aren't followed. Hacking is
missing, and so are other screens of devices. Computers work since, see below. A
build without ImGui closes a screen at once.

Checks: `uber_objects`, `dtp_layout`, `device_screen`, `movie_startup` and `movie_script`
have synthetic cases. The movie on the device has not been seen in the game yet:
CTest passed 48/48 on x64 and 50/50 on Win32, AddressSanitizer 44/44 and 46/46
(MSVC 19.44, RelWithDebInfo, Rust off).
A temporary probe ran the installed movie: a wrong code was refused and
0451 accepted, and 14 pictures of the main and pause menu are the same as
before. For the game itself see [GAMEPLAY](GAMEPLAY.md).

## Computers (2027-01-01)

A computer (`computer_hacking_a`) is an uber object that shows one movie after
the other on the same device: the start-up screen for 0.8 s, the login if it is
locked, then the mailbox. They use the camera and the device screen of keypads.
The main loop changes the movie when the object opens another screen and leaves
the camera where it is. game/ui/Movie/ComputerScreens.cpp gives the movies their
data, EngineMenu answers them.

* Login (0x7F1710, 0x7F1DC0): the name and the password are the two string indices of the keycode record, + 4 and + 6. The right one sends trigger 0x15, Disconnect or Escape 0x14. The movie has an input text field, which our player lacks, so TypedPassword collects letters and digits and writes them into it. It takes them from the keys and not from characters, so the language of the keyboard doesn't matter.
* Mailbox: sender, receiver, subject and text of every e-mail, and the sender's picture, which the movie loads as `img://` and the number of the texture. Which e-mails were read is kept until the return to the title.
* Reactions (0x7E4E90, 0x7D4FD0): 18 installed e-mails name a smartscript that makes an object of a script derived from `smartfunction` and calls its first function. That completes objectives, starts scenarios and sets variables. Like in retail it runs each time the e-mail is opened, as the scripts check the state of the missions themselves. Until 2027-01-01 the x64 build lost the reference to the smartscript (`SmartScript: reaction 0 is not loaded`), because EMail + 0x18 is relocated like the picture. Not tried in the game since. Script `0x1578F`, which three of them run, also tells a volume to remove loose physics objects (`volume` 0, 0x7C8D60), which is reported and skipped.
* The movie player got hitTest with the shape flag, and `goto` with a fraction as the frame.

Missing, each named once on the console: hacking and the lockout after it,
e-mails with a condition, and e-mails that wait for more than one script step
(none of the installed ones does). Also missing, without a message: what the
player learns from an e-mail (a count and a list at EMail + 0x1C, 0x66C190;
168 installed ones have it). Read e-mails are not part of checkpoints. A keycode without a localized
text has no name here. The security hub and the shop can't be used, because
their own screens are missing. SCREEN_AreEnough keeps an object unusable that
would wait forever for such a screen. Retail has no such check.

Checks: `uber_objects`, `dtp_layout`, `intro_layout`, `movie_startup` and
`movie_script` have synthetic cases. CTest passed 48/48 on x64 and 50/50 on
Win32, AddressSanitizer 44/44 and 46/46 (MSVC 19.44, RelWithDebInfo, Rust off).
A temporary probe ran the three installed movies on x64 outside the engine: a wrong
password was refused and the right one accepted, and the mailbox showed the four
e-mails of the first level.

Reactions to e-mails: `dtp_layout` and `game_values` have synthetic cases. CTest
passed 48/48 on x64 and 50/50 on Win32, AddressSanitizer 44/44 and 46/46 (MSVC
19.44, RelWithDebInfo, Rust off), and the x64 game builds. The game was not run.

Then the player used one: its movie was in the window and the camera stayed. The
monitor has a dark material, and each state that opens a movie first gives it
the one with the movie's image, with action 0x3D (0x708F60). That action was
missing, so the model had no screen to look at. It works now: args 11 to 13 are
whether to change the material, the draw group (1 is the monitor) and the
number of the material. What else it can do, a shader parameter (args 0 to 6)
and a texture (7 to 10), is missing and reported. The passes a model is drawn in
now follow the changed material too. Keypads use the action for a light. After a
checkpoint the action of the current state runs again.

Checks: `uber_objects` covers the checkpoint and failed before. CTest passed
48/48 on x64 and 50/50 on Win32, AddressSanitizer 44/44 and 46/46 (MSVC 19.44,
RelWithDebInfo, Rust off). No test covers the change of the material itself or
the drawing. In the game the monitor was found then, but the camera looked away
from it: our camera looked along the -y of its bone. That bone is turned towards
the screen on the keypad, and not turned at all on the computer. The camera looks
at the marker now. In the installed data that is the middle of the monitor, and
for the keypad nearly the same direction as before. Without such a marker it
still looks along -y.

Checks: `device_screen` and `uber_objects` have new synthetic cases, with the same
numbers of passed tests as above. Not seen in the game.

## Electronic newspapers (2026-12-31)

Using an electronic newspaper (`enewspaper_a`, for example `0x5020` in the first
level) opens the game's own reader. Actions 0x26 and 0x27 of an object open and
close it (0x711F6D, 0x71200B). Trigger 0x15 tells the object that the player
left; 0x14, as for keypads, would leave it waiting. The movie takes the whole
window, over the picture, and the camera stays.

The level gives the object a pointer to a record (IntroDataUberObject + 0x64) with the name
of the paper, main and secondary articles, and pictures. The first article of
each kind is shown (0x7F7890). NewsReader.cpp hands them to the movie (0x7F7E70),
which loads the pictures by name with MovieClipLoader; they are textures of the
level.

The movie player got for this: pictures of the host in `loadClip`, repeated
paragraph attributes in HTML, and the construct event of a placed clip, which
sets the parameters of a component, such as the label of a button. Other clip
events are still only reported. Variables that a clip's own script sets now
belong to that clip; they were global before.

Until 2027-01-01 the game could crash when a newspaper or an e-book was closed.
Its image was queued for ImGui and freed in the same frame, before ImGui drew
it, so the driver got a view that was gone. Six crash dumps ended at the same
address on a thread of the NVIDIA driver. `game/ui/FrameImages.h` now keeps the
images of movies and videos until the next frame begins. The fix was not checked
in the game.

Differs from retail or is unknown:

* Articles with a condition are skipped, with a line on the console.
* Line breaks at the end of headlines are removed. Otherwise the dark box behind
  the main headline covers two lines of the article. How Scaleform avoids that
  was not looked up.
* The movie takes a positive wheel as down, so the sign is changed for it. What
  retail passes is unknown.
* Filters are not drawn.
* E-books (`ebook_a`) used another movie and were missing at this stage; see the later E-books section.

Checks: `uber_objects`, `dtp_layout`, `intro_layout`, `movie_runtime` and
`movie_script` have synthetic cases. CTest passed 48/48 on x64 and 50/50 on Win32,
AddressSanitizer 44/44 and 46/46 (MSVC 19.44, RelWithDebInfo, Rust off). A
temporary probe ran the installed movie with the texts and pictures of the first
level: it scrolled with the wheel and closed with Escape and with its button.
Seven pictures of other menus are the same as before. The first try in the game
showed an empty reader and "it has no articles": the pointer was read as a section
id, which made it zero. The engine's converters, run on the whole installed level
file, now find both articles and decode the three pictures. The page was
then seen in the game, but its headline picture never changed.

The movie swaps the headline pictures every 5 seconds. Its helper for callbacks
(`utils.Proxy`) calls `arguments.concat`, but `arguments` was a plain object here, so
callbacks got no parameters: no picture was hidden after loading, and both timers
moved the headline on. `arguments` is an array now (`movie_script` has a case). In
the probe the two pictures take turns at 30, 60 and 144 frames a second, and seven
pictures of other menus are unchanged. **The change has not been seen in the game.**

## E-books (2026-12-31)

The ebook object uses the same open/close lifecycle as the newspaper and sends
reader-closed trigger `0x15`. In the first level, intro extra data at `+0x60`
names an iReader DTP record. The record in `ireader_database.drm` has localized
title and body indices at `+2` and `+8`. The database stays loaded while the
engine runs. On x64 the converter validates the 0x20-byte record; Win32 keeps
the serialized offsets. Missing records or strings are reported rather than
replaced with sample text.

The authored `ireader` movie takes the text through `SetReadableData`, which
also opens the book; `IReader_StopInteracting` closes the object. Its text
pagination also needed AVM1 StringLength and the text field's
`getTextFormat().size`. Only that size property is implemented.

DXHRDC.exe (0x7F05F0) confirms the title and text offsets. It uses more of the
record, which is missing here: the experience for the first reading at `+0xC` (200
in books numbered 1 to 0x1D at `+4`; having read all of them is an achievement), a
list of ids at `+0x10`, and it keeps the book in a log. The author at `+0` is set
in 6 of the 163 books, and that function doesn't pass it to the movie.

A review with the installed movie and all 163 installed books found and fixed:

* Two books did not open, because fonts have no tab. A tab is now as wide as a
  space; tab stops are missing.
* `textHeight` counted the space below the last line. The movie adds 5.18 to the
  height of one line to get 13 lines a page, so Scaleform leaves it out. Before,
  a page had 15 lines, and the last one crossed the page bar.
* The gamepad's button was shown next to the one for the mouse. The movie's own
  `onControllerStatusChanged`, which retail calls too, hides it.
* The book was opened twice, and the mouse wheel turned the pages backwards.

All 163 books then opened and closed in the probe, 7 pictures of other menus and
2 of the newspaper stayed the same, and CTest passed 48/48 on x64 and 50/50 on
Win32, AddressSanitizer 44/44 and 46/46. The rest of this section is from before
the review.

The synthetic checks cover the DTP and intro offsets, missing/truncated records,
shared load/unload, screen kind and trigger, UTF-16 string length, and the text
format size. A movie-only probe with original synthetic text showed the title
and body, advanced the page counter from `01 / 11` to `02 / 11`, and called the
close service on Escape. It used locally owned movie files and kept temporary
copies outside the checkout. The engine was built for x64; it was not run.
No in-game or other end-to-end check was run. In-game placement, input, and
reader sound remain unverified.

Commands and results (MSVC 19.44, RelWithDebInfo for regular tests, Debug
`/fsanitize=address /Zi` for sanitizer tests; Rust off):

```text
cmake -S tests -B build-tests-ebook -G "Visual Studio 17 2022" -A x64 -DCMAKE_CONFIGURATION_TYPES=RelWithDebInfo
cmake --build build-tests-ebook --config RelWithDebInfo -j 2
ctest --test-dir build-tests-ebook -C RelWithDebInfo --output-on-failure -j 4
# 44/44 passed

# From the x86 MSVC developer shell:
cmake -S tests -B build-tests-ebook-x86-ninja -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build-tests-ebook-x86-ninja -j 3
ctest --test-dir build-tests-ebook-x86-ninja --output-on-failure -j 4
# 46/46 passed

# Repeat in the matching x64 and x86 MSVC developer shells, changing 64 to 86:
cmake -S tests -B build-tests-ebook-asan64 -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS="/fsanitize=address /Zi" -DCMAKE_C_FLAGS="/fsanitize=address /Zi"
cmake --build build-tests-ebook-asan64 --target dtp_checks intro_checks uber_checks movie_script movie_runtime -j 3
ctest --test-dir build-tests-ebook-asan64 -R "dtp_layout|intro_layout|uber_objects|movie_script|movie_runtime" --output-on-failure
# 5/5 passed on each width
```

The first x64 full build with `-j 8` hit MSVC PDB error C1090; `-j 2`
completed it. The first Win32 full build with the Visual Studio generator hit
an MSBuild condition parser error involving the checkout path; Ninja built and
ran the full suite. Graphics and in-game checks were left out as requested.

## Tutorials (2027-01-01)

Three volumes of the opening level (script `0x6f6b`) offer a tutorial while the
player is inside: Navigation, Combat and Moving Objects. The script type
`tutorial` has all three functions (`NtTutorial.cpp`): show (0x7D88B0), hide
(0x7D87F0) and which one (0x6A21D0). Before, such a call stopped the script.

`Movie/Tutorial.cpp` runs the game's own movie (`28524`). A prompt appears at the
side. Tab opens a box with a video, its subtitles and the keys for it, and the
game waits. Esc skips it. After the video or Esc the offer ends; it returns when
a volume is entered again. The record of the video (`gfxvideo.h`) has the times of
subtitles and key prompts; each is sent to the movie once (0x8126E0).

The movie player got for this: video objects (tag 60), which show a picture of the
host, `NetStream`, `NetConnection`, `Video` and `Sound` as far as the movie uses
them, and the right `_x` for centered or right-aligned fields that grow with
their text. Before, such a text was drawn too far to the left.

Hints such as `#A:Jump` and `#V:9 $TO_VIEW` become `[Space]` and `[Tab] ...`, with
the keys that the player has. How retail shows them was not found.

Fixed on 2027-01-01: in the game no tutorial opened (`Tutorial aaeaae00: its data
is missing`). A `tutorialdata` in the scripts is one DTP id of 4 bytes (0x8363F0
copies it from the record). It was described here as 8 bytes, so the member did
not fit, stayed unset, and the neighbouring memory was taken for an id. The test
now uses a member of a script.

Gaps:

* Retail may keep a list of seen tutorials and open them from the menu. Not here.
* The setting for subtitles applies. Speech and subtitles are always English.
* The movie also asks `setVolume` and `seek` on something undefined. Ignored.

Checked: the real movie with the cues of all three tutorials, without the engine
and with a test picture instead of the video, both to the end and skipped.
Synthetic tests: `movie_script`, `movie_runtime`, `movie_display`, `dtp_layout`,
`game_values`, `video_container`. CTest: 48/48 x64 and 50/50 Win32 (MSVC 19.44,
RelWithDebInfo, Ninja, Rust off), AddressSanitizer 44/44 and 46/46. Not run: the
game.

## The box for using things (2027-01-02)

What the player can use gets the box of retail, movie 87501, in place of a text
of Dear ImGui. That text only remains for when the movie fails to load or run.

The stage of the movie is empty. `SelectionBox` (`game/ui/Movie`) attaches the
parts and arranges them, as `ScaleformSelectionBoxComplete` does: 0x737890 creates
it, 0x738C30 fills it, 0x736D40 finds its size from the texts, and 0x80D690 places
it at the right and upper edge of the target and keeps it in the picture.
`MovieRuntime::attachClip` and `getNumber` are new for it.

* The name is the word at +0x4C of the placed object (`Intro::stridx_name`,
  0x704940). In the first level 91 of its 134 uber objects have one. The others
  get a box without a name here; what retail shows for them is not checked.
* The action depends on the input of the transition: use, search or break
  through, from the list of contextual actions in DTP 86885.
* The edges are those of the box around the section, which stays where a closed
  door was.

Gaps, all only read in retail's code:

* The rows with icons: too heavy, health of what can break, loot or empty, and the
  security level of locks.
* Names that come from the object's own record (0x7773E0) or belong to one section
  (objects of type 0x41B). The first level has neither.
* Objects with a place of their own for the box (+0x148 of their data).
* Retail turns the box by 15 degrees. The player has no perspective.
* The prompts for cover are still text. Retail has movie 87495 for them.

Checked: `movie_script` with a synthetic movie, and the real movie in `movie_menu`
(`--movie 87501 --use "name|key|action|right|top"`). Nobody has seen it in the game.
