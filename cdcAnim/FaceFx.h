#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "cdcMath/Math.h"

struct Segment;

namespace cdc {

struct AnimSegment;
struct BoneSet;
struct Object;

// Faces that speak. A person has an actor: its face bones, and for each shape of the mouth how far
// they move. The stream of a voice has the curves that say how much of each shape there is at a
// time. Both are archives of FaceFX, little endian on every platform, which are parsed here into
// data of our own. docs/ANIMATION.md describes the format.

struct FaceQuat { float w = 1.f, x = 0.f, y = 0.f, z = 0.f; };

struct FaceActor {
	struct Link {
		uint32_t node;
		float position[3], scale[3]; // to add
		FaceQuat rotation; // of the bone, if the node has a value of one
	};
	struct Bone {
		float position[3];
		FaceQuat rotation, inverse;
		float weight;
		std::vector<Link> links;
	};
	struct Node {
		std::string name;
		float min, max;
	};
	std::vector<Bone> bones;
	std::vector<Node> nodes;
	uint32_t firstSegment = 0; // of the object. The bones have the same order

	bool Parse(const void *data, size_t size); // false and empty if it is malformed
};

struct FaceAnimation {
	struct Key { float time, value, slopeIn, slopeOut; }; // seconds
	struct Curve {
		std::string node;
		std::vector<Key> keys;
		float Get(float time) const; // 0xA27630
	};
	std::vector<Curve> curves;
	float start = 0.f, end = 0.f; // of all keys. It often starts before the sound, at a negative time

	bool Parse(const void *data, size_t size); // the same. Only the first animation of a set is used
};

// Where the rotation is a vector, as in poses
struct FaceBonePose {
	Vector rotation, position;
};

// What the actor looks like with these values of its nodes. 0x466A80
void FaceActor_GetPose(const FaceActor& actor, const std::vector<float>& values, std::vector<FaceBonePose>& pose);
// Blends it over a pose. A bone is left as it is if the set has no weight for it. 0x4665A0
void FaceActor_Blend(const FaceActor& actor, const std::vector<FaceBonePose>& face, float weight, const BoneSet *bones,
	AnimSegment *segments, uint32_t numSegments);
// The bones that a voice moves where something else already moves the rest of the face, like a cinematic. 0x45ECA1
const BoneSet *FaceActor_Lips(const Object& object);
// Replaces the pose of these bones in finished matrices, and takes along what hangs on them. The matrices must not
// be scaled. `segments` are those of the model. 0x45EC30
void FaceActor_Replace(const FaceActor& actor, const std::vector<FaceBonePose>& face, const BoneSet *bones,
	const Segment *segments, uint32_t numSegments, Matrix *matrices);

// Tells how far a sound is
class FaceClock {
public:
	virtual ~FaceClock() = default;
	virtual bool GetTime(float& seconds) = 0; // false if that is not known
};

// Plays one animation at a time on the face of an instance
class FacePlayer {
	std::shared_ptr<const FaceAnimation> animation; // null if nothing plays
	std::shared_ptr<FaceClock> clock;
	std::vector<int32_t> curves; // of the animation, for each node. -1 without
	float position = 0.f;
public:
	const FaceActor& actor;
	uint32_t starts = 0; // how often something started

	explicit FacePlayer(const FaceActor& actor) : actor(actor) {}
	// False if the face already speaks. The clock may be null
	bool Start(std::shared_ptr<const FaceAnimation> animation, std::shared_ptr<FaceClock> clock);
	void Stop();
	void Update(float seconds);
	bool IsPlaying() const { return animation != nullptr; }
	float GetPosition() const { return position; }
	void GetValues(std::vector<float>& values) const; // of the nodes, 0xA2D8D0
};

}
