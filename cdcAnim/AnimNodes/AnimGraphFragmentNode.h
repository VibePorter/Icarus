#pragma once
#include "AnimAdditiveNode.h"
#include "AnimFragmentNode.h"
#include "cdcAnim/AnimGraphRun.h"
#include "cdcAnim/AnimPose.h"

namespace dtp { struct FragmentNode; }

namespace cdc {

// An animation in a graph that is running. Retail has it at 0xA8E744, and the dynamic one, whose
// animation the game chooses, at 0xAB21DC. Animations may be freed at any time, then the pose
// becomes that of the model.
class AnimGraphFragmentNode : public AnimFragmentNode {
	AnimGraphRun& run;
	const dtp::FragmentNode *const settings = nullptr; // null if it always plays `answer`
	const dtp::AnimGraphRootRef *const ref = nullptr;
	const bool dynamic = false;
	const float speed;
	AnimAnswer answer;
	int32_t handle = -1; // of the animation tracker
	uint32_t id = 0;
	bool holds = false; // `held` instead of an animation
	bool ended = false;
	uint32_t updated = 0;
	AnimPose held;

	void Choose();
	void Load();
	bool IsLoaded(); // forgets an animation that was freed
	float Duration() const { return float(fragment->mKeyCount) * float(fragment->mTimePerKey); }
	bool IsStill() const { return fragment->mKeyCount == 1; }
public:
	AnimGraphFragmentNode(AnimGraphRun& run, const dtp::FragmentNode& settings, const dtp::AnimGraphRootRef& ref, bool dynamic);
	AnimGraphFragmentNode(AnimGraphRun& run, const AnimAnswer& answer, float speed); // repeats it, unless the answer says otherwise
	~AnimGraphFragmentNode() override;

	void Activate(Instance*, float) override;
	float GetNextSyncPoint(AnimSyncInfoData*) override;
	void GetSyncInfo(AnimSyncInfoData*, float *elapsedOut, float *durationOut) override;
	void Update(AnimUpdateData*) override;
	void PrePhysics(AnimContextData*) override;
	bool HasPose() override;
	bool HasAnimation() { return IsLoaded(); }
	bool HasEnded() const { return ended || (fragment && IsStill()); }
	bool IsMovement() { return IsLoaded() && fragment->mHasSubtractedFrame; } // it belongs on a pose
};

// The idle animation of a character on the pose that it belongs to
class AnimStandingNode : public AnimAdditiveNode {
	AnimGraphFragmentNode *const pose, *const movement;
public:
	AnimStandingNode(AnimComponentV2 *ac, AnimGraphFragmentNode *pose, AnimGraphFragmentNode *movement);
	void PrePhysics(AnimContextData*) override;
	bool HasPose() override;
};

}
