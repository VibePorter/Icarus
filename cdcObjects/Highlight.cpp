#include <algorithm>
#include <cmath>
#include "cdcObjects/Highlight.h"

static float fade(float value, float near_, float far_) {
	const float strength = 1.f - (value - near_) / (far_ - near_);
	return strength > 1.f ? 1.f : strength < 0.f ? 0.f : strength;
}

float HIGHLIGHT_Strength(const dtp::HighlightSettings& settings, cdc::VectorArg camera, cdc::VectorArg direction, cdc::VectorArg object, bool fromAnyAngle) { // 0x7161B0
	const float x = object.x - camera.x, y = object.y - camera.y, z = object.z - camera.z;
	const float distance = std::sqrt(x*x + y*y + z*z);
	const float strength = fade(distance, settings.nearDistance, settings.farDistance);
	const float length = std::sqrt(direction.x*direction.x + direction.y*direction.y + direction.z*direction.z);
	if (fromAnyAngle || !(distance > 0.f) || !(length > 0.f) || !std::isfinite(distance) || !std::isfinite(length))
		return strength;
	const float cosine = (x*direction.x + y*direction.y + z*direction.z) / distance / length;
	constexpr float degree = 0.017453292519943295f;
	return strength * fade(std::acos(std::clamp(cosine, -1.f, 1.f)), settings.nearAngle * degree, settings.farAngle * degree);
}
