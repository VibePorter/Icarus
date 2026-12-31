#include <cmath>
#include "BulletMarks.h"
#include "cdcMath/MatrixInlines.h"
#include "cdcMath/VectorInlines.h"
#include "cdcRender/CommonRenderDevice.h"
#include "cdcRender/IMaterial.h"
#include "cdcRender/VertexDeclaration.h"
#include "game/dtp/objecttypes/globalloading.h"

using namespace cdc;

namespace {

struct Vertex {
	float position[3];
	uint8_t normal[4], tangent[4], binormal[4]; // the pictures have depth, so they need all three
	float uv[2];
};
static_assert(sizeof(Vertex) == 0x20);

VertexDecl *vertexDecl() {
	static VertexDecl *decl = [] {
		VertexElem elements[] {
			{VertexElem::kPosition, 0xffff, 2, 0},
			{VertexElem::kNormal, 0xffff, 4, 0},
			{VertexElem::kTangent, 0xffff, 4, 0},
			{VertexElem::kBinormal, 0xffff, 4, 0},
			{VertexElem::kTexcoord1, 0xffff, 1, 0},
		};
		return VertexDecl::Create(elements, 5, sizeof(Vertex));
	}();
	return decl;
}

// A direction in bytes, as in the models: -1 is 0, 1 is 255
void pack(const Vector& v, float length, uint8_t (&out)[4]) {
	const float parts[3] {v.x, v.y, v.z};
	for (int i = 0; i < 3; i++)
		out[i] = uint8_t(std::lround((parts[i] / length * .5f + .5f) * 255.f));
	out[3] = 255;
}

float length(float x, float y, float z) { return std::sqrt(x * x + y * y + z * z); }

}

bool MARKS_Draw(const BulletMarks& marks, const GlobalLoading& loading, const Vector& eyes) {
	bool complete = true;
	for (const BulletMarks::Mark& mark : marks.All()) {
		IMaterial *material = mark.picture < loading.numMarks ? loading.marks[mark.picture] : nullptr;
		if (!material) {
			complete = false;
			continue;
		}
		const Vector& c = mark.center, &n = mark.normal, &u = mark.across, &v = mark.along;
		const float x = eyes.x - c.x, y = eyes.y - c.y, z = eyes.z - c.z;
		if (x * n.x + y * n.y + z * n.z <= 0.f)
			continue; // from behind
		// In front of the wall, more so far away, where depths are less exact
		const float above = .2f + length(x, y, z) * .0005f;
		constexpr float corners[4][2] {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
		const float size = length(u.x, u.y, u.z);
		Vertex vertices[4] {};
		for (int i = 0; i < 4; i++) {
			const float a = corners[i][0], b = corners[i][1];
			Vertex& vertex = vertices[i];
			vertex.position[0] = c.x + u.x * a + v.x * b + n.x * above;
			vertex.position[1] = c.y + u.y * a + v.y * b + n.y * above;
			vertex.position[2] = c.z + u.z * a + v.z * b + n.z * above;
			pack(n, 1.f, vertex.normal);
			pack(u, size, vertex.tangent);
			pack(v, size, vertex.binormal);
			vertex.uv[0] = (a + 1.f) * .5f;
			vertex.uv[1] = (b + 1.f) * .5f;
		}
		MaterialInstanceParams params {};
		g_renderDevice->DrawIndexedPrimitive(&identity4x4, vertices, vertexDecl(), 0, nullptr, 1,
			POLYFLAG_QUADLIST | POLYFLAG_DOUBLESIDED, material, &params, 0.f, 0x52CB, nullptr);
	}
	return complete;
}
