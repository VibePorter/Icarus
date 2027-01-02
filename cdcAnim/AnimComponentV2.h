#pragma once
#include <functional>
#include <map>
#include <memory>
#include "RagdollPoseHistory.h"
#include "cdc/dtp/lookat.h"
#include "cdcAnim/AnimGraphRun.h"
#include "cdcAnim/AnimPose.h"

namespace dtp { struct Model; }

class Instance;

namespace cdc {

class AnimFragmentNode;
class AnimGraphGame;
class AnimPoseNode;
class Ragdoll;
class FaceClock;
class FacePlayer;
struct FaceAnimation;
class IAnimGraphNode;
struct BoneSet;
struct Matrix;

// What a person looks at. The parts of the body are numbered like in retail
struct AnimLook {
	bool parts[3] {}; // which ones do
	Vector target {};
	dtp::LookAtGains gains[3] {};

	// By a rule for a point. The first gains are the default, `tunings` replace them. 0x672BD0, 0x673080
	static AnimLook Make(const dtp::LookAtRule& rule, VectorArg target, const dtp::LookAtGains (&gains)[3],
		const dtp::LookAtTuning *tunings, uint32_t numTunings);
};

class AnimComponentV2 {
	static BoneSet s_allBones;
	AnimGraphGame *game = nullptr; // runs the graph of the object, null without
	// What is played as long as the graph gives no animation, and for objects without a graph
	IAnimGraphNode *fixed = nullptr;
	AnimFragmentNode *fixedFragment = nullptr; // null if that is a sum
	float fixedSpeed = 1.f;
	std::unique_ptr<FacePlayer> face; // null until it speaks
	std::unique_ptr<Ragdoll> fall; // null while it stands
	RagdollPoseHistory animatedHistory; // owned poses, captured before ragdoll output
	std::map<uint32_t, std::function<float()>> followed; // variables by number
	void Select();
public:
	IAnimGraphNode *graphOutput = nullptr; // 0, null as long as there is no animation
	AnimPoseNode *poseNode = nullptr; // 4
	dtp::Model *model = nullptr; // 20
	Instance *instance; // 24
	Matrix *matrices = nullptr; // 2C, assigned by G2Instance_RebuildTransforms
	float mTimeScale = 1.0f; // 4C
	// Of something that is attached: the segment that has the point it is held by, -1 if it is free.
	// Animations move all the rest around that point, so none of them moves the point itself. 0x60D5C0
	int32_t heldSegment = -1;
	IAnimGraphNode *firstNode = nullptr; // 54

	AnimComponentV2(Instance *instance);
	~AnimComponentV2();
	void Init(dtp::Model *model);
	void Update(float fFrameTime);
	AnimPoseNode *CreatePoseNode();
	void BuildTransforms();
	void PrePhysics();
	// Sends a trigger to the animation graph. Whether that took a transition, 0x45DED0
	bool TriggerStateTransition(int16_t trigger);
	// A variable of the graph that has the value of something else from now on. Null ends it, and it is zero again
	void FollowVariable(uint32_t variable, std::function<float()> value);
	void SetLook(const AnimLook& look); // for the graph, from now on. Nothing by default
	// Moves the face like the voice. False if there is no face, or if it already speaks (0x5E8540)
	bool Speak(std::shared_ptr<const FaceAnimation> animation, std::shared_ptr<FaceClock> clock);
	void StopSpeaking();
	const FacePlayer *GetFace() const { return face.get(); }
	bool HasGraph() const { return game != nullptr; }
	// Of a section of an uber object: what its graph plays from the next state on. `loop` is 0 or 1,
	// or -1 for what the graph says. Number 0xFFFF is none. Without a graph it starts at once.
	void SetSectionAnimation(uint16_t animation, int8_t loop);
	// Of people. Whether their graph shows how they stand or walk, and not something else like sitting
	bool ShowsMovement() const;
	void SetPlace(AnimGraphHost::Place place); // of people, for their occupation
	void SetOccupation(std::shared_ptr<const Occupation> occupation); // of people, null for none
	float ChooseWalk(bool runs = false); // an animation for it. Its speed in units per second, 0 without one
	void Walk(bool walks);
	// Of people: hide behind low cover with the animations of a weapon, 0 to stand up again
	bool CanCrouch(uint32_t weaponObject) const; // whether they are loaded
	void Crouch(uint32_t weaponObject);
	float Crouched() const; // 0 for upright, 1 for down
	// Starts a simulated fall from the current pose and stops the animation graph.
	void Fall(float x, float y, bool knockedOut = false);
	bool HasFallen() const { return fall != nullptr; }
	Ragdoll *GetFall() const { return fall.get(); }
	void PlayWithoutGraph(uint16_t animation); // for the inspector, repeats it from now on
	void BuildSegTransformForRoot(Matrix&, Matrix&);
	void BuildSegTransforms();
	void HoldSegment(const Matrix& placed);
};

}
