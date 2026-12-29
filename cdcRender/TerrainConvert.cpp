#include <cstddef>
#include <cstdio>
#include "PayloadView.h"
#include "TerrainConvert.h"
#include "Types.h"

namespace cdc {

static uint32_t terrainPasses(uint16_t flags) {
	// TODO: should be 0x52CB = Depth, Composite, Translucent, AlphaBloomFSX,
	// Predator, Shadow, Normal, NonNormalDepth
	// HACK: only these are implemented right now
	uint32_t passes = // 0x100A
		(1 << kPassIndexTranslucent) |
		(1 << kPassIndexComposite) |
		(1 << kPassIndexNormal);

	if (flags & 2)
		passes = (1 << kPassIndexShadow); // 0x200
	if (flags & 4)
		passes &= ~(1 << kPassIndexShadow); // ~0x200
	return passes;
}

#ifndef ICARUS_NATIVE_RESOURCES
static_assert(sizeof(RenderTerrainData) == 0x10);
static_assert(sizeof(RenderTerrainGroup) == 0x20 && sizeof(RenderTerrainVertexBuffer) == 0x10);

void relocateTerrain(RenderTerrainData *data) {
	RenderTerrainDataHeader *header = data->pHeader;
	char *base = (char*)header;
	CommonMaterial **materials = data->pMaterials->data;
	TextureMap **textures = data->pTextures->data;

	auto *groups = (RenderTerrainGroup*)(base + header->groupOffset);
	for (uint32_t i = 0; i < header->numGroups; i++) {
		RenderTerrainGroup& group = groups[i];
		for (uint32_t j = 0; j < 4; j++) {
			const uint32_t index = group.m_instanceTextureIndices[j];
			group.m_pInstanceTextures[j] = index != uint32_t(-1) ? textures[index] : nullptr;
		}
		const uint32_t material = group.materialIndex;
		group.m_pMaterial = materials[material];
		printf("  material %u -> %p\n", material, (void*)group.m_pMaterial);
		group.renderPasses = terrainPasses(group.flags);
	}

	// index layout information
	std::vector<VertexDecl*> layouts(header->numLayouts);
	auto *layoutStream = (uint32_t*)(base + header->layoutOffset);
	for (auto& layout : layouts) {
		layout = (VertexDecl*)layoutStream;
		layoutStream += 4 + 2 * layout->numAttr;
	}
	auto *buffers = (RenderTerrainVertexBuffer*)(base + header->vbOffset);
	for (uint32_t i = 0; i < header->numVertexBuffers; i++)
		buffers[i].pVertexDecl = layouts[buffers[i].vertexDeclIndex];

	// convert offsets to pointers to TerrainChunkArray
	auto *geometry = (uintptr_t*)(base + header->geomOffset);
	for (uint32_t i = 0; i < header->numNodes; i++)
		if (geometry[i])
			geometry[i] += (uintptr_t)base;
}
#endif

namespace {

using namespace payload;
constexpr uint32_t headerBytes = 0x44, nodeBytes = 0x20, groupBytes = 0x20, bufferBytes = 0x10;
constexpr uint32_t chunksAt = 4, chunkBytes = 0x10;
// These are borrowed, so their layout must not depend on the pointer width.
static_assert(sizeof(RenderTerrainDataHeader) == headerBytes && offsetof(RenderTerrainDataHeader, dword3C) == 0x3C);
static_assert(sizeof(IRenderTerrain::Node) == nodeBytes);
static_assert(offsetof(TerrainChunkArray, m_chunks) == chunksAt && sizeof(TerrainChunk) == chunkBytes);
static_assert(offsetof(TerrainChunk, m_startIndex) == 4);

bool checkChunks(const Block& terrain, uint32_t at, const RenderTerrainDataHeader& header) {
	if (!terrain.fits(at, 1, chunksAt) || !terrain.fits(at + chunksAt, terrain.half(at), chunkBytes))
		return false;
	const uint32_t count = terrain.half(at);
	for (uint32_t i = 0; i < count; i++) {
		const uint32_t chunk = at + chunksAt + i * chunkBytes;
		const uint32_t numIndices = terrain.half(chunk + 2), startIndex = terrain.word(chunk + 4);
		if (terrain.half(chunk) >= header.numGroups ||
			startIndex > header.numIndices || numIndices > header.numIndices - startIndex)
			return false;
	}
	return true;
}

}

bool convertTerrain(const SectionRecord& record, uint32_t section, NativeTerrain& result) {
	const uintptr_t start = record.pointerField(section, 4).value_or(0);
	const auto at = start ? record.locate(start) : std::nullopt;
	if (!at || at->remaining < headerBytes || start % 4)
		return false;
	const Block terrain {reinterpret_cast<const char*>(start), at->remaining};
	const auto& header = *reinterpret_cast<const RenderTerrainDataHeader*>(start);
	const CountedTable textures(record, record.pointerField(section, 8).value_or(0));
	const CountedTable materials(record, record.pointerField(section, 12).value_or(0));

	if (!terrain.fits(header.nodeOffset, header.numNodes, nodeBytes) ||
		!terrain.fits(header.groupOffset, header.numGroups, groupBytes) ||
		!terrain.fits(header.layoutOffset, header.numLayouts, declBytes) ||
		!terrain.fits(header.vbOffset, header.numVertexBuffers, bufferBytes) ||
		!terrain.fits(header.geomOffset, header.numNodes, 4) ||
		!terrain.fits(header.indicesOffset, header.numIndices, 2, 2) ||
		!terrain.fits(header.dword3C, 0, 1, 1)) // only the start is known
		return false;

	NativeTerrain out;
	out.header = &header;
	out.nodes = reinterpret_cast<const IRenderTerrain::Node*>(terrain.address(header.nodeOffset));
	out.indices = reinterpret_cast<const uint16_t*>(terrain.address(header.indicesOffset));
	out.extra = reinterpret_cast<const void*>(terrain.address(header.dword3C));

	out.groups.resize(header.numGroups);
	for (uint32_t i = 0; i < header.numGroups; i++) {
		RenderTerrainGroup& group = out.groups[i];
		const uint32_t raw = header.groupOffset + i * groupBytes;
		uintptr_t material = 0;
		if (!materials.entry(terrain.word(raw), material))
			return false;
		group.m_pMaterial = reinterpret_cast<CommonMaterial*>(material);
		group.vbIndex = terrain.word(raw + 4);
		if (group.vbIndex >= header.numVertexBuffers)
			return false;
		group.flags = uint16_t(terrain.half(raw + 8));
		group.renderPasses = terrainPasses(group.flags);
		for (uint32_t j = 0; j < 4; j++) {
			const uint32_t index = terrain.word(raw + 0x10 + j * 4);
			uintptr_t texture = 0;
			if (index != uint32_t(-1) && !textures.entry(index, texture))
				return false;
			group.m_pInstanceTextures[j] = reinterpret_cast<TextureMap*>(texture);
		}
	}

	// Declarations follow each other and vary in size.
	std::vector<uint32_t> layouts(header.numLayouts);
	uint32_t next = header.layoutOffset;
	for (auto& layout : layouts) {
		if (!terrain.fitsDecl(next))
			return false;
		layout = next;
		next += declBytes + terrain.half(next + 8) * uint32_t(sizeof(VertexElem));
	}

	out.vertexBuffers.resize(header.numVertexBuffers);
	out.vertices.resize(header.numVertexBuffers);
	for (uint32_t i = 0; i < header.numVertexBuffers; i++) {
		RenderTerrainVertexBuffer& buffer = out.vertexBuffers[i];
		const uint32_t raw = header.vbOffset + i * bufferBytes;
		const uint32_t verticesAt = terrain.word(raw), layout = terrain.word(raw + 12);
		buffer.pPrimaryVertexBuffer = nullptr;
		buffer.secondaryVertexDataOffset = terrain.word(raw + 4); // no users, so not checked
		buffer.numVertices = terrain.word(raw + 8);
		if (layout >= layouts.size())
			return false;
		buffer.pVertexDecl = reinterpret_cast<VertexDecl*>(terrain.address(layouts[layout]));
		const uint32_t stride = buffer.pVertexDecl->vertStrideA;
		if (!stride || !terrain.fits(verticesAt, buffer.numVertices, stride, 1))
			return false;
		out.vertices[i] = reinterpret_cast<const void*>(terrain.address(verticesAt));
	}

	out.geometry.resize(header.numNodes);
	for (uint32_t i = 0; i < header.numNodes; i++) {
		const uint32_t chunks = terrain.word(header.geomOffset + i * 4);
		if (!chunks)
			continue;
		if (!checkChunks(terrain, chunks, header))
			return false;
		out.geometry[i] = reinterpret_cast<TerrainChunkArray*>(terrain.address(chunks));
	}

	result = std::move(out);
	return true;
}

}
