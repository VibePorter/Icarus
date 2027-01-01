#include <cmath>
#include <cstring>
#include <memory>
#include "MuzzleFlash.h"
#include "cdcMath/Math.h"
#include "cdcMath/MatrixInlines.h"
#include "cdcMath/VectorInlines.h"
#include "cdcObjects/ObjectManager.h"
#include "cdcRender/CommonMaterial.h"
#include "cdcRender/CommonRenderDevice.h"
#include "cdcRender/CommonRenderModelInstance.h"
#include "cdcRender/PCDX11MatrixState.h"
#include "cdcRender/RenderMesh.h"
#include "cdcResource/DTPTypes.h"
#include "cdcResource/ResolveSection.h"
#include "cdcWorld/cdcWorldTypes.h"
#include "cdcWorld/Object.h"
#include "game/DeferredRenderingObject.h"

using namespace cdc;

namespace {

// The end of the barrel, measured on the model: its foremost vertices, and the axis of the silencer
constexpr float muzzle[3] {0.f, -52.3f, 17.1f};
constexpr uint32_t lightData = 7631; // fx_pistol_muzzle_a_light_a.dlfxdata
constexpr const char *lightShape = "deferred_fast_omni_diffuse"; // the light has no shape of its own

// From fx_pistol_muzzle_a.datdfx (7663). It has a block of 0x244 bytes for each kind of particle, from 0x90 on:
// what is taken for the size at 0, the first color at 0x90, the last one is black, and the material at 0x21C.
// All pictures are 2 x 2 or a single one. TODO: read the file, there is no particle system.
struct Particle { uint32_t material; float size; uint8_t color[4]; int tiles; };
constexpr Particle particles[] {
	{7351, 18.96f, {0x80, 0x50, 0x28, 0x80}, 2}, // flames to the front
	{7659, 31.61f, {0x40, 0x28, 0x14, 0x20}, 2}, // fireball
	{7658, 63.21f, {0x80, 0x50, 0x28, 0x80}, 1}, // glow
};

uint32_t shapeObject = 0;
RenderMesh *shape = nullptr;
std::unique_ptr<RenderModelInstance> light;
std::unique_ptr<IMatrixState> lightState;

bool drawLight(const Matrix& at) {
	auto *data = getDtp<DeferredRenderingExtraData>(lightData);
	const ObjectTracker *tracker = shapeObject ? getByObjectListIndex(shapeObject) : nullptr;
	const Object *object = tracker ? tracker->objBlob : nullptr;
	if (!data || !data->material || !object || !object->numModels || !object->models[0] || !object->models[0]->renderMesh)
		return false;
	if (shape != object->models[0]->renderMesh) {
		shape = object->models[0]->renderMesh;
		light.reset(g_renderDevice->createRenderModelInstance(shape));
		lightState.reset(g_renderDevice->createMatrixState());
	}
	lightState->resize(1); // for this frame only
	auto *instance = static_cast<CommonRenderModelInstance*>(light.get());
	instance->baseMask = 0x2000; // deferred lighting
	instance->SetMaterial(~0u, data->material);
	Matrix matrix = at;
	hackCalcInstanceParams(data, &matrix, instance->accessInstanceData()->instanceParams);
	*reinterpret_cast<Matrix*>(static_cast<PCDX11MatrixState*>(lightState.get())->poseData->getMatrix(0)) = matrix;
	light->recordDrawables(lightState.get());
	return true;
}

// A square that faces the camera
bool drawParticle(const Particle& particle, const Matrix& at, const Matrix& view, float left, uint32_t number) {
	auto *material = static_cast<IMaterial*>(g_resolveSections[10]->GetBasePointer(particle.material));
	if (!material)
		return false;
	const float angle = float(number * 77 % 360) * 0.0174533f, c = std::cos(angle) * particle.size, s = std::sin(angle) * particle.size;
	const float part = 1.f / particle.tiles;
	const int tile = int(number % (particle.tiles * particle.tiles));
	const float u = tile % particle.tiles * part, v = tile / particle.tiles * part;
	uint8_t color[4];
	for (int i = 0; i < 4; i++)
		color[i] = uint8_t(particle.color[i == 3 ? 3 : 2 - i] * left);
	constexpr float corners[4][2] {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
	RenderVertexShadedDiffuse vertices[4] {};
	for (int i = 0; i < 4; i++) {
		const float x = corners[i][0] * c - corners[i][1] * s, y = corners[i][0] * s + corners[i][1] * c;
		auto& vertex = vertices[i];
		vertex.vX = at.m[3][0] + view.m[0][0] * x + view.m[0][1] * y;
		vertex.vY = at.m[3][1] + view.m[1][0] * x + view.m[1][1] * y;
		vertex.vZ = at.m[3][2] + view.m[2][0] * x + view.m[2][1] * y;
		vertex.nNX = view.m[0][2], vertex.nNY = view.m[1][2], vertex.nNZ = view.m[2][2];
		memcpy(&vertex.diffuse, color, 4);
		vertex.vU = u + (corners[i][0] + 1.f) * .5f * part;
		vertex.vV = v + (1.f - corners[i][1]) * .5f * part;
	}
	MaterialInstanceParams params {};
	g_renderDevice->DrawPrimitiveShadedDiffuse(&identity4x4, material, vertices, 1, POLYFLAG_QUADLIST | POLYFLAG_DOUBLESIDED, 0.f, &params, 0x52CB);
	return true;
}

}

void FLASH_Request() {
	if (!shapeObject && (shapeObject = objectIdByName(lightShape)))
		requestObjectNormal(shapeObject);
}

bool FLASH_Draw(const Matrix& pistol, const Matrix& view, float seconds, uint32_t number) {
	if (seconds < 0.f || seconds >= flashSeconds)
		return true;
	Matrix at = pistol;
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 3; j++)
			at.m[3][i] += pistol.m[j][i] * muzzle[j];
	bool complete = drawLight(at);
	for (const Particle& particle : particles)
		complete = drawParticle(particle, at, view, 1.f - seconds / flashSeconds, number) && complete;
	return complete;
}

void FLASH_Release() {
	light.reset();
	lightState.reset();
	shape = nullptr;
}
