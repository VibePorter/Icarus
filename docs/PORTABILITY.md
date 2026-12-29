# Portability

* cdcFile/ArchiveCrc.h asserts a 72-byte, four-aligned ArchiveHeader and fileCount offset 68. tests/archive.cpp copies a little-endian fixture with memcpy on both pointer widths. ArchiveFileSystem.cpp asserts 16-byte BigfileEntry. readIndex starts hashes at word 18 and expects 20 bytes per file. The loader checks the count by dividing remaining bytes by 20 before multiplying. Both test widths reject truncated lists and unterminated prefixes.
* cdcResource/DRMReader.h reads little-endian fields bytewise. The 32-byte file header precedes 20-byte section records and dependency lists. The decoder uses masks for the 1/7/24 fields and checks 16-byte alignment advances against remaining bytes. The pointer-free plan keeps byte positions in size_t and on-disk fields in fixed-width integers.
* cdcResource/DRM.h still restricts the engine to x86. ResolveReceiver.cpp converts a validated plan to runtime bitfields and applies four-byte writes only under a pointer-width assertion. tests/resource.cpp exercises the shared decoder and resolver on x86 and x64. The standalone x64 queue selects NativeTable for the generic, DTP and object handlers. Resolve.cpp independently guards the full engine. Other handlers, Linux and ARM64 remain open.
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

ResolveObject::readRootIds checks the four-byte count against declared section bytes and copies plain IDs and kind-2 handle values into a vector. It rejects pointer slots in the list. LogicInput and the pickup shop use this API. DTPDataSection records the allocated payload length in its private 16-byte header, rejects incompatible cache sizes and guards out-of-range ids. The synthetic DTP target is opaque bytes. Nested game structures still require their own migration.

## Object conversion

cdcResource/ObjectData.h reads the 0x130-byte ObjectBaseData block by serialized offset and reports Ready, Null, Missing, External or Invalid. SectionRecord::locate maps an address back to a section and its remaining bytes, searching this record and then its direct and indirect dependencies. pointerField reads a recorded slot, or the patched word of an x86 cache hit. Handlers override constructResolved to receive the record. Returning false clears the record and fails the resource.

In native builds ObjectSection owns the serialized bytes, the converted Object and ObjectBaseData, their models with segments, and the sound and animation graph arrays. GetResolveBasePointer returns the bytes that relocations are relative to and GetBasePointer returns the Object. On x86 both are the payload. Object, animation and tune data pointers are borrowed from the DTP section.
