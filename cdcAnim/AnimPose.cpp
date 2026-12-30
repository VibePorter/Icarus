#include <cstring>
#include "AnimPose.h"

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

}
