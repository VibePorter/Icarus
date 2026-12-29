#pragma once
#include <cstdint>
#include <vector>
#include "IRenderTerrain.h"
#include "TerrainData.h"

// Pointer handling for serialized terrain, independent of any graphics device.
// The DRM relocations only cover RenderTerrainData and its texture and material
// lists. Everything else is an offset from the header or an index.

namespace cdc {

struct SectionRecord;

#ifndef ICARUS_NATIVE_RESOURCES
// Turn offsets and indices into addresses in place. Unchecked, and must run only once.
// Vertex buffers keep primaryVertexDataOffset, which the backend replaces by a buffer.
void relocateTerrain(RenderTerrainData *data);
#endif

struct NativeTerrain {
	const RenderTerrainDataHeader *header = nullptr; // offsets are still serialized ones
	const IRenderTerrain::Node *nodes = nullptr;
	const uint16_t *indices = nullptr;
	const void *extra = nullptr; // at dword3C, unknown layout
	std::vector<RenderTerrainGroup> groups;
	std::vector<RenderTerrainVertexBuffer> vertexBuffers; // pPrimaryVertexBuffer is created by the backend
	std::vector<const void*> vertices; // one per vertex buffer
	std::vector<TerrainChunkArray*> geometry; // one per node, may be null
};

// Build native tables from unmodified payload bytes, without touching them.
// Plain pointers and chunk arrays are borrowed. Returns false, and leaves the
// result alone, if a part exceeds the section or an index exceeds its table.
bool convertTerrain(const SectionRecord& record, uint32_t section, NativeTerrain& out);

}
