#include "PoseMatrices.h"
#include "cdcAnim/AnimFragment.h"
#include "cdcMath/MathUtil.h"
#include "cdcWorld/cdcWorldTypes.h"

namespace cdc {

bool ANIM_PoseMatrices(const Segment *segments, uint32_t numSegments, const AnimBuffer& pose, const Matrix& root, Matrix *out) {
	if (!segments || !pose.segments || pose.numSegments < numSegments)
		return false;
	for (uint32_t i = 0; i < numSegments; i++)
		if (const auto parent = int32_t(segments[i].parent); parent < -1 || parent >= int32_t(i) || (parent == -1 && i))
			return false;
	for (uint32_t i = 0; i < numSegments; i++) {
		const AnimSegment& bone = pose.segments[i];
		const Quat rotation {bone.rot};
		Matrix local;
		MathUtil::QuatLogToMatrix(&local, &rotation);
		local.m[3][0] = bone.trans.x;
		local.m[3][1] = bone.trans.y;
		local.m[3][2] = bone.trans.z;
		out[i] = (i ? out[segments[i].parent] : root) * local;
	}
	return true;
}

}
