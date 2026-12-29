#pragma once
#include <cstdint>
#include <vector>
#include "RenderMesh.h"

// Pointer handling for serialized meshes, independent of any graphics device.
// The DRM relocations only cover MeshHeader and its material and texture
// tables. ModelData refers to its own parts by offset from its start.

namespace cdc {

struct SectionRecord;

#ifndef ICARUS_NATIVE_RESOURCES
// Turn offsets and indices into addresses in place. Unchecked, and must run only once.
// Returns false for a placeholder mesh, which stays unpatched.
bool relocateMesh(MeshHeader *header);
#endif

struct NativeMesh {
	ModelData data {};
	std::vector<PrimGroup> primGroups;
	std::vector<ModelBatch> batches;
	bool placeholder = false; // vsSelect is -1. Only the scalars in data are valid.
};

// Build a native copy from unmodified payload bytes, without touching them.
// Vertices, indices, vertex declarations and bone tables are borrowed. Returns
// false if a part exceeds the section or a material index exceeds its table.
bool convertMesh(const SectionRecord& record, uint32_t section, NativeMesh& out);

}
