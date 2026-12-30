#include <algorithm>
#include "InstanceMarkers.h"

template<class Found>
static const HMarker *findHosted(dtp::Model *model, int32_t& segment, Found found) { // see 0x48E440
	if (!model || !model->oldSegmentList)
		return nullptr;
	for (uint32_t i = 0; i < model->oldNumSegments; i++) {
		const Segment& s = model->oldSegmentList[i];
		if (!s.hInfo || (s.flags & 8) || !s.hInfo->markers)
			continue;
		for (uint32_t j = 0; j < s.hInfo->numMarkers; j++)
			if (found(s.hInfo->markers[j])) {
				segment = int32_t(i);
				return &s.hInfo->markers[j];
			}
	}
	return nullptr;
}

uint32_t InstanceMarkers::Find(dtp::Model *model, uint32_t id) { // 0x48E740
	int32_t segment;
	const HMarker *marker = findHosted(model, segment, [id](const HMarker& m) { return m.id == id; });
	return marker ? marker->number : none;
}

uint32_t InstanceMarkers::Add(dtp::Model *model, uint32_t modelIndex, HMarker marker) { // 0x489290
	uint32_t last = 0;
	for (auto& a : added)
		if (a.model == modelIndex)
			last = a.marker.number;
	if (!last) {
		int32_t segment;
		findHosted(model, segment, [&](const HMarker& m) { last = std::max<uint32_t>(last, m.number); return false; });
	}
	marker.number = uint16_t(last + 1);
	marker.id = 0xFFFF;
	added.push_back({modelIndex, marker});
	return marker.number;
}

const HMarker *InstanceMarkers::Get(dtp::Model **models, uint32_t numModels, uint32_t current, uint32_t number, int32_t& segment) const {
	for (uint32_t i = 0; i < numModels; i++) { // 0x4899D0
		const uint32_t model = i == 0 ? current : i == current ? 0 : i;
		if (model >= numModels)
			continue;
		const bool placed = number >= 200 && number < 300; // these count the added markers without a segment
		if (!placed)
			if (const HMarker *marker = findHosted(models[model], segment, [number](const HMarker& m) { return m.number == number; }))
				return marker;
		uint32_t left = number - 200;
		for (auto& a : added) {
			if (a.model != model)
				continue;
			if (placed ? a.marker.segment == -1 && left-- == 0 : a.marker.number == number) {
				segment = a.marker.segment;
				return &a.marker;
			}
		}
	}
	return nullptr;
}
