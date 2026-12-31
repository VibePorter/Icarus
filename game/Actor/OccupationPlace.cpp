#include <cmath>
#include "OccupationPlace.h"
#include "cdcMath/MatrixInlines.h"

using namespace cdc;

OccupationPlace OCCUPATION_PlaceAt(Vector3Arg anchor, const Euler& rotation, const HMarker& marker) {
	float angles[] {rotation.x, rotation.y, rotation.z}, markerAngles[] {marker.rotation[0], marker.rotation[1], marker.rotation[2]};
	Matrix world = identity4x4, local = identity4x4;
	world.Build_XYZOrder(angles);
	local.Build_XYZOrder(markerAngles);
	for (int i = 0; i < 3; i++) {
		world.m[3][i] = anchor.vec128[i];
		local.m[3][i] = marker.position[i];
	}
	const Matrix place = world * local;
	return {{place.m[3][0], place.m[3][1], place.m[3][2], 0.f}, std::atan2(place.m[1][0], -place.m[1][1])};
}
