#pragma once
#include <cstdint>
#include <memory>
#include "cdc/dtp/lookat.h"
#include "cdcAnim/AnimGraphRun.h"
#include "cdcAnim/AnimPipelineNode.h"
#include "cdcAnim/AnimPose.h"

namespace cdc {

class AnimGraphFragmentNode;

// Turns towards a direction like a person: quickly at first, without going too far. 0x7663F0
class LookAtAngle {
	float integral = 0.f, previous = 0.f, still = 0.f;
public:
	float value = 0.f; // -1 to 1, between two animations
	float min = 0.f, max = 0.f; // for `value`

	float Step(const dtp::LookAtGains& gains, float error, float seconds); // of `value`, to subtract
	void Move(float step);
	void Reset() { integral = previous = 0.f; } // 0x822D70
	void Ease(float left, float seconds); // back to the limits, `left` is what remains after a second
};

struct LookAtAngles {
	LookAtAngle yaw, pitch;

	// `target` is relative to the bone, turned around so that it looks along +y. Null to look ahead again.
	void Update(const Vector *target, const dtp::LookAtGains& yawGains, const dtp::LookAtGains& pitchGains,
		float yawEase, float pitchEase, float seconds);
	// Of the nine animations: rows by pitch, columns by yaw, from -1 to 1. 0x766130
	void GetWeights(float (&weights)[9]) const;
};

// The weight of a bone in a set, 0x45D890. Null is the set of all bones.
float BoneSet_GetWeight(const BoneSet *set, int32_t bone);

// Adds the animations that turn a part of the body to a pose, so that a bone looks at a point.
class AnimAdditiveLookAtNode : public AnimPipelineNode {
public:
	struct Inputs { // numbers of variables of the graph
		uint32_t enabled = ~0u, target = ~0u, yawGains = ~0u, pitchGains = ~0u;
		const BoneSet *bones = nullptr; // null for all
	};
	struct Settings {
		float yawEase, pitchEase;
		uint16_t bone;
		AnimAnswer animations[9]; // the middle one is not used
	};
	AnimAdditiveLookAtNode(AnimGraphRun& run, IAnimGraphNode *pose, const Inputs& inputs, const Settings& settings);
	~AnimAdditiveLookAtNode() override;

	void Activate(Instance*, float) override;
	void GetSyncInfo(AnimSyncInfoData*, float *elapsedOut, float *durationOut) override;
	void Update(AnimUpdateData*) override;
	void PrePhysics(AnimContextData*) override;

	LookAtAngles angles;
private:
	AnimGraphRun& run;
	const Inputs inputs;
	const Settings settings;
	std::unique_ptr<AnimGraphFragmentNode> directions[9]; // null without
	AnimPose scratch;
	float seconds = 0.f; // since the angles changed
	uint32_t updated = 0;

	void Turn();
};

}
