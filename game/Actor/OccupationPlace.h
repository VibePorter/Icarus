#pragma once
#include "cdcMath/Math.h"
#include "cdcWorld/cdcWorldTypes.h"

// Where a person is at a chair, a railing or another anchor
struct OccupationPlace {
	cdc::Vector position;
	float yaw;
};

// From a marker on the anchor. People look along its y axis, not along -y as at a yaw of 0 (0x7A80AB)
OccupationPlace OCCUPATION_PlaceAt(cdc::Vector3Arg anchor, const cdc::Euler& rotation, const HMarker& marker);
