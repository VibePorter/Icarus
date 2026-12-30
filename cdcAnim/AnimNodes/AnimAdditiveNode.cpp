#include "AnimAdditiveNode.h"
#include "cdcAnim/AnimData.h"
#include "cdcAnim/AnimPose.h"
#include "cdcWorld/cdcWorldTypes.h"

namespace cdc {

void AnimAdditiveNode::PrePhysics(AnimContextData *data) {
	if (!GetInput(0) || !data->pose || !data->pose->buffer)
		return;
	GetInput(0)->PrePhysics(data);
	data->pose->KeepBindOffsets(data->model->GetSegmentList(), data->model->oldNumSegments);
	data->pose->clearedByFragment = true; // the next one adds
	if (GetInput(1))
		GetInput(1)->PrePhysics(data);
}

}
