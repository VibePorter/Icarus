#pragma once
#include <cstdint>
#include <memory>
#include "cdcRender/CommonRenderModelInstance.h"
#include "cdcRender/PCDX11MatrixState.h"

namespace cdc { class RenderMesh; struct Matrix; }
struct EffectLight;
struct LightColor;

// Draws a light that has no instance in the level, such as the flash of a weapon or of an explosion
class EffectLightModel {
	cdc::RenderMesh *shape = nullptr;
	std::unique_ptr<cdc::RenderModelInstance> model;
	std::unique_ptr<cdc::IMatrixState> state;
public:
	static void Request(uint32_t shape); // loads an object from the list, which stays loaded
	// While a scene is recorded. False if a part is missing
	bool Draw(const EffectLight& light, const cdc::Matrix& at, const LightColor *color = nullptr);
	void Release(); // before the renderer goes away
};
