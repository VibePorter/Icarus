#pragma once
#include <vector>
#include "cdcAnim/AnimPipelineNode.h"
#include "cdcAnim/FaceFx.h"

namespace cdc {

class AnimGraphRun;

// Puts what the face of the instance speaks over a pose. 0x46E1E0
class AnimFaceFxNode : public AnimPipelineNode {
public:
	struct Settings {
		float fade; // how long, in frames of 1/30 second. All that were seen are 10
		float weight = 1.f; // unless there is a variable
		uint32_t weightVariable = ~0u; // of the graph
		const BoneSet *bones = nullptr; // null for all
	};
	AnimFaceFxNode(AnimGraphRun& run, IAnimGraphNode *pose, const Settings& settings);

	void GetSyncInfo(AnimSyncInfoData*, float *elapsedOut, float *durationOut) override;
	void Update(AnimUpdateData*) override;
	void PrePhysics(AnimContextData*) override;
private:
	AnimGraphRun& run;
	const Settings settings;
	std::vector<float> values;
	std::vector<FaceBonePose> last; // stays while the face fades out
	float fade = 0.f; // 0 to 1
	uint32_t updated = 0;
};

}
