#include <cstddef>
#include <cstdio>
#include <cstring>
#include "MeshData.h"
#include "PayloadView.h"

namespace cdc {

#ifndef ICARUS_NATIVE_RESOURCES
static_assert(sizeof(MeshHeader) == 0x10 && sizeof(ModelData) == 0x80);
static_assert(sizeof(PrimGroup) == 0x40 && sizeof(ModelBatch) == 0x60);

bool relocateMesh(MeshHeader *header) {
	ModelData *mesh = header->mesh;
	uint32_t *fourBase = header->ptr4 + 1;
	void **materials = header->materials + 1; // first dword is count
	const uintptr_t base = reinterpret_cast<uintptr_t>(mesh);

	if (mesh->vsSelect == uint32_t(-1))
		return false;

	if (mesh->dword70)
		mesh->dword70 += base;

	// process table 0
	mesh->primGroups = (PrimGroup*)(base + (uintptr_t)mesh->primGroups);
	printf(" mesh.primGroupCount = %d\n", mesh->primGroupCount);
	for (uint32_t i = 0; i < mesh->primGroupCount; i++) {
		PrimGroup& group = mesh->primGroups[i];
		const uintptr_t index = (uintptr_t)group.material;
		group.material = (IMaterial*)materials[index];
		printf("  [%u] material %u -> %p\n", i, (uint32_t)index, (void*)group.material);
		for (uintptr_t *slot : {&group.dword2C, &group.dword30, &group.dword34, &group.dword38})
			if (*slot != uintptr_t(-1))
				*slot = fourBase[*slot];
	}

	// process table 1
	if (mesh->meshTable) {
		mesh->meshTable = (ModelBatch*)(base + (uintptr_t)mesh->meshTable);
		for (uint32_t i = 0; i < mesh->meshCount; i++) {
			ModelBatch& batch = mesh->meshTable[i];
			batch.vertices += base;
			batch.format += base;
			if (mesh->flags.hasBones)
				batch.matrixGatherOffsets = (uint32_t*)(base + (uintptr_t)batch.matrixGatherOffsets);
		}
	}

	if (mesh->numIndices != 0)
		mesh->indices += base;

	// patch potential bones table
	if (mesh->flags.hasBones)
		mesh->bonesTableMaybe += base;
	return true;
}
#endif

namespace {

using namespace payload;
constexpr uint32_t meshBytes = 0x80, groupBytes = 0x40, batchBytes = 0x60;

// Copy the pointer-free members first..last, serialized at [begin, end).
#define COPY_RUN(Type, dst, src, first, last, begin, end) do { \
	static_assert(offsetof(Type, last) + sizeof(Type::last) - offsetof(Type, first) == (end) - (begin)); \
	memcpy(reinterpret_cast<char*>(&(dst)) + offsetof(Type, first), (src) + (begin), (end) - (begin)); \
} while (0)

}

bool convertMesh(const SectionRecord& record, uint32_t section, NativeMesh& result) {
	const uintptr_t start = record.pointerField(section, 0).value_or(0);
	const auto at = start ? record.locate(start) : std::nullopt;
	if (!at || at->remaining < meshBytes || start % 4)
		return false;
	const Block mesh {reinterpret_cast<const char*>(start), at->remaining};

	NativeMesh out;
	ModelData& data = out.data;
	COPY_RUN(ModelData, data, mesh.start, magic, matTableMaybe, 0x00, 0x54);
	COPY_RUN(ModelData, data, mesh.start, primGroupCount, dword6C, 0x64, 0x70);
	COPY_RUN(ModelData, data, mesh.start, dword74, dword7C, 0x74, 0x80);
	if (data.vsSelect == uint32_t(-1)) {
		out.placeholder = true;
		result = std::move(out);
		return true;
	}

	const auto fours = findTable(record, record.pointerField(section, 4).value_or(0));
	const CountedTable materials(record, record.pointerField(section, 8).value_or(0));

	const uint32_t groupsAt = mesh.word(0x54), batchesAt = mesh.word(0x58);
	const uint32_t numBatches = batchesAt ? data.meshCount : 0;
	if (!mesh.fits(groupsAt, data.primGroupCount, groupBytes) || !mesh.fits(batchesAt, numBatches, batchBytes))
		return false;

	out.primGroups.resize(data.primGroupCount);
	for (uint32_t i = 0; i < out.primGroups.size(); i++) {
		PrimGroup& group = out.primGroups[i];
		const Block raw {mesh.start + groupsAt + i * groupBytes, groupBytes};
		COPY_RUN(PrimGroup, group, raw.start, vec0, dword24, 0x00, 0x28);
		COPY_RUN(PrimGroup, group, raw.start, dword3C, dword3C, 0x3C, 0x40);
		uintptr_t material = 0;
		if (!materials.entry(raw.word(0x28), material))
			return false;
		group.material = reinterpret_cast<IMaterial*>(material);
		uint32_t site = 0x2C;
		for (uintptr_t *slot : {&group.dword2C, &group.dword30, &group.dword34, &group.dword38}) {
			*slot = uintptr_t(-1);
			if (raw.word(site) != uint32_t(-1) && !tableEntry(fours, raw.word(site), *slot))
				return false;
			site += 4;
		}
	}

	out.batches.resize(numBatches);
	for (uint32_t i = 0; i < numBatches; i++) {
		ModelBatch& batch = out.batches[i];
		const Block raw {mesh.start + batchesAt + i * batchBytes, batchBytes};
		COPY_RUN(ModelBatch, batch, raw.start, minDist, word36, 0x00, 0x38);
		COPY_RUN(ModelBatch, batch, raw.start, dword44, dword48, 0x44, 0x4C);
		COPY_RUN(ModelBatch, batch, raw.start, numVertices, dword5C, 0x50, 0x60);
		batch.staticVertexBuffer = nullptr; // created by the backend

		const uint32_t formatAt = raw.word(0x4C), verticesAt = raw.word(0x3C), gatherAt = raw.word(0x38);
		if (!mesh.fitsDecl(formatAt))
			return false;
		batch.format = mesh.address(formatAt);
		const uint32_t stride = reinterpret_cast<VertexDecl*>(batch.format)->vertStrideA;
		if (!stride || !mesh.fits(verticesAt, batch.numVertices, stride, 1))
			return false;
		batch.vertices = mesh.address(verticesAt);
		if (data.flags.hasBones) {
			if (!mesh.fits(gatherAt, batch.commonCb3_numMatrices, 4))
				return false;
			batch.matrixGatherOffsets = reinterpret_cast<uint32_t*>(mesh.address(gatherAt));
		}
	}

	if (data.numIndices) {
		if (!mesh.fits(mesh.word(0x60), data.numIndices, 2, 2))
			return false;
		data.indices = mesh.address(mesh.word(0x60));
	}
	// The layouts of these two are unknown. Only their start is checked.
	if (data.flags.hasBones) {
		if (!mesh.fits(mesh.word(0x5C), 0, 1))
			return false;
		data.bonesTableMaybe = mesh.address(mesh.word(0x5C));
	}
	if (mesh.word(0x70)) {
		if (!mesh.fits(mesh.word(0x70), 0, 1, 1))
			return false;
		data.dword70 = mesh.address(mesh.word(0x70));
	}

	// Moving the vectors keeps their storage.
	data.primGroups = out.primGroups.empty() ? nullptr : out.primGroups.data();
	data.meshTable = out.batches.empty() ? nullptr : out.batches.data();
	result = std::move(out);
	return true;
}

}
