#include <set>
#include "EffectLightModel.h"
#include "DeferredRenderingObject.h"
#include "cdcMath/Math.h"
#include "cdcObjects/ObjectManager.h"
#include "cdcRender/CommonMaterial.h"
#include "cdcRender/CommonRenderDevice.h"
#include "cdcRender/RenderMesh.h"
#include "cdcWorld/cdcWorldTypes.h"
#include "cdcWorld/Object.h"

using namespace cdc;

void EffectLightModel::Request(uint32_t shape) {
	static std::set<uint32_t> requested;
	if (shape && requested.insert(shape).second)
		requestObjectNormal(shape);
}

bool EffectLightModel::Draw(const EffectLight& light, const Matrix& at, const LightColor *color) {
	Request(light.shape);
	const ObjectTracker *tracker = light.shape ? getByObjectListIndex(light.shape) : nullptr;
	const Object *object = tracker ? tracker->objBlob : nullptr;
	if (!light.material || !object || !object->numModels || !object->models[0] || !object->models[0]->renderMesh)
		return false;
	if (shape != object->models[0]->renderMesh) {
		shape = object->models[0]->renderMesh;
		model.reset(g_renderDevice->createRenderModelInstance(shape));
		state.reset(g_renderDevice->createMatrixState());
	}
	state->resize(1); // for this frame only
	auto *instance = static_cast<CommonRenderModelInstance*>(model.get());
	instance->baseMask = 0x2000; // deferred lighting
	instance->SetMaterial(~0u, light.material);
	Matrix matrix = at;
	hackCalcInstanceParams(const_cast<EffectLight*>(&light), &matrix, instance->accessInstanceData()->instanceParams, color);
	*reinterpret_cast<Matrix*>(static_cast<PCDX11MatrixState*>(state.get())->poseData->getMatrix(0)) = matrix;
	model->recordDrawables(state.get());
	return true;
}

void EffectLightModel::Release() {
	model.reset();
	state.reset();
	shape = nullptr;
}
