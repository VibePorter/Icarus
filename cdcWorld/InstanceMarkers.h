#pragma once
#include <vector>
#include "cdcWorld/cdcWorldTypes.h"

// The places on the segments of an instance. The models bring some, which are called hosted here,
// and scripts add others. Each has a number that is unique for its model.
//
// So far only positions for scripts use them. TODO: attach instances and effects to markers
class InstanceMarkers {
	struct Added {
		uint32_t model;
		HMarker marker;
	};
	std::vector<Added> added;

public:
	static constexpr uint32_t none = 0xFFFFFFFF;

	static uint32_t Find(dtp::Model *model, uint32_t id); // the number of a hosted marker, or none
	uint32_t Add(dtp::Model *model, uint32_t modelIndex, HMarker marker); // returns its number

	// `current` is searched first. If the marker is hosted `segment` is the one it belongs to.
	const HMarker *Get(dtp::Model **models, uint32_t numModels, uint32_t current, uint32_t number, int32_t& segment) const;
};
