#include <algorithm>
#include <cmath>
#include "SectionPlace.h"
#include "cdcWorld/InstanceMarkers.h"

using namespace cdc;
using Section = dtp::UberObjectProp::SectionProp;

static Matrix makePlace(const float position[3], const float rotation[3]) {
	float angles[] {rotation[0], rotation[1], rotation[2]};
	Matrix place;
	place.Build_XYZOrder(angles);
	std::copy(position, position + 3, place.m[3]);
	return place;
}

Matrix SECTION_Place(Vector3Arg position, const Euler& rotation) { return makePlace(position.vec128, rotation.vec128); }

Matrix SECTION_Inverse(const Matrix& place) {
	Matrix result = identity4x4;
	for (uint32_t i = 0; i < 3; i++) {
		for (uint32_t j = 0; j < 3; j++) {
			result.m[i][j] = place.m[j][i];
			result.m[3][i] -= place.m[3][j] * place.m[i][j];
		}
	}
	return result;
}

Euler SECTION_Angles(const Matrix& place) {
	auto& m = place.m;
	Euler angles {};
	angles.y = std::asin(std::clamp(m[2][0], -1.f, 1.f));
	if (std::fabs(m[2][0]) < 0.99999f) {
		angles.x = std::atan2(-m[2][1], m[2][2]);
		angles.z = std::atan2(-m[1][0], m[0][0]);
	} else { // x and z turn around the same axis
		angles.z = std::atan2(m[0][1], m[1][1]);
	}
	return angles;
}

bool SECTION_IsAttached(const Section& section, uint32_t index, uint32_t numSections) { // 0x7075C8
	return (section.isAttached & 0xFF) && section.attachedTo < numSections && section.attachedTo != index &&
		section.hostPointKind <= Section::AtSegment && section.ownPointKind <= Section::AtSegment;
}

static Matrix segmentAsBuilt(const dtp::Model& model, uint32_t segment) {
	Matrix result = identity4x4;
	for (uint32_t depth = 0; segment < model.oldNumSegments && depth < model.oldNumSegments; depth++) {
		auto& s = model.oldSegmentList[segment];
		if (s.parent == ~0u) // its pivot is not used, as in NonAnimatedRebuild
			break;
		for (uint32_t i = 0; i < 3; i++)
			result.m[3][i] += s.pivot.vec128[i];
		segment = s.parent;
	}
	return result;
}

static int32_t findPoint(dtp::Model *model, uint32_t kind, int32_t point, const HMarker *&marker) {
	int32_t segment = 0;
	if (kind == Section::AtSegment)
		segment = int16_t(point);
	else if (const uint32_t number = InstanceMarkers::Find(model, uint32_t(point)); number != InstanceMarkers::none)
		marker = InstanceMarkers().Get(&model, 1, 0, number, segment);
	if (!model || !model->oldSegmentList || segment < 0 || uint32_t(segment) >= model->oldNumSegments)
		segment = 0, marker = nullptr;
	return segment;
}

int32_t SECTION_PointSegment(dtp::Model *model, uint32_t kind, int32_t point) {
	const HMarker *marker = nullptr;
	return findPoint(model, kind, point, marker);
}

Matrix SECTION_Point(dtp::Model *model, uint32_t kind, int32_t point, const Matrix *pose) {
	const HMarker *marker = nullptr;
	const int32_t segment = findPoint(model, kind, point, marker);
	if (!model || !model->oldSegmentList || !model->oldNumSegments)
		return pose ? pose[0] : identity4x4;
	const Matrix base = pose ? pose[segment] : segmentAsBuilt(*model, uint32_t(segment));
	return marker ? base * makePlace(marker->position, marker->rotation) : base;
}

void SECTION_Shift(Matrix& place, uint32_t axis, float distance) {
	for (uint32_t i = 0; i < 3; i++)
		place.m[3][i] += place.m[axis][i] * distance;
}

void SECTION_Carry(const cdc::Matrix *section, uint32_t numSection, cdc::Matrix *object, uint32_t numObject) {
	if (!section || !object)
		return;
	// Retail copies all segments of the section, no matter how many the object has
	for (uint32_t i=0; i<numSection && i<numObject; i++)
		object[i] = section[i];
}
