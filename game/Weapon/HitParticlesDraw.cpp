#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include "HitParticles.h"
#include "cdcMath/MatrixInlines.h"
#include "cdcMath/VectorInlines.h"
#include "cdcRender/CommonMaterial.h"
#include "cdcRender/CommonRenderDevice.h"
#include "game/dtp/hiteffect.h"

using namespace cdc;
using dtp::ParticleKind;

namespace {

struct Axis { float x, y, z; };

Axis cross(const Axis& a, const Axis& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float length(const Axis& a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }

}

bool PARTICLES_Draw(const HitParticles& particles, const Matrix& view, const Vector& eyes, bool batchByMaterial) {
	bool complete = true;
	std::map<IMaterial*, std::vector<RenderVertexShadedDiffuse>> batches;
	const auto draw = [](IMaterial *material, RenderVertexShadedDiffuse *vertices, uint32_t quads) {
		MaterialInstanceParams params {};
		g_renderDevice->DrawPrimitiveShadedDiffuse(&identity4x4, material, vertices, quads,
			POLYFLAG_QUADLIST | POLYFLAG_DOUBLESIDED, 0.f, &params, 0x52CB);
	};
	const Axis screenRight {view.m[0][0], view.m[1][0], view.m[2][0]}, screenUp {view.m[0][1], view.m[1][1], view.m[2][1]};
	for (const HitParticles::Particle& particle : particles.All()) {
		const ParticleKind& kind = *particle.kind;
		if (!kind.material) {
			complete = false;
			continue;
		}
		const HitParticles::Look look = particle.Now();
		const Vector& at = particle.position;
		if (!(look.width > 0.f) || !(look.height > 0.f))
			continue;
		Axis right = screenRight, up = screenUp;
		if (kind.facing & ParticleKind::FollowsPath) { // the upper side is in front
			const Vector& v = particle.velocity;
			const Axis path {v.x, v.y, v.z}, side = cross(path, {eyes.x - at.x, eyes.y - at.y, eyes.z - at.z});
			const float a = length(path), b = length(side);
			if (!(a > 0.f) || !(b > 0.f))
				continue;
			up = {path.x / a, path.y / a, path.z / a};
			right = {side.x / b, side.y / b, side.z / b};
		} else {
			if (kind.facing & ParticleKind::Lies)
				right = {particle.right.x, particle.right.y, particle.right.z}, up = {particle.up.x, particle.up.y, particle.up.z};
			const float c = std::cos(particle.angle), s = std::sin(particle.angle);
			const Axis r = right, u = up;
			right = {r.x * c + u.x * s, r.y * c + u.y * s, r.z * c + u.z * s};
			up = {u.x * c - r.x * s, u.y * c - r.y * s, u.z * c - r.z * s};
		}
		const int columns = kind.columns ? kind.columns : 1, rows = kind.rows ? kind.rows : 1;
		const float tileU = float(particle.tile % columns), tileV = float(particle.tile / columns % rows);
		uint8_t color[4]; // blue comes first
		for (int i = 0; i < 4; i++)
			color[i] = uint8_t(std::lround(std::fmin(look.color[i == 3 ? 3 : 2 - i] * 128.f, 255.f)));
		const Axis normal = cross(right, up);
		constexpr float corners[4][2] {{-.5f, -.5f}, {.5f, -.5f}, {.5f, .5f}, {-.5f, .5f}};
		RenderVertexShadedDiffuse vertices[4] {};
		for (int i = 0; i < 4; i++) {
			const float x = corners[i][0] * look.width, y = corners[i][1] * look.height;
			auto& vertex = vertices[i];
			vertex.vX = at.x + right.x * x + up.x * y;
			vertex.vY = at.y + right.y * x + up.y * y;
			vertex.vZ = at.z + right.z * x + up.z * y;
			vertex.nNX = normal.x, vertex.nNY = normal.y, vertex.nNZ = normal.z;
			memcpy(&vertex.diffuse, color, 4);
			vertex.vU = (tileU + corners[i][0] + .5f) / columns;
			vertex.vV = (tileV + .5f - corners[i][1]) / rows;
		}
		if (batchByMaterial) {
			auto& batch = batches[kind.material];
			batch.insert(batch.end(), vertices, vertices + 4);
		} else {
			draw(kind.material, vertices, 1);
		}
	}
	// The DX11 renderer's shared quad index buffer addresses at most 1,000 quads.
	for (auto& [material, batch] : batches) {
		constexpr size_t maxVertices = 1000 * 4;
		for (size_t offset = 0; offset < batch.size(); offset += maxVertices)
			draw(material, batch.data() + offset, uint32_t(std::min(maxVertices, batch.size() - offset) / 4));
	}
	return complete;
}
