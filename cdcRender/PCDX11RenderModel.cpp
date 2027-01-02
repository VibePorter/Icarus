#include "PCDX11RenderModel.h"
#include <cstring>
#include <cstdio>
#include "CommonRenderModelInstance.h"
#include "PCDX11Material.h"
#include "PCDX11RenderDevice.h"
#include "PCDX11StaticPool.h"
#include "buffers/PCDX11StaticIndexBuffer.h"
#include "buffers/PCDX11StaticVertexBuffer.h"
#include "VertexDeclaration.h"

namespace cdc {

PCDX11RenderModel::PCDX11RenderModel(PCDX11RenderDevice *renderDevice, uint32_t size) :
	RenderMesh(),
	PCDX11RenderExternalResource(renderDevice),
	size(size)
{
	static AllocRequester MEM_RENDER_MODEL;
	meshHeader = (MeshHeader*)
		PCDX11RenderExternalResource::renderDevice->AllocateMemory(size, 32, &MEM_RENDER_MODEL);
}

PCDX11RenderModel::~PCDX11RenderModel() {
	delete indexBuffer;
	for (uint32_t i = 0; i<numModelBatches; i++) {
		ModelBatch *batch = &modelBatches[i];
		delete static_cast<PCDX11StaticVertexBuffer*>(batch->staticVertexBuffer);
		batch->staticVertexBuffer = nullptr;
	}
	// TODO
	delete[] tab0Ext128Byte;
	delete[] tab0Ext16Byte;
	PCDX11RenderExternalResource::renderDevice->FreeMemory(meshHeader);
}

void PCDX11RenderModel::resFree() {
	// HACK
	delete this;
}

void PCDX11RenderModel::resFill(void* src, uint32_t size, uint32_t offset) {
	memcpy((char*)meshHeader + offset, src, size);
}

char *PCDX11RenderModel::resGetBuffer() {
	return (char*)meshHeader;
}

#ifdef ICARUS_NATIVE_RESOURCES
void PCDX11RenderModel::resConstruct() {
	fprintf(stderr, "PCDX11RenderModel::resConstruct needs resolved pointers\n");
}

bool PCDX11RenderModel::resConstructResolved(const SectionRecord& record, uint32_t section) {
	if (!convertMesh(record, section, native))
		return false;
	if (native.data.magic != 0x6873654D)
		printf("unexpected mesh magic %08x\n", native.data.magic);

	auto *device = PCDX11RenderExternalResource::renderDevice;
	for (auto& batch : native.batches)
		if (!device->m_pStaticVertexPool->canAlloc(((VertexDecl*)batch.format)->vertStrideA, batch.numVertices))
			return false;
	if (!native.placeholder && !device->m_pStaticIndexPool->canAlloc(2, native.data.numIndices))
		return false;

	mesh = &native.data;
	if (!native.placeholder)
		createResources();
	return true;
}
#else
void PCDX11RenderModel::resConstruct() {
	mesh = meshHeader->mesh;
	char *magic = (char*)&mesh->magic;

	printf("reading mesh with magic \"%c%c%c%c\" (header %p) ", magic[0], magic[1], magic[2], magic[3], meshHeader);
	if (mesh->magic == 0x6873654D)
		printf("OK\n");
	else
		printf("NG\n");
	printf(" header.mesh      = %p\n", meshHeader->mesh);
	printf(" header.ptr4      = %p\n", meshHeader->ptr4);
	printf(" header.materials = %p\n", meshHeader->materials);
	printf(" header.skeleton  = %p\n", meshHeader->skeleton);

	if (relocateMesh(meshHeader))
		createResources();
}
#endif

void PCDX11RenderModel::createResources() {
	primGroups = mesh->primGroups;
	numPrimGroups = mesh->primGroupCount;
	modelBatches = mesh->meshTable;
	numModelBatches = mesh->meshTable ? mesh->meshCount : 0;

	for (uint32_t i = 0; i<numModelBatches; i++) {
		ModelBatch *batch = &modelBatches[i];
		auto *layout = (VertexDecl*)batch->format;
		batch->staticVertexBuffer = new PCDX11StaticVertexBuffer(
			PCDX11RenderExternalResource::renderDevice->m_pStaticVertexPool,
			layout->vertStrideA,
			batch->numVertices,
			(void*)batch->vertices);
		printf("%d:%d indices\n", i, batch->numVertices);
	}

	if (mesh->numIndices != 0) {
		printf("%d indices\n", mesh->numIndices);
		indices = mesh->indices;
		indexBuffer = new PCDX11StaticIndexBuffer(
			PCDX11RenderExternalResource::renderDevice->m_pStaticIndexPool,
			mesh->numIndices,
			(void*)indices);
	}

	// create additional tables
	if (numPrimGroups) {
		tab0Ext128Byte = new PersistentPGData[numPrimGroups];
		for (uint32_t i=0; i<numPrimGroups; i++) {
			// TODO
		}
		tab0Ext16Byte = new NonPersistentPGData[numPrimGroups];
		for (uint32_t i=0; i<numPrimGroups; i++) {
			// TODO
			tab0Ext128Byte[i].material = static_cast<PCDX11Material*>(primGroups[i].material);
			tab0Ext128Byte[i].sub10.polyFlags = 0;
			tab0Ext128Byte[i].sub10.stencilSettings64 = nullptr;
			for (uint32_t j=0; j<16; j++)
				tab0Ext128Byte[i].sub10.streamDecls24[j] = nullptr;

			tab0Ext128Byte[i].hide = false; // HACK

			tab0Ext16Byte[i].mask8 = 0xffffffff;
			uint8_t f = primGroups[i].flags | (mesh->flags.depthLayer ? 2 : 0);
			if (f & 2)
				tab0Ext16Byte[i].mask8 &= ~(1 << kPassIndex8);
			if (f & 1) // probably shadow only
				tab0Ext16Byte[i].mask8 &= ~(// 0x50CB
					(1 << kPassIndexDepth) |
					(1 << kPassIndexComposite) |
					// (1 << kPassIndexOpaque) |
					(1 << kPassIndexTranslucent) |
					// (1 << kPassIndexFullScreenFX) |
					// (1 << kPassIndexPostFSX) |
					(1 << kPassIndexAlphaBloomFSX) |
					(1 << kPassIndexPredator) |
					// (1 << kPassIndex8) |
					// (1 << kPassIndexShadow) |
					// (1 << kPassIndexDepthDependent) |
					(1 << kPassIndexNormal) |
					// (1 << kPassIndexDeferredShading) | /* things look nicer when pure shadow casters don't run on this pass */
					(1 << kPassIndexNonNormalDepth));
		}
	}
}

bool PCDX11RenderModel::getBoundingBox(Vector3& min, Vector3& max) const {
	if (!mesh)
		return false;

	min.x = mesh->boundingBoxMin[0];
	min.y = mesh->boundingBoxMin[1];
	min.z = mesh->boundingBoxMin[2];
	min.w = mesh->boundingBoxMin[3];

	max.x = mesh->boundingBoxMax[0];
	max.y = mesh->boundingBoxMax[1];
	max.z = mesh->boundingBoxMax[2];
	max.w = mesh->boundingBoxMax[3];
	return true;
}

CommonIndexBuffer *PCDX11RenderModel::getIndexBuffer() {
	return indexBuffer;
}

}
