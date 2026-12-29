# Ownership and boundaries

Windows shell → global file systems → archive index → ResolveObject cache → section loaders → scene and render lists → DX11 state and present. Game code also talks directly to DX11 and ImGui through spinnyCube. Isolate that dependency before swapping devices.

ArchiveFileSystem owns separate contiguous arrays for hashes and entries plus up to nine part handles. It commits these only after validation. ArchiveFile borrows the record and part, so keep the archive alive and do not reload it in place. FileUserBufferReceiver borrows destinations through processAll. ResolveObject references and section releases stay in C++ pending an unload audit. Keep native pointers and exceptions out of the byte ABI.

With ICARUS_RUST, pathCrc32 still copies and lowercases in C++ to retain platform conventions. Only the polynomial update crosses into icarus-resource. One call covers the entire key. The C ABI uses cdecl, const bytes, size_t and a u32 result. One immutable readable allocation must cover the length through return. No retention, free, callbacks, mutable global state or allocation. Null or length above isize::MAX returns zero, also a valid checksum. Callers must validate lengths. Non-null invalid addresses cannot be detected. The bounded table and wrapping shifts have no panic path. The path API still requires a valid terminated string. Long paths may allocate in C++ before the call.

Keep the reference selectable. The default C++ table beat the Rust table on both tested configurations. Keep the bit loop as the test oracle. Batch keys only if profile data warrants cache interface changes. No need for cxx ownership wrappers, glam vector math or Rayon scheduling for a short serial recurrence. Use the same C++ clock for both sides. Consider Criterion for longer Rust-only regression sampling once variance matters. DRMReader borrows complete buffers and returns checked offsets. Its plan owns metadata only. ResolveReceiver keeps the unpacked storage alive through registration and applies fixups only to fresh sections. The engine still owns loaded resources and their lifetimes. Keep submission, allocation and destruction together inside each graphics backend.

## Loaded section lifetime

ResolveObject owns its SectionRecord through unique_ptr. A successful StartResource grants one reference, including cache hits. A null handler, language mismatch or UINT32_MAX result grants none. Domain zero is valid. Only fresh sections receive data, end and construction calls. Clear discards resolved slots before releasing references through the acquiring handlers. Keep the registry and external dependencies alive until all records are retired. This code assumes serialized access. A record borrows the records of its dependencies for lookups. ResolveObject releases its own record before its dependencies.

DRMIndex tracks addresses per path and permits multiple owners of one base. ResolveObject::Release removes debug registrations before releasing the record. The explorer checks bounds and uses registered payloads. An address for a wrapper with unknown size identifies only that exact address. The debugger and native slot table borrow memory and never extend its lifetime.

An object slot counts one reference per owning record and is freed with the last. The tracker's ResolveObject pointer only tracks the request and is cleared when that request is cancelled, fails or is finally released. A slot whose data disappears while its own request is pending returns to state 1.

## Resolver queue

HackFileRequest starts with one caller reference and one queue reference. The resolver drops its request reference on terminal delivery or cancellation. Final release detaches the cache and weak dependency links first. A cancelled queued receiver loses its owner and deletes itself when the queue delivers failure. A waiting receiver has no queued request and can be destroyed immediately. Drain the queue before destroying the filesystem. These transitions assume serialized dispatch.

A parent owns its dependencies. Children keep weak backlinks until notified or unlinked. Reject cycles before adding an owning edge. Wait for every pending edge and submit one retry without acquiring the same dependencies twice. This assumes the archive contents stay stable across reads. Failed objects leave the cache before callbacks, retain a failed flag for existing holders and require Release. Creating the path again starts an independent attempt. The resolver pins objects during completion callbacks. Cancellation callbacks must not release an already surrendered final reference.

## Native consumer access

The queue records resolved value, source offset, relocation kind and resolution status in SectionRecord. Each entry sorts its slots once for binary search. ResolveObject exposes pointerAt for navigation and readRootIds for count-prefixed ID databases. The latter copies IDs so callers do not retain references to serialized arrays. The representation adds metadata to Win32 loads as well. Check memory cost and load time before extending it across more handlers.
