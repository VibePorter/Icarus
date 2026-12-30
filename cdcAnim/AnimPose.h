#pragma once
#include "AnimFragment.h"

class Instance;
struct Segment;

namespace cdc {

class AnimPose {
public:
	AnimPose() = default;
	~AnimPose();
	AnimPose(const AnimPose&) = delete;
	AnimPose& operator=(const AnimPose&) = delete;

	// uint32_t dword0;
	// uint32_t dword4;
	AnimBuffer *buffer=nullptr; // 8
	// uint32_t dwordC;
	bool clearedByFragment; // 10

	void AllocSegs(uint32_t numSegments, Instance *instance, uint32_t);
	void ClearSegValues(float scale);
	// The weighted sum of two poses, added if there is one already. The result has as many segments
	// as this pose, and poses that are shorter count as zero.
	void Mix(const AnimPose& a, float weightA, const AnimPose& b, float weightB);
	// A bone that no animation mentions stays where the model has it, else it would end up at its
	// parent
	void KeepBindOffsets(const Segment *bind, uint32_t numSegments);
	void SetBind(const Segment *bind, uint32_t numSegments); // the pose of the model
};

}
