# Portability

* cdcFile/ArchiveCrc.h asserts a 72-byte, four-aligned ArchiveHeader and fileCount offset 68. tests/archive.cpp copies a little-endian fixture with memcpy on both pointer widths. ArchiveFileSystem.cpp asserts 16-byte BigfileEntry. readIndex starts hashes at word 18 and expects 20 bytes per file. The loader checks the count by dividing remaining bytes by 20 before multiplying. Both test widths reject truncated lists and unterminated prefixes.
* cdcResource/DRMReader.h reads little-endian fields bytewise. The 32-byte file header precedes 20-byte section records and dependency lists. The decoder uses masks for the 1/7/24 fields and checks 16-byte alignment advances against remaining bytes. The pointer-free plan keeps byte positions in size_t and on-disk fields in fixed-width integers.
* Windows MSVC x64 uses `ICARUS_NATIVE_RESOURCES` with the full DX11 section registry. Win32 applies four-byte writes under a pointer-width assertion. Both resolve IDs from the validated input bytes. Local and cross-section fixups may carry end addresses, and consumers still check their own read extents. Both widths have run the same installed scene through load, render, unload, reload and shutdown. Linux and ARM64 engine builds remain open.
* For Switch, keep an ARM64 scalar baseline and test NEON results against it. Budget shared memory for textures, transient targets and uploads together. Measure cache visibility, bandwidth, residency, worker count and command submission on hardware. Start with one submission thread and adjustable workers. Give deko3d separate shader compilation, heap alignment, cache management and fences. Desktop coherent linear images and Vulkan feature sets are not portable assumptions.

## Relocation inventory

The block begins with five little-endian counts. Each source slot must fit four bytes in the declared payload. Records are grouped by kind. Missing handlers skip writes, matching the reference fallback. Validate actual handler allocation sizes before assuming the declared bounds cover every transformed resource.

| Kind | Bytes | Interpretation |
|---|---:|---|
| 0 | 8 | Byte site and local byte target offset |
| 1 | 8 | Low 14 bits select section, next 24 encode site in words, high 26 encode target byte offset |
| 2 | 4 | Low 25 bits encode site in words, high 7 select handler. Replace ID with domain ID |
| 3 | unknown | Reject nonzero counts, since the original skips this group without advancing |
| 4 | 4 | Same encoding as 2. Resolve a wrapped base pointer or null on missing ID |

The Win32 adapter materializes addresses into four-byte slots. A widened engine must change the consumers before changing the write width. Preserve original bytes and map (owner, section, site) to native values, with retirement on unload.


SectionRecord::Storage::NativeTable keeps uintptr_t values in per-section vectors sorted by byte site. A cache hit resolves into its own table from unchanged bytes. A null pointer has a present zero value. A skipped source or missing target has no value. X86Payload is the engine policy and only patches fresh sections. Never mix the two policies on a shared handler cache. GenericSection now maps monotonically assigned 32-bit handles to owned native buffers. Zero and UINT32_MAX are reserved. No reuse within one handler lifetime. The newest live allocation wins duplicate section ID lookups. Releasing it restores the prior binding. This is a compatibility assumption pending asset validation. ObjectSection constructs through the checked reader below. Other production construction routines still expect patched bytes.

## Consumer boundary

ResolveObject::pointerAt only exposes resolved pointer slots. A resolved null, unpatched scalar and resource ID have distinct meanings. The DRM explorer follows these values on hover. The Win32 adapter records fresh fixups only. It does not reconstruct fixups for an already patched cache hit. The native path resolves from unchanged bytes on each acquisition. All pointer results are borrowed until the owning resources unload.

ResolveObject::readRootIds checks the four-byte count against declared section bytes and copies plain IDs and kind-2 handle values into a vector. It rejects pointer slots in the list. Logic inputs, pickups and objectives use this API. DTPDataSection records the allocated payload length, rejects incompatible cache sizes and guards out-of-range IDs. Native consumers use typed accessors for layouts that cannot be identified by section subtype. The DTP handler tracks live relocation records for cached IDs and invalidates converted views that borrow runtime objects when their source record retires.

## Object conversion

cdcResource/ObjectData.h reads the 0x130-byte ObjectBaseData block by serialized offset and reports Ready, Null, Missing, External or Invalid. SectionRecord::locate maps an address back to a section and its remaining bytes, searching this record and then its direct and indirect dependencies. pointerField reads a recorded slot, or the patched word of an x86 cache hit. Handlers override constructResolved to receive the record. Returning false clears the record and fails the resource.

In native builds ObjectSection owns the serialized bytes, the converted Object and ObjectBaseData, their models with segments, their sounds, and the sound and animation graph arrays. DTPDataSection owns the converted sound of a resource that is a SoundPlex. GetBasePointer returns it, and GetResolveBasePointer returns the payload. GetResolveBasePointer returns the bytes that relocations are relative to and GetBasePointer returns the Object. On x86 both are the payload. Object, animation and tune data pointers are borrowed from the DTP section.

Render meshes have a native conversion in cdcRender/MeshData.h that borrows vertices, indices, declarations and bone tables from the payload. cdcRender/TerrainConvert.h does the same for terrain. PCDX11RenderModel and PCDX11RenderTerrain use them on x64 and patch the payload in place on x86. cdcRender/MaterialConvert.h copies materials completely, so their payload is freed after conversion. cdcScript/ScriptConvert.h converts all scripts of a DRM together, and cdcAnim/AnimConvert.h converts animation fragments and state graphs. Both keep the payload, because strings, initial values and animation tables stay there. cdcScene/SceneConvert.h converts a cell group as part of cdcWorld/LevelConvert.h, which stream.cpp uses for the units it loads. The converted level is freed with its resource, together with the intro data that cdcWorld/IntroExtraDataConvert.h converts on first use. game/GlobalData.h does the same for the objects loaded at startup. BSP nodes keep indices on both widths. The rest of the cdcRender backend compiles for x64, but only tests/dx11_resources.cpp and tests/dx11_draw.cpp run it there.

cdcSound/AudioDevice.h keeps audio library types out of the engine. The bundled FMOD Ex is x86 only, so every other target uses miniaudio. It ran on Windows x86 and x64. For Linux on x86-64 and ARM64 it was only compiled. Switch is not among its platforms and would need an output of its own, while the mixer and the sound bank reader can stay.
