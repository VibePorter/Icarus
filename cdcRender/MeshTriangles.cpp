#include <cstdint>
#include <cstring>
#include "MeshTriangles.h"
#include "RenderMesh.h"
#include "VertexDeclaration.h"

namespace cdc {

namespace {

const VertexElem *find(const VertexDecl& decl, uint32_t kind) {
	for (uint32_t i = 0; i < decl.numAttr; i++)
		if (decl.attrib[i].attribKind == kind && decl.attrib[i].offset != 0xFFFF)
			return &decl.attrib[i];
	return nullptr;
}

bool readUV(const VertexElem& elem, const char *vertex, float *uv) {
	if (elem.format == 1) {
		std::memcpy(uv, vertex + elem.offset, 8);
		return true;
	}
	if (elem.format == 12 || elem.format == 19) { // the vertex shaders multiply it by 16
		int16_t packed[2];
		std::memcpy(packed, vertex + elem.offset, 4);
		uv[0] = packed[0] / 32767.f * 16.f;
		uv[1] = packed[1] / 32767.f * 16.f;
		return true;
	}
	return false;
}

}

std::vector<MeshTriangle> MeshTriangles(const ModelData& mesh, const std::function<bool(uint32_t)>& wanted) {
	std::vector<MeshTriangle> triangles;
	auto *indices = reinterpret_cast<const uint16_t*>(mesh.indices);
	if (!mesh.meshTable || !mesh.primGroups || !indices)
		return triangles;
	uint32_t group = 0;
	for (uint32_t i = 0; i < mesh.meshCount && triangles.empty(); i++) {
		const ModelBatch& batch = mesh.meshTable[i];
		auto *decl = reinterpret_cast<const VertexDecl*>(batch.format);
		auto *vertices = reinterpret_cast<const char*>(batch.vertices);
		const VertexElem *position = decl ? find(*decl, VertexElem::kPosition) : nullptr;
		const VertexElem *uv = decl ? find(*decl, VertexElem::kTexcoord1) : nullptr;
		const bool readable = vertices && position && uv && (position->format == 2 || position->format == 3) &&
			position->offset + 12u <= decl->vertStrideA && uv->offset + (uv->format == 1 ? 8u : 4u) <= decl->vertStrideA;
		for (uint32_t j = 0; j < batch.tab0EntryCount_30 && group < mesh.primGroupCount; j++, group++) {
			const PrimGroup& prims = mesh.primGroups[group];
			if (!readable || !wanted(group) || prims.startIndex > mesh.numIndices ||
				prims.triangleCount > (mesh.numIndices - prims.startIndex) / 3)
				continue;
			for (uint32_t t = 0; t < prims.triangleCount; t++) {
				MeshTriangle triangle {};
				bool good = true;
				for (uint32_t corner = 0; corner < 3 && good; corner++) {
					const uint32_t index = indices[prims.startIndex + t * 3 + corner];
					if (!(good = index < batch.numVertices))
						break;
					const char *vertex = vertices + size_t(index) * decl->vertStrideA;
					float p[3];
					std::memcpy(p, vertex + position->offset, 12);
					triangle.position[corner] = {p[0], p[1], p[2], 1.f};
					good = readUV(*uv, vertex, triangle.uv[corner]);
				}
				if (good)
					triangles.push_back(triangle);
			}
		}
	}
	return triangles;
}

}
