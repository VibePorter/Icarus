#pragma once
#include <cstdint>
#include "cdcMath/Math.h"

// Objects that can be used shine when the player looks at them from nearby

namespace dtp {

struct HighlightSettings { // part of GlobalLoading
	float nearDistance; // it has the full strength up to here
	float farDistance; // and none from here
	float nearAngle; // the same between the view and the way to the object, in degrees
	float farAngle;
	float minimum; // weaker ones are not drawn
};

}

// Between 0 and 1. The direction is that of the view
float HIGHLIGHT_Strength(const dtp::HighlightSettings& settings, cdc::VectorArg camera, cdc::VectorArg direction, cdc::VectorArg object, bool fromAnyAngle);
