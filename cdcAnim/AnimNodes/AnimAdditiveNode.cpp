#include "AnimAdditiveNode.h"
#include "cdcAnim/AnimData.h"
#include "cdcAnim/AnimPose.h"
#include "cdcMath/VectorInlines.h"
#include "cdcWorld/cdcWorldTypes.h"

namespace cdc {

void AnimAdditiveNode::PrePhysics(AnimContextData *data) {
	if (!GetInput(0) || !data->pose || !data->pose->buffer)
		return;
	GetInput(0)->PrePhysics(data);
	AnimBuffer *buffer = data->pose->buffer;
	const Segment *bind = data->model->GetSegmentList();
	for (uint32_t i = 1; i < buffer->numSegments && i < data->model->oldNumSegments; i++)
		if (buffer->segments[i].trans.IsZero3() && buffer->segments[i].rot.IsZero3())
			buffer->segments[i].trans = {bind[i].pivot};
	data->pose->clearedByFragment = true; // the next one adds
	if (GetInput(1))
		GetInput(1)->PrePhysics(data);
}

}
