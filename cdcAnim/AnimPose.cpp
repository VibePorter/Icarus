#include <cstring>
#include "AnimPose.h"
#include "cdcMath/VectorInlines.h"
#include "cdcWorld/cdcWorldTypes.h"

namespace cdc {

AnimPose::~AnimPose() {
	if (!buffer) return;
	delete[] buffer->segments;
	delete buffer;
}

void AnimPose::AllocSegs(uint32_t numSegments, Instance *instance, uint32_t) {
	// HACK
	if (!buffer)
		buffer = new AnimBuffer;

	if (buffer->segments && buffer->numSegments == numSegments) return;
	auto *segments = new AnimSegment[numSegments];
	delete[] buffer->segments;

	buffer->numSegments = numSegments;
	buffer->segments = segments;
}

void AnimPose::ClearSegValues(float scale) {
	// TODO
	memset(buffer->segments, 0, sizeof(AnimSegment) * buffer->numSegments);
	clearedByFragment = false;
}

void AnimPose::Mix(const AnimPose& a, float weightA, const AnimPose& b, float weightB) {
	if (!buffer)
		return;
	auto add = [this](const AnimPose& pose, float weight) {
		if (!pose.buffer || !weight)
			return;
		for (uint32_t i = 0; i < buffer->numSegments && i < pose.buffer->numSegments; i++) {
			buffer->segments[i].rot += pose.buffer->segments[i].rot * weight;
			buffer->segments[i].trans += pose.buffer->segments[i].trans * weight;
		}
	};
	if (!clearedByFragment)
		memset(buffer->segments, 0, sizeof(AnimSegment) * buffer->numSegments);
	add(a, weightA);
	add(b, weightB);
	clearedByFragment = true; // the next one adds
}

void AnimPose::KeepBindOffsets(const Segment *bind, uint32_t numSegments) {
	for (uint32_t i = 1; buffer && i < buffer->numSegments && i < numSegments; i++)
		if (buffer->segments[i].trans.IsZero3() && buffer->segments[i].rot.IsZero3())
			buffer->segments[i].trans = {bind[i].pivot};
}

void AnimPose::SetBind(const Segment *bind, uint32_t numSegments) {
	if (!buffer)
		return;
	memset(buffer->segments, 0, sizeof(AnimSegment) * buffer->numSegments);
	KeepBindOffsets(bind, numSegments);
	clearedByFragment = true;
}

}
