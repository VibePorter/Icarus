#include <cstdio>
#include <cstring>
#include <windows.h>
#include "buffers/PCDX11StaticIndexBuffer.h"
#include "buffers/PCDX11StaticVertexBuffer.h"
#include "CommonRenderTerrainInstance.h"
#include "CommonMaterial.h"
#include "Culling/Primitives.h"
#include "Culling/Primitives_inlines.h"
#include "Culling/BasicPrimitives_inlines.h"
#include "PCDX11RenderDevice.h"
#include "PCDX11RenderTerrain.h"
#include "PCDX11StaticPool.h"
#include "PCDX11TerrainDrawable.h"
#include "TerrainData.h"
#include "Types.h"
#include "VertexDeclaration.h"

namespace cdc {

PCDX11RenderTerrain::PCDX11RenderTerrain(PCDX11RenderDevice *renderDevice, uint32_t size) :
	CommonRenderTerrain(),
	PCDX11RenderExternalResource(renderDevice)
{
	m_resourceDataSize = size;
#ifdef _WIN32
	m_pResourceData = (RenderTerrainData*) VirtualAlloc(0, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
#else
	m_pResourceData = (RenderTerrainData*) new char[size];
#endif
}

PCDX11RenderTerrain::~PCDX11RenderTerrain() {
	delete indexBuffer;
	vertexBuffers.clear();
	if (m_pResourceData) {
	#ifdef _WIN32
		VirtualFree(m_pResourceData, 0, MEM_RELEASE);
	#else
		delete[] (char*) m_pResourceData;
	#endif
	}
}

void PCDX11RenderTerrain::recordDrawables(CommonRenderTerrainInstance *instance, Matrix *matrix, const CullingFrustum *frustum) {
	auto *terrainState = new (renderDevice, 0) PCDX11TerrainState;

	terrainState->renderTerrain = this;
	terrainState->renderTerrainInstance = nullptr;
	terrainState->scene = renderDevice->getScene();
	terrainState->m_toWorld = *matrix;
	terrainState->m_pInstanceData = instance->instanceData;
	terrainState->nextEntry = nullptr;
	terrainState->m_pInstanceParams = instance->m_pCurrentInstanceParams;

	// instead of queueing the terrainstate on the renderdevice
	// build the drawables right now
	BuildDrawables(terrainState, frustum);
}

static PCDX11RenderTerrain::RenderChunk s_mergableChunks[0x10000];

void PCDX11RenderTerrain::BuildDrawables(PCDX11TerrainState *terrainState, const CullingFrustum *frustum) {

	uint32_t flags = 0; // TODO

	{
		Matrix& m = terrainState->m_toWorld;
		float *a = m.m[0];
		float *b = m.m[1];
		float *c = m.m[2];
		float cross[] = {
			a[1] * b[2] - a[2] * b[1],
			a[2] * b[0] - a[0] * b[2],
			a[0] * b[1] - a[1] * b[0]
		};
		float sign = cross[0] * c[0] + cross[1] * c[1] + cross[2] * c[2];
		// sign *= terrainState->scene.viewport.invViewMatrix.m[0][0];
		sign *= -1.0f; // HACK
		if (sign < 0.0f)
			flags |= 2;
	}

	// hack implementation
	for (uint32_t i=0; i<m_pHeader->numNodes; i++) {
		TerrainChunkArray *chunkArray = m_ppGeometry[i];
		if (!chunkArray)
			continue;
		if (frustum) {
			const IRenderTerrain::Node& node = m_pNodes[i];
			BasicCullingVolume volume;
			volume.m_data.box.SetFromCenterAndExtents(
				Vector3{node.center[0], node.center[1], node.center[2]}, Vector3{node.extents[0], node.extents[1], node.extents[2]});
			volume.m_type = kVolumeBox;
			volume.Transform(terrainState->m_toWorld);
			if (!Intersects(volume, *frustum))
				continue;
		}

		for (uint32_t j=0; j<chunkArray->m_numTerrainChunks; j++) {
			TerrainChunk *chunk = &chunkArray->m_chunks[j];
			RenderTerrainGroup *group = &m_pGroups[chunk->m_groupIndex];
			auto **terrainChunkPtr = new (renderDevice->linear30) TerrainChunk*;
			*terrainChunkPtr = chunk;
			auto *drawable = new (renderDevice, 0) PCDX11TerrainDrawable(
				group,
				terrainChunkPtr,
				1,
				flags,
				terrainState);

			if (group->flags & 0x8000) // HACK
				continue;

			uint32_t renderPasses =
				group->renderPasses &
				group->m_pMaterial->GetRenderPassMask(false);
			renderDevice->recordDrawable(drawable, renderPasses, false);
		}
	}

/*
	PCDX11RenderTerrain::RenderChunk *chunkIt = s_mergableChunks;	
	ProcessSinglePassList(s_mergableChunks, chunkIt, terrainState, flags);
*/
}

/*
void PCDX11RenderTerrain::ProcessSinglePassList(
	PCDX11RenderTerrain::RenderChunk *beginChunk,
	PCDX11RenderTerrain::RenderChunk *endChunk,
	PCDX11TerrainState *terrainState,
	uint32_t flags)
{
	// hack implementation
	uint32_t numChunks = endChunk - beginChunk;
	auto terrainChunks = new (renderDevice->linear34) TerrainChunk*[numChunks];
	for (uint32_t i=0; i<numChunks; i++) {
		terrainChunks[i] = numChunks[i]->m_pGeometry;
	}

	// HACK: instead of batching, this makes one drawable per chunk
	for (uint32_t i=0; i<numChunks; i++) {
		RenderTerrainGroup *group = CommonRenderTerrain::m_pGroups[chunk->m_pGeometry->m_groupIndex];
		auto *drawable = new (renderDevice, 0) PCDX11TerrainDrawable(
			group,
			terrainChunks+i,
			1,
			flags,
			terrainState);
		renderDevice->recordDrawable(drawable, group->renderPasses, false);
	}
}
*/

void PCDX11RenderTerrain::resFree() {
	delete this;
}

void PCDX11RenderTerrain::resFill(void* src, uint32_t size, uint32_t offset) {
	memcpy(((char*)m_pResourceData) + offset, src, size);
}

char *PCDX11RenderTerrain::resGetBuffer() {
	return (char*)m_pResourceData;
}

#ifdef ICARUS_NATIVE_RESOURCES
void PCDX11RenderTerrain::resConstruct() {
	fprintf(stderr, "PCDX11RenderTerrain::resConstruct needs resolved pointers\n");
}

bool PCDX11RenderTerrain::resConstructResolved(const SectionRecord& record, uint32_t section) {
	if (!convertTerrain(record, section, native))
		return false;

	auto *device = PCDX11RenderExternalResource::renderDevice;
	for (auto& buffer : native.vertexBuffers)
		if (!device->m_pStaticVertexPool->canAlloc(buffer.pVertexDecl->vertStrideA, buffer.numVertices))
			return false;
	if (!device->m_pStaticIndexPool->canAlloc(2, native.header->numIndices))
		return false;

	// The rest of the engine expects mutable pointers, but only modifies groups and buffers.
	m_pHeader = const_cast<RenderTerrainDataHeader*>(native.header);
	m_pNodes = const_cast<IRenderTerrain::Node*>(native.nodes);
	m_pGroups = native.groups.data();
	m_pVertexBuffers = native.vertexBuffers.data();
	m_ppGeometry = native.geometry.data();
	m_dword28 = const_cast<void*>(native.extra);
	createResources(native.vertices, native.indices);
	return true;
}
#else
void PCDX11RenderTerrain::resConstruct() {

	printf("PCDX11RenderTerrain::resConstruct %p\n", this);

	RenderTerrainDataHeader *header = m_pHeader = m_pResourceData->pHeader;
	printf("  num materials %d\n", m_pResourceData->pMaterials->length);
	printf("  num textures %d\n", m_pResourceData->pTextures->length);

	relocateTerrain(m_pResourceData);

	m_pNodes = (IRenderTerrain::Node*)(((char*)header) + header->nodeOffset);
	m_pGroups = (RenderTerrainGroup*)(((char*)header) + header->groupOffset);
	m_pVertexBuffers = (RenderTerrainVertexBuffer*)(((char*)header) + header->vbOffset);
	m_ppGeometry = (TerrainChunkArray**)(((char*)header) + header->geomOffset);

	// convert offset to pointer for unknown thing
	m_dword28 = (void*)(((char*)header) + header->dword3C);

	std::vector<const void*> vertices(header->numVertexBuffers);
	for (uint32_t i=0; i<header->numVertexBuffers; i++)
		vertices[i] = ((char*)header) + m_pVertexBuffers[i].primaryVertexDataOffset;
	createResources(vertices, (uint16_t*)(((char*)header) + header->indicesOffset));
}
#endif

void PCDX11RenderTerrain::createResources(const std::vector<const void*>& vertices, const uint16_t *indices) {
	for (uint32_t i=0; i<vertices.size(); i++) {
		auto& buffer = m_pVertexBuffers[i];
		auto &owned = vertexBuffers.emplace_back(std::make_unique<PCDX11StaticVertexBuffer>(
			PCDX11RenderExternalResource::renderDevice->m_pStaticVertexPool,
			buffer.pVertexDecl->vertStrideA,
			buffer.numVertices,
			const_cast<void*>(vertices[i])));
		buffer.pPrimaryVertexBuffer = owned.get();
	}

	indexBuffer = new PCDX11StaticIndexBuffer(
		PCDX11RenderExternalResource::renderDevice->m_pStaticIndexPool,
		m_pHeader->numIndices,
		const_cast<uint16_t*>(indices));
}

}
