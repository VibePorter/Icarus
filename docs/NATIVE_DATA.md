# Native structures and resource loading

How serialized 32-bit data becomes native structures, and how sections load, share and unload. The newest section is first. Test counts are those of the day a section was written.

## Embedded animation graphs on x64

Pipeline nodes that embed a pipeline or a state graph kept a 32-bit address, so the x64 build could not follow them. AnimGraphStorage now converts them. The data of such a node is the graph, as read from real files: the graph of a character in dlc_hangar converted with 16 states and 37 transitions inside its pipeline. Pipelines can nest 64 deep, a deeper graph rejects the object.

tests/anim.cpp covers embedded state graphs and pipelines, sharing, missing and malformed data and the depth limit. Verified on 2026-12-30: 37/37 x64 and 39/39 Win32 CTests, 21/21 under AddressSanitizer on both widths, and the scene and menu runs as before. MSVC, Rust off.

## Intro data and animation graphs on x64

This finishes the delegated work on billboards, lens flares and the animation state graph. It started from the other agent's version, which did not build on x64.

* cdcWorld/IntroExtraDataConvert.{h,cpp} converts the extra data of lens flares (family 5B) and deferred rendering objects (family 50) with their billboards. The layout depends on the object, so NativeLevel converts on first use and keeps the result by address and family.
* STREAM_GetIntroExtraData(intro, family) in stream.cpp returns the converted data, or Intro::extraData1 on x86 and for other families. Instance::DefaultInit, the inspector and spinnycube.cpp use it. Intros of families 50 and 5B that have no usable data are not drawn. They used to crash.
* AnimGraphStorage in cdcAnim/AnimConvert.{h,cpp} fills dtp::AnimStateGraph, dtp::AnimGraphNode and dtp::FragmentNode. ObjectSection uses it for the graphs of an object. Shared graphs stay shared, cycles are allowed and long chains do not recurse. A malformed graph rejects the object.
* Comment nodes (type 4) are accepted, and the inspector has a name for them.
* _set_SSE2_enable is called on x86 only, since the x64 runtime does not have it.

tests/intro.cpp (intro_layout) and tests/anim.cpp (anim_layout) run the same expectations on the x86 payload in place and on the converted data, with shared and malformed blocks. tests/level.cpp gets the converted data through stream.cpp, before and after a unit is dumped. Of 30 deliberate faults, the tests caught 25 at first. Exact-size cases were added for the four that survived, and the last one had to be written again because it did not compile. All 30 are caught now.

First x64 engine binary: a scratch copy of the tree, without the guard in Resolve.cpp and with ICARUS_NATIVE_RESOURCES in CMAKE_CXX_FLAGS, compiles and links with MSVC x64 Release (Rust off, miniaudio). It starts and exits with 1 and the missing BIGFILE diagnostic, like x86. Nothing after that point has run on x64. The guard stays in the repository.

Verified on 2026-12-29: 23/23 CTests on MSVC Win32 Rust off and on, 21/21 on MSVC x64 Rust on and GNU x64 Rust off, 20/20 under AddressSanitizer on x86 and 18/18 on x64. dx11_resources and dx11_draw also passed under AddressSanitizer on x64. Both x86 engine binaries reached the missing BIGFILE diagnostic. No game assets were used. The x64 syntax pass compiles 288 of 289 files without pointer truncation warnings. Only the guard is left.

Known limits:

* Transition conditions, the data of other states and of nodes that are not fragments also keep serialized addresses.
* Billboard modes 1 and 2 are still not drawn, and the layout of Billboard2 is not confirmed.
* Of the extra data of uber objects (IntroDataUberObject), only the emails, items and links are converted. That of triggers is converted since, see GAMEPLAY.md.
* Whether real files satisfy the strict checks is unknown. x86 does not apply them.
* No flare, billboard or animation graph was drawn or played from converted data.

Next: LogicInputBlob, Pickup, Objective and the other structures read by id, UberObjectProp and IntroDataUberObject, and ScriptSound. Then the guard can go. Running x86 with locally owned game assets is the other open item.

## Global data on x64

game/GlobalData.{h,cpp} gives access to GlobalDatabase, GlobalPlayerInfo and GlobalLoading. On x86 they are used in place as before. With ICARUS_NATIVE_RESOURCES they are converted once, and the result belongs to the ResolveObject like that of Level. postprocessing/VarPassTexConvert.{h,cpp} converts the variables, passes and textures of the post-processing effects (DTP 5A0 of globalloading.drm). GlobalDatabase was missing from the earlier list of structures to convert.

* Main.cpp and spinnycube.cpp use these functions. The effects are looked up once instead of every frame.
* Active sets that GlobalLoading refers to several times stay shared.
* The helpers for copying runs of members moved from LevelConvert.cpp to cdcResource/BlockCopy.h.
* The x86 sizes of all these structures are now checked at compile time.

Behavior changes in the x86 engine, none exercised with game assets:

* If one of these objects or the effects are missing, the engine prints which one and exits with 1. It used to crash.
* A player intro with an index beyond the list of player models keeps player.drm. It used to read past the list.

tests/globals.cpp (global_layout) runs the same expectations on the x86 payload in place and on the converted data, with unload and reload and malformed cases. It then loads synthetic object files through the real ObjectManager and ObjectSection and reads them with the engine's ScaleformManager, AugmentationSystem and ApplyGlobalParams. PPManager is not run, because it needs a render device, so no effect was drawn from converted data.

Of 23 deliberate faults, the test caught 16 on x64. Four more are caught after adding checks. The other three have no visible effect on x64: a repeated conversion of a shared set, an earlier exit when the effects are missing, and freeing the result a moment later.

audio_checks failed once in the first full run on MSVC Win32. It and audio_fmod wrote files with the same names into the same directory. Running both at once reproduced it 3 times in 3 pairs, and not in 119 pairs after audio_fmod got its own names.

Verified on 2026-12-29 with the same matrix as below, including the finished tests/anim.cpp: 22/22 CTests on MSVC Win32 Rust off and on, 20/20 on MSVC x64 Rust on and GNU x64 Rust off, 19/19 under AddressSanitizer on x86 and 17/17 on x64. dx11_resources and dx11_draw also passed under AddressSanitizer on x64. Both engine binaries reached the missing BIGFILE diagnostic, which comes before any of this is loaded. No game assets were used. The x64 syntax pass compiles 279 of 288 files without pointer truncation warnings, with the same 9 files left.

Known limits:

* These are read from the payload by id through DTPDataSection::getPointer, hold pointers and still have only their x86 layout: LogicInputBlob with its nodes, Pickup, Objective, IntermediateMesh, and the emails, key codes and TV programs in uberobject.h. The guard in Resolve.cpp must stay until they are converted.
* The extra data of intros, UberObjectProp and ScriptSound are also left, see below.
* GlobalLoading::pp_defaultInputs keeps a serialized address. Nothing reads it.
* Words of unknown meaning become zero if they are pointers.
* More than 32 passes are rejected on x64, because PPManager has one bit for each.
* Whether the real files satisfy the strict checks is unknown. x86 does not apply them.

Existing behavior found on the way, left unchanged: PPPass::init rejects a pass with a texture index out of range, but still reads past the table before it returns. AugmentationSystem does not check the upgrade type of initial values.

## Level on x64

cdcWorld/LevelConvert.{h,cpp} builds a native Level with ADMD, Intro, IMFRef, UnitData, PostProcessing, Terrain and the stream portals from the untouched payload. It calls the scene cell and sound marker conversions, so both are now used by stream.cpp in builds with ICARUS_NATIVE_RESOURCES. postprocessing/ActiveSetConvert.{h,cpp} converts the list of active passes. A malformed part rejects the whole level with a message that names it.

* STREAM_LoadLevelReturn converts the level. The result belongs to the ResolveObject (nativeRoot) and is freed with it, just before the payload.
* Intro::sceneCellIdent points to the converted stream group, also when the group is not in the table of the unit.
* Markers that are listed twice stay one marker.
* The x86 sizes of all these structures are now checked at compile time.

Behavior changes in the x86 engine, none exercised with game assets:

* STREAM_LevelLoadAndInit returns null and frees the slot if the unit is missing. It used to crash.
* A player intro without extra data is skipped instead of dereferenced.
* The entries of objlist.dat hold an offset instead of a pointer, because their stride is fixed in the file. Nothing reads it yet.

readAndParseObjectList reserved 8 bytes per object, which would have overflowed the heap on x64. The size on x86 is the same as before.

tests/level.cpp (level_layout) runs the same expectations on the x86 payload in place and on the converted level, with unload and reload and 84 malformed levels. It then writes synthetic DRM files and loads them through the real stream.cpp and ObjectManager.cpp: object requests, the player replacement, dumping, a second load, and missing and malformed units. Scene layers, instances, markers and Resolve::Release are stand-ins, so no object was introduced for real.

Of 23 deliberate faults in the converters and loader, the test caught 21. Two checks were added for the others, and both are caught now.

Verified on 2026-12-29 with the same matrix as below. All CTests except anim_layout passed: 20 of 21 on MSVC Win32 Rust off and on, 18 of 19 on MSVC x64 Rust on and GNU x64 Rust off, 17 of 18 under AddressSanitizer on x86 and 15 of 16 on x64. anim_layout failed in all six in stateGraphChecks (tests/anim.cpp), because the animation state graph work was being edited in the same tree during the run. With the version of tests/anim.cpp saved at 15:45:38, only anim_layout and level_layout were built and run again, and both passed in all six. The whole matrix passed later, see Global data on x64. dx11_resources and dx11_draw also passed under AddressSanitizer on x64. Both engine binaries reached the missing BIGFILE diagnostic, which comes before a unit is loaded. No game assets were used.

The x64 syntax pass compiles 277 of 286 files without pointer truncation warnings. The other 9 are still those behind Billboard.h, animationstategraph.h and the guard in Resolve.cpp.

Known limits:

* Intro::extraData1 still points to serialized data. Its layout depends on the object, which is not loaded yet at that point. Lens flares and deferred rendering have been converted since, see Intro data and animation graphs on x64. Uber objects have not.
* These are read by the engine and still have only their x86 layout: UberObjectProp, IntermediateMesh, ScriptSound and the others listed under Global data on x64. The guard in Resolve.cpp must stay until they are converted.
* PPActiveSet::varPassTex is null after conversion. The engine uses the effects of globalloading.drm instead, also on x86.
* ADMD::signals, the Terrain collision and matrix tables and the unknown Terrain pointers keep serialized addresses. ADMD::SfxMarkers, the light tables and other unknown words become zero if they are pointers.
* The layouts of the material overrides and fixed transforms follow from the existing declarations only.
* Whether real levels satisfy the strict checks is unknown. x86 does not apply them.

Existing behavior found on the way, left unchanged:

* unit->resolveObject is never assigned, so an unloaded unit keeps its resource. Loading it again finds the resource and skips STREAM_FinishLoad: StreamUnitID stays -1 and its objects are not requested.
* unit->sceneCellGroup is not reset when a slot is used again.
* A marker that is listed twice is created twice.

Validating x86 and the converters with locally owned game assets is the other open item.

## Scene cells on x64

cdcScene/SceneConvert.{h,cpp} builds a native CellGroupData with its cells, cell headers, terrain records, stream groups and symbols from the untouched payload. Cells and stream groups that are referenced from several places stay shared. The group header, BSP nodes and strings contain no pointers and are borrowed. It checks all blocks and counts, that strings end, that every BSP leaf a lookup can reach names an existing cell, that BSP nodes do not lead back to themselves, and that no cell contains itself.

CookedBSP now keeps node indices on both widths. It used to replace them with pointers in the payload, which does not fit on x64 and would have relocated the nodes twice if a second cell group used the same data.

Behavior changes in the x86 engine, none exercised with game assets:

* The BSP payload is no longer written to. The lookup logic is unchanged and passes the synthetic test, but was not compared with the old code at run time.
* SceneCellContainer::GetCellFromPoint returns null for a group without cells instead of reading an empty table.

tests/scene.cpp (scene_layout) converts a group with nested and shared cells, then finds cells by point through the engine's SceneCellGroup. The same expectations run on the x86 payload in place and on the converted group. It covers unload and reload, an empty group, terrains that belong to no cell (CellStreamData: a count, then records like those of cells) and malformed groups.

Verified on 2026-12-29 with the same matrix and commands as below: 15/15 CTests on MSVC Win32 Rust off and on, MSVC x64 Rust on and GNU x64 Rust off, 12/12 under AddressSanitizer on x86 and x64. dx11_resources and dx11_draw also passed under AddressSanitizer on x64. Both engine binaries reached the missing BIGFILE diagnostic. No game assets were used.

Known limits:

* convertCellGroup is called by the Level conversion above, which was added later and also maps Intro::sceneCellIdent.
* Portals of cells, dword58 and pUserData have unknown layouts and still refer to serialized data. Unknown words that turn out to be pointers become zero.
* That symbols are relocated string pointers follows from the existing declaration only. Portal symbols are not converted.
* Whether real cell groups satisfy the strict checks is unknown. x86 does not apply them.

Existing behavior found on the way, left unchanged: SceneCellContainer::GetCellFromPoint computes a point relative to the group's origin but searches with the original one. SceneCellGroup never frees its cells.

## Scripts and animation on x64

cdcScript/ScriptConvert.{h,cpp} builds native scripts from the untouched payloads. All scripts loaded by one DRM are converted together, because they refer to each other in any order, and either all or none are accepted. Functions, prototypes, vtables, members and types that are referenced from several places stay shared, also with scripts from earlier DRMs. Bytecode words and initial values are now uintptr_t, so operands can hold pointers and jump targets keep their word offsets. On x86 this is the same type as before and scripts are still used in place, unchecked.

On x64 ScriptSection counts the references of section records and frees a script with the last one. x86 does the same since the change in "Memory across scene reloads".

cdcAnim/AnimConvert.{h,cpp} converts the fragment header and leaves its tables in the payload. It walks the tables like AnimFragmentNode does and rejects a fragment whose keys, channels or decoders would leave them.

Behavior changes in the x86 engine, none exercised with game assets:

* ScriptSection and AnimationSection ignore data outside a resource. ScriptSection also ignores unknown ids, which used to crash.
* NativeScriptType::InitFunction reports a function index that the script does not have instead of writing past the array.
* A freed animation tracker slot is cleared.

tests/script.cpp (script_layout) loads three generations of scripts through ScriptSection, with references in both directions. The same expectations run on the x86 payload in place and on the converted scripts. It covers linking, sharing with a second DRM, unload and reload, and 21 malformed DRMs. tests/anim.cpp (anim_layout) loads fragments through AnimationSection and decodes a pose and all channel kinds of an animation with AnimFragmentNode on both widths, plus 16 malformed fragments.

Verified on 2026-12-29 with the same matrix and commands as below: 14/14 CTests on MSVC Win32 Rust off and on, MSVC x64 Rust on and GNU x64 Rust off, 11/11 under AddressSanitizer on x86 and x64. dx11_resources and dx11_draw also passed under AddressSanitizer on x64. Both engine binaries reached the missing BIGFILE diagnostic. No game assets were used. The bytecode interpreter does not exist yet, so bytecode was converted but never executed.

Known limits, native build only:

* Initial values of native types keep their serialized layout, including 4-byte pointer slots. The decompiler shows them as todo there.
* The layouts behind struct, enum, map and compound array types are unknown, so those pointers refer to serialized data. ScriptTypeStreamData::m_prototypes is null because its length is unknown. Relocated words in the unknown header fields are zero.
* A script that refers to a type outside its DRM and dependencies is rejected. An absent type converts to null. Whether real scripts satisfy this and the other strict checks is unknown.
* Function, prototype, type and string operands are checked by opcode, using the operand list of the decompiler. A gap in that list could reject a real script or leave an operand serialized.
* Script objects can outlive their type's section record, but not the types and data it refers to.
* Animations with channel flags (mask bits 8 to 11) are only checked up to there, since AnimFragmentNode stops with an error on them. A fragment without keys is rejected. Extra channels have no users, and only their start is checked.

Existing behavior found on the way, left unchanged:

* ScriptBinaryLoader::Link only sorts three or more scripts. With two, a child listed before its parent does not inherit the native type.
* AnimFragmentNode does not advance past a channel of kind 3 (zero), so all later channels of that fragment also read as zero.
* Animation ids are stored in 16 bits but compared with 32-bit section ids.

## Materials and drawing on x64

cdcRender/MaterialConvert.{h,cpp} builds a native MaterialBlob with its passes, texture references, constants and input specs from the untouched payload. The result owns all of these, so MaterialSection frees the payload after conversion. Passes and input specs that are used twice stay shared. It checks part sizes and alignment, texture slots and scene or instance texture indices, constant rows (32 per pass, 8 instance rows), and that input alternatives end. On x86 the material still uses the relocated payload in place, unchecked.

MaterialSection now matches the base class signature. On both widths it ignores unknown ids instead of inserting them, and ignores data outside a material or for one that is already loaded. PCDX11StateManager cleared only half of four pointer arrays on x64, which is fixed. convertMesh now also rejects a mesh at an unaligned address.

tests/material.cpp (material_layout) checks the converter on both widths, compares it with the in-place data on x86, and covers absent parts and 28 malformed materials. tests/dx11_draw.cpp (dx11_draw, needs ICARUS_DX11_PROBE and d3dcompiler) loads a synthetic mesh, two materials, four shader libraries and a texture through the engine's section handlers. It draws through the render lists, PCDX11Scene and the Normal, Composite and Translucent passes on WARP, and compares every pixel of a 64x64 image with a computed one, before and after a change of instance parameters and after unload and reload.

Verified on 2026-12-29 with the same matrix and commands as below: 12/12 CTests on MSVC Win32 Rust off and on, MSVC x64 Rust on and GNU x64 Rust off, 9/9 under AddressSanitizer on x86 and x64. dx11_resources and dx11_draw also passed under AddressSanitizer in the separate MSVC x64 tree with the probe enabled. x86 and x64 produced the same image (hash 86dfde05). Both engine binaries reached the missing BIGFILE diagnostic. No game assets were used, and nothing ran on a hardware driver.

Existing engine behavior found while drawing, left unchanged:

* The shared constant buffers are bound before their first upload creates them, so the very first frame has no matrices.
* A texture is loaded on first use and bound from the next frame on.
* A texture with filter 0 and wrap mode 0 gets no sampler, so D3D11 filters it linearly. PCDX11StateManager::reset leaves the sampler cache at those values.
* PCDX11StreamDeclCache copies a quarter of the fallback vertex data (count * 4 instead of count * 16 bytes). Meshes that lack an input without an alternative get wrong defaults.
* The DrawableListsAndMasks constructor allocates its lists 32 times because of a stray loop.

Known limits:

* Terrain drawing, skinning, the depth, shadow, bloom and predator passes, scene and instance textures, and vertex textures were not drawn.
* Whether real materials satisfy the strict checks is unknown. x86 does not apply them.
* Shader payloads are not validated, and ShaderLibSection still inserts unknown ids.
* The native ResolveReceiver still refuses render types, so only tests load them on x64.

## DX11 meshes and terrain on x64

PCDX11RenderModel and PCDX11RenderTerrain build for x64 and use convertMesh and convertTerrain there, through resConstructResolved. On x86 they still patch the payload in place. Buffer creation is shared by both widths. Native builds reject resources that need more than one 10 MiB pool buffer, since PCDX11StaticPool would dereference null. Both converters now reject a vertex stride of zero, which divides by zero in the pool.

dx11_resources is a new CTest enabled by ICARUS_DX11_PROBE. It links the whole cdcRender backend, creates the real PCDX11RenderDevice on the WARP software device, loads the synthetic DRMs and reads the vertex and index buffers back. It loads the repository's res/DXHRDC.shad, as the engine does. It does not draw anything, and WARP says nothing about hardware drivers. A static library is involved, so GNU trees need CMAKE_AR.

Verified on 2026-12-29 with the same matrix and commands as below: 10/10 CTests on MSVC Win32 Rust off and on, MSVC x64 Rust on and GNU x64 Rust off, 8/8 under AddressSanitizer on x86 and x64. dx11_resources also passed under AddressSanitizer in a separate MSVC x64 tree with the probe enabled. Both engine binaries reached the missing BIGFILE diagnostic. No game assets were used.

What still blocks the full x64 build is listed under Scene cells above.

Known limits:

* The native ResolveReceiver still refuses render resource types, so only tests/dx11_resources.cpp loads them on x64.
* Static buffers do not return their pool space when deleted. This predates the change.

## Native terrain

cdcRender/TerrainConvert.{h,cpp} does for terrain what MeshData does for meshes. relocateTerrain is the previous in-place x86 patching, moved out of PCDX11RenderTerrain::resConstruct. convertTerrain builds native groups, vertex buffer records and the geometry table from the untouched payload. It borrows the header, nodes, indices, declarations and chunk arrays, which contain no pointers. It checks all header offsets and counts, material, texture, vertex buffer and declaration indices, vertex ranges, and each chunk's group and index range. Shared range and table checks are in cdcRender/PayloadView.h.

The x86 path remains unchecked. Its only intended behavior change is that the temporary declaration table is no longer leaked.

Verified on 2026-12-29 with the same matrix and commands as below: 9/9 CTests on MSVC Win32 Rust off and on, MSVC x64 Rust on and GNU x64 Rust off, 8/8 under AddressSanitizer on x86 and x64. Both engine binaries reached the missing BIGFILE diagnostic. tests/terrain.cpp compares convertTerrain with relocateTerrain on x86, checks converted fields on both widths, and covers empty terrain, absent materials and textures, cache hits and malformed terrain. The DX11 terrain drawing path was compiled but not run. No game assets were used.

Known limits:

* PCDX11RenderTerrain::resFree is still a stub, so the engine leaks terrain and its buffers. This predates the change.
* An absent material converts to null, as on x86. CommonRenderTerrainInstance then dereferences it.
* The block at header offset 3C has an unknown layout, so only its start is checked. secondaryVertexDataOffset has no users and is not checked. Index values are not compared with vertex counts.
* A group with an invalid vertex buffer index rejects the terrain even if no chunk uses it. Confirm with real assets.

## Native render meshes

cdcRender/MeshData.{h,cpp} holds the pointer handling for render models, without any graphics device. relocateMesh is the previous in-place x86 patching, moved out of PCDX11RenderModel::resConstruct. convertMesh builds a native ModelData with primitive groups and batches from the untouched payload and the record's slots. It checks the mesh-relative offsets, counts, material and fourBase indices, vertex, index and declaration ranges. RenderResource gained resConstructResolved, which gives a resource access to its slots and can reject the DRM.

relocateMesh is unchecked and not declared in native builds.

Behavior changes in the x86 engine, none exercised with game assets:

* PCDX11RenderModel initializes its batch list. Releasing a placeholder mesh (vsSelect -1) used to loop over uninitialized members.
* RenderResourceSection ignores unknown handles instead of inserting empty entries, and ignores data outside a resource. A cached resource requested with a different size is still shared, and now logged.

Verified on 2026-12-29 with the same matrix and commands as below: 8/8 CTests on MSVC Win32 Rust off and on, MSVC x64 Rust on and GNU x64 Rust off, 7/7 under AddressSanitizer on x86 and x64. Both engine binaries reached the missing BIGFILE diagnostic. tests/mesh.cpp uses a stand-in for PCDX11RenderModel. It checks every converted field on both widths, compares convertMesh with relocateMesh on x86, and covers absent parts, a placeholder, cache hits and 27 malformed meshes. The DX11 mesh drawing path was compiled but not run.

Known limits:

* The bone table (5C) and the block at 70 have unknown layouts. Only their start is checked. The skeleton pointer in MeshHeader is unused.
* Whether real meshes satisfy the 4-byte alignment and material count checks is unknown.
* Texture payloads contain no relocated pointers, but PCDX11Texture::resFill trusts the header. Render model data (27) was not examined.

## Native models

The x64 test build now converts each dtp::Model referenced by an object, with its segment lists and bone map header. ObjectSection owns the results and converts a model referenced twice once. Segment counts, bone counts and block sizes are checked. x86 still overlays the payload and does not check them.

Verified on 2026-12-29 with the same matrix and commands as below: 7/7 CTests on MSVC Win32 Rust off and on, MSVC x64 Rust on and GNU x64 Rust off, 6/6 under AddressSanitizer on x86 and x64. Both engine binaries reached the missing BIGFILE diagnostic. tests/object.cpp compares fields and segments on both widths and covers five malformed models, an unknown pointer, a model without a segment list and a repeated model.

Known limits, native build only:

* The nine untyped Model pointers (serialized at 0, 10, 14, 18, 2C, 44, 48, 4C and 50) have no users and are omitted and logged when present.
* renderMesh is a runtime object. Tests use a stand-in address because no native render resource handler exists yet.
* Bone map entries, HInfo and animations are borrowed serialized bytes. HInfo has no definition in the tree.
* oldNumSegments is checked against oldSegmentList even when a segment list replaces it. Confirm with real assets that this is not too strict.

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

Run after the environment setup in BASELINE.md, once per tree. Trees can build and test concurrently.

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

Run from the checkout root after setting up the temporary MSVC environment in BASELINE.md. For x64 the matching Tools.HostX64.TargetX64, English resources, CRT.x64 desktop and store, and ASAN.X64 packages came from the same VS catalog and Microsoft.Windows.SDK.CPP.x64 10.0.26100.8249 from NuGet. Alternatively use the x64 Native Tools prompt with Ninja and Rust on PATH and omit the temporary PATH and LIB overrides.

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

Run the Win32 environment setup in BASELINE.md first. MSVC AddressSanitizer passed both focused tests. Use Release for CMake compiler probes because this temporary toolchain lacks the debug sanitizer library.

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

The two Win32 Release engine builds linked. Four CTests passed per configuration on MSVC x86 Rust OFF and ON, and standalone Windows GNU x64 Rust ON. Use the Win32 commands in BASELINE.md or rerun the existing build trees from the checkout root with the documented compiler environment. The standalone tests now need both C (bundled miniz) and C++.

~~~powershell
foreach ($dir in "$env:TEMP/ic-win","$env:TEMP/ic-winrust","$env:TEMP/ic-loader64") {
    ctest --test-dir $dir --output-on-failure
}
~~~

cdcResource/DRMReader.h and ResolveReceiver.cpp separate CDRM unpacking, DRM layout validation and x86 materialization. tests/resource.cpp covers actual miniz compression, bad chunk lengths, corrupt streams, every truncated prefix of the two fixtures, unaligned input, invalid sections, counts, dependency termination, patch limits, four-byte sentinels, target arithmetic overflow and simulated addresses above 4 GiB. See docs/PORTABILITY.md for the relocation inventory. No runtime speed claim. The plan allocates a record per fixup, so measure memory with large resources.

Compatibility assumptions still need licensed assets. Empty section tables, nonzero type 3 counts, offsets equal to the target length, empty CDRM chunks and unequal raw chunk lengths are rejected. Queued invalid resources now fail before registration. An empty result retries only when dependencies are outstanding. The separate synchronous helper still exits on file I/O failure.

The synthetic handler milestone is recorded above. Keep the pointer guard until native consumers can use the side table.

## Asset-independent archive rewrite

Use the Win32 commands in BASELINE.md. Each configuration now runs five CTests. For the standalone x64 test use the GNU reproduction in BASELINE.md with a fresh build directory and replace zig cc with zig c++ in the compiler wrapper to supply the standard library. Run CMake from the temporary directory with an absolute tests source path if the Zig compiler probe emits a file named "-".

The MSVC Win32 Release engine rebuilt and reached the missing asset message with Rust OFF and ON. All three CTests passed in each and on standalone GNU x64 with Rust ON. tests/loader.cpp exercises the production readIndex, pathCrc32, lookupEntry and request queue with temporary two-part files. Cases cover mixed case, lengths 0/1/255/256/4096, missing parts, truncated header and index, zero and excessive counts, unterminated prefix, unsorted keys, part overflow, duplicate language masks, missing last match, payload delivery and short reads. No game assets or rendered scene involved.

Median ns per 64-byte checksum from five 500,000-call batches in the Rust-enabled binaries, checksum 350a2110. MSVC x86 bit loop 352.75, C++ table 94.73, Rust table 103.91. GNU x64 bit loop 293.72, C++ table 92.97, Rust table 114.22. The default C++ implementation now uses the table. The original unsigned bit loop remains the oracle and ICARUS_RUST still selects Rust. No load-time or frame-time claim.

ArchiveFileSystem owns typed arrays and opens only referenced parts within the existing nine-part limit. HackFileSystem reports short reads as status 4. FileSystem::processUntil stops on failure. FSHelper_ReadFile returns null for missing optional IDs and reports and exits on a failed required read because its consumers assume success. Next test payload extent and offset arithmetic using compressed and uncompressed fixtures before tightening those rules. Verify real part sizes, masks, compression and reload requirements when assets are available.
