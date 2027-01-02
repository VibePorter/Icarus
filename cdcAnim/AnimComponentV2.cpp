#include "AnimComponentV2.h"
#include "cdcAnim/AnimData.h"
#include "cdcAnim/AnimFragment.h"
#include "cdcAnim/AnimGraph.h"
#include "cdcAnim/AnimGraphGame.h"
#include "cdc/dtp/animation.h"
#include "cdc/dtp/npcmovement.h"
#include "cdcAnim/AnimNodes/AnimAdditiveNode.h"
#include "cdcAnim/AnimNodes/AnimCrouchNode.h"
#include "cdcAnim/AnimNodes/AnimFragmentNode.h"
#include "cdcAnim/AnimPoseNode.h"
#include "cdcAnim/AnimStateGraph.h"
#include "cdcAnim/AnimTransition.h"
#include "cdcAnim/Ragdoll.h"
#include "cdcAnim/FaceFx.h"
#include "cdcAnim/IAnimGraphNode.h" // for cdc::AnimContextData
#include "cdcKit/Animation/anitracker.h"
#include "cdcMath/MathUtil.h"
#include "cdcMath/VectorInlines.h"
#include "cdcResource/CharacterData.h"
#include "cdcWorld/cdcWorldTypes.h" // for dtp::Model*
#include "cdcWorld/Instance.h"
#include "cdcWorld/Object.h"
#include <cstdlib>
#include <vector>
#include "game/script/game/AnimConditions.h"
#include "game/Actor/Occupations.h"

namespace cdc {

BoneSet AnimComponentV2::s_allBones {1.0, 0, 249};

AnimComponentV2::AnimComponentV2(Instance *instance) :
	instance(instance)
{
	// TODO
}

AnimComponentV2::~AnimComponentV2() {
	delete game;
	while (firstNode) {
		auto *node = firstNode;
		firstNode = node->nextNode;
		delete node;
	}
}

void AnimComponentV2::Init(dtp::Model *model) {
	// TODO
	this->model = model;
	animatedHistory.Clear();

	if (true) { // HACK
		Object *object = instance->object;
		AnimFragment *fragment = nullptr;
		// What to play where the graph gives nothing. For characters it is what their graph starts
		// with, as far as that is known. Other objects repeat their first animation.
		const dtp::AnimEntry *entry = object->numAnims > 0 ? object->animations : nullptr;
		const dtp::AnimEntry *pose = nullptr; // that `entry` moves, if it only holds movement
		// TODO: the graph of the player (family 3) needs its movement and weapons
		if (object->dtpData && object->dtpData->hasAnimGraph && instance->objectFamilyId != 3) {
			game = new AnimGraphGame(*this, *object->dtpData, instance->objectFamilyId);
			if (!game->run.root)
				delete game, game = nullptr;
		}
		if (instance->objectFamilyId == 0x53 && object->dtpData) {
			const dtp::NpcMovement *movement = AnimGraph_Movement(*object->dtpData);
			const AnimGraphChoice standing = movement ? MovementStanding(*movement, actorAiState) : AnimGraphChoice {};
			if (game)
				game->standing = standing, game->occupation = OCCUPATION_Of(*instance, game->place);
			const AnimGraphChoice choice = AnimGraph_Choose(*object->dtpData, &AnimConditionOfActor, standing);
			const dtp::AnimLibrary *library = AnimGraph_Library(*object->dtpData);
			auto find = [&](int32_t number, uint32_t list) -> const dtp::AnimEntry* {
				const uint32_t count = list ? library ? library->count : 0 : object->numAnims;
				if (number < 0 || uint32_t(number) >= count)
					return nullptr;
				return (list ? library->animations : object->animations) + number;
			};
			if (const dtp::AnimEntry *chosen = find(choice.animation, choice.list)) {
				entry = chosen;
				fixedSpeed = choice.speed;
				pose = find(choice.pose, choice.poseList);
			}
		}
		auto load = [](const dtp::AnimEntry *from) -> AnimFragment* {
			const int32_t i = from ? ANITRACKER_FindAnimation(from->animID) : -1;
			return i != -1 ? (AnimFragment*)aniTracker[i].animationData : nullptr;
		};
		fragment = load(entry);
		AnimFragment *under = load(pose);
		if (under && fragment && !fragment->mHasSubtractedFrame)
			under = nullptr; // a complete animation
		if (!fragment)
			fragment = under, under = nullptr;

		if (fragment) {
			fixed = fixedFragment = new AnimFragmentNode(this, fragment);
			if (under) {
				auto *sum = new AnimAdditiveNode(this);
				sum->SetInput(0, new AnimFragmentNode(this, under));
				sum->SetInput(1, fixed);
				fixed = sum;
				fixedFragment = nullptr;
			}
		}
		poseNode = CreatePoseNode();
		graphOutput = fixed;
		poseNode->SetInput(0, graphOutput);
	}
}

void AnimComponentV2::Update(float fFrameTime) {
	if (fFrameTime < 0.0f)
		fFrameTime = 1/30.f  * 30; // TODO
	if (fall)
		return fall->Update(fFrameTime / 30.f);
	if (instance->objectFamilyId == 0x53)
		animatedHistory.Advance(fFrameTime / 30.f);
	if (face && fFrameTime > 0.f)
		face->Update(fFrameTime / 30.f);
	for (auto& [variable, value] : followed)
		game->run.SetVariable(variable, value());
	if (game)
		game->run.Update(fFrameTime, mTimeScale);
	Select();
	if (graphOutput && graphOutput == fixed) {
		AnimUpdateData data {
			.instance = instance,
			.dt = mTimeScale * fixedSpeed * (100.0f * fFrameTime),
			.ptr8 = nullptr,
			.floatC = 0.0f,
			.weight = 1.0f,
			.updateFlags = 0x10
		};
		graphOutput->Update(&data);
	}
}

void AnimComponentV2::Select() {
	graphOutput = fixed;
	if (game && game->run.HasPose())
		graphOutput = game->run.root;
	else if (game && instance->objectFamilyId == 2) // a section without an animation, 0x4EEE40
		graphOutput = nullptr; // it keeps the pose of its model
	poseNode->SetInput(0, graphOutput);
}

AnimPoseNode *AnimComponentV2::CreatePoseNode() {
	return new AnimPoseNode(this, true);
}

void AnimComponentV2::BuildTransforms() {
	if (!poseNode)
		return;
	if (game)
		game->run.Start();
	Select();
	if (!graphOutput) // no animation is loaded
		return;

	poseNode->pose.AllocSegs(model->oldNumSegments, instance, 1);
	poseNode->pose.ClearSegValues(1.0);
	PrePhysics();
	if (instance->objectFamilyId == 0x53)
		poseNode->pose.KeepBindOffsets(model->GetSegmentList(), model->oldNumSegments); // objects are not checked
	// TODO
	BuildSegTransforms();
}

void AnimComponentV2::PrePhysics() {
	if (graphOutput) { // TODO
		AnimContextData data;
		data.instance = instance;
		data.model = model;
		data.boneSet = &s_allBones;
		data.weight = 1.0f;
		poseNode->PrePhysics(&data);
	}
}

bool AnimComponentV2::TriggerStateTransition(int16_t trigger) {
	return game && game->run.Trigger(trigger);
}

AnimLook AnimLook::Make(const dtp::LookAtRule& rule, VectorArg target, const dtp::LookAtGains (&gains)[3],
	const dtp::LookAtTuning *tunings, uint32_t numTunings)
{
	AnimLook look;
	look.parts[0] = rule.part0 == dtp::LookAtRule::Use;
	look.parts[1] = rule.part1 == dtp::LookAtRule::Use;
	look.parts[2] = rule.part2 == dtp::LookAtRule::Use;
	look.target = target;
	for (uint32_t i = 0; i < 3; i++)
		look.gains[i] = gains[i];
	for (uint32_t i = 0; i < numTunings; i++) {
		if (tunings[i].id != rule.tuning)
			continue;
		// Which part has which gains is mixed up in retail as well
		if (look.parts[0])
			look.gains[1] = tunings[i].gains[1];
		if (look.parts[1])
			look.gains[2] = tunings[i].gains[2];
		break;
	}
	return look;
}

void AnimComponentV2::FollowVariable(uint32_t variable, std::function<float()> value) { // 0x45DD60, 0x45DCD0
	if (!game || variable >= AnimGraphRun::numVariables)
		return;
	game->run.SetVariable(variable, value ? value() : 0.f);
	if (value)
		followed[variable] = std::move(value);
	else
		followed.erase(variable);
}

void AnimComponentV2::SetLook(const AnimLook& look) {
	if (!game)
		return;
	AnimGraphRun& run = game->run;
	run.SetVariable(0x25, look.parts[0]);
	run.SetVariable(0x26, look.parts[1]);
	run.SetVariable(0x24, look.parts[2]);
	if (!look.parts[0] && !look.parts[1] && !look.parts[2])
		return;
	for (uint32_t variable : {0x27, 0x28, 0x29})
		run.SetVector(variable, look.target);
	constexpr uint32_t first[3] {0x2C, 0x2E, 0x2A}; // for yaw, and the next one for pitch
	for (uint32_t i = 0; i < 3; i++) {
		const Vector gains {look.gains[i].p, look.gains[i].i, look.gains[i].d, 0.f};
		run.SetVector(first[i], gains);
		run.SetVector(first[i] + 1, gains);
	}
}

bool AnimComponentV2::Speak(std::shared_ptr<const FaceAnimation> animation, std::shared_ptr<FaceClock> clock) {
	const Object *object = instance ? instance->object : nullptr;
	if (!object || !object->character || object->character->face.bones.empty())
		return false;
	if (!face)
		face = std::make_unique<FacePlayer>(object->character->face);
	return face->Start(std::move(animation), std::move(clock));
}

void AnimComponentV2::StopSpeaking() {
	if (face)
		face->Stop();
}

void AnimComponentV2::SetPlace(AnimGraphHost::Place place) {
	if (game)
		game->place = place;
}

void AnimComponentV2::SetOccupation(std::shared_ptr<const Occupation> occupation) {
	if (game)
		game->occupation = std::move(occupation);
}

bool AnimComponentV2::ShowsMovement() const {
	return game && game->run.movementStep == game->run.step;
}

float AnimComponentV2::ChooseWalk(bool runs) {
	const Object *object = instance->object;
	const dtp::NpcMovement *movement = game && object && object->dtpData ? AnimGraph_Movement(*object->dtpData) : nullptr;
	if (!movement)
		return 0.f;
	const AnimGraphChoice choice = MovementWalking(*movement, actorAiState, AnimGraphRun::Random(), runs);
	const dtp::AnimEntry *entry = game->run.Entry({choice.animation, choice.list});
	const int32_t i = entry && entry->animID ? ANITRACKER_FindAnimation(entry->animID) : -1;
	const float speed = i != -1 && aniTracker[i].animationData ? AnimFragment_Speed(*aniTracker[i].animationData, model) : 0.f;
	if (speed > 0.f)
		game->walk = {choice.animation, choice.list, 1};
	return speed;
}

void AnimComponentV2::Walk(bool walks) {
	if (game)
		game->walks = walks;
}

bool AnimComponentV2::CanCrouch(uint32_t weaponObject) const {
	const dtp::AnimEntry *entry = game && weaponObject ? game->run.Entry({AnimCrouchNode::hideAnimation, 1, 1, weaponObject}) : nullptr;
	const int32_t i = entry && entry->animID ? ANITRACKER_FindAnimation(entry->animID) : -1;
	return i != -1 && aniTracker[i].animationData;
}

void AnimComponentV2::Crouch(uint32_t weaponObject) {
	if (game)
		game->crouchWeapon = weaponObject;
}

float AnimComponentV2::Crouched() const { return game ? game->run.crouched : 0.f; }

void AnimComponentV2::Fall(float x, float y, bool knockedOut) {
	if (!fall) {
		const CharacterData *character = instance && instance->object ? instance->object->character : nullptr;
		const RagdollVariant *rig = character ? character->ragdoll.DefaultVariant(knockedOut, Ragdoll::ActiveCount() + 1) : nullptr;
		const uint32_t variant = rig ? uint32_t(rig - character->ragdoll.variants.data()) : 0;
		fall = std::make_unique<Ragdoll>(x, y, rig, variant);
		fall->SetAnimatedHistory(animatedHistory);
		fall->SetGround([id = uint32_t(instance->introUniqueID)](VectorArg min, VectorArg max, CollisionBodyGeometry& out) {
			CollisionQuery query;
			query.purpose = CollisionQuery::MOVEMENT;
			query.ignored = &id;
			query.numIgnored = 1;
			COLLISION_BodyGeometry(min, max, query, out);
			std::erase_if(out.shapes, [](const auto& shape) { return shape.instance && shape.segment == CollisionHit::noSegment; }); // people
		});
		animatedHistory.Clear();
	}
}

void AnimComponentV2::SetSectionAnimation(uint16_t animation, int8_t loop) {
	if (game)
		game->section = {animation == 0xFFFF ? -1 : int32_t(animation), 0, loop};
	else if (fixedFragment && animation < instance->object->numAnims)
		fixedFragment->SetAnimData(animation, loop != 0);
}

void AnimComponentV2::PlayWithoutGraph(uint16_t animation) {
	delete game;
	game = nullptr;
	SetSectionAnimation(animation, 1);
}

bool ANIM_TriggerTransition(Instance *instance, int32_t trigger) {
	return instance && instance->animComponentV2 && instance->animComponentV2->TriggerStateTransition(int16_t(trigger));
}

void AnimComponentV2::BuildSegTransformForRoot(Matrix& a, Matrix& b) {
	AnimBuffer *buffer = poseNode->pose.buffer;
	AnimSegment *segments = buffer ? buffer->segments : nullptr;
	if (!segments || segments[0].trans.IsZero3() && segments[0].rot.IsZero3()) {
		a = b;

	} else {
		Quat rot { segments[0].rot };
		MathUtil::QuatLogToMatrix(&a, &rot);
		a.m[3][0] = segments[0].trans.x;
		a.m[3][1] = segments[0].trans.y;
		a.m[3][2] = segments[0].trans.z;
		a = b * a;
		b = a;
	}
	//
}

void AnimComponentV2::BuildSegTransforms() {
	Segment *modelSegments = model->GetSegmentList();
	int32_t parent0 = int32_t(modelSegments[0].parent); // index -1 is valid
	// The offset of the root moves everything that hangs on it, but only for this pose: retail makes
	// this matrix anew from the place of the instance each time (0x60DCBB). A character stands where
	// it was placed: its offset is part of the pose and no more.
	const Matrix placed = matrices[parent0];
	Matrix ignored = placed;
	BuildSegTransformForRoot(matrices[0], instance->objectFamilyId == 0x53 ? ignored : matrices[parent0]);

	AnimBuffer *buffer = poseNode->pose.buffer;
	AnimSegment *animSegments = buffer ? buffer->segments : nullptr;
	uint32_t numSegments = model->oldNumSegments;
	uint32_t numSegments2 = model->GetNumSegments();
	for (int i=1; i<numSegments; i++) {
		MathUtil::QuatLogToMatrix(&matrices[i], (Quat const*)&animSegments[i].rot);
		matrices[i].m[3][0] = animSegments[i].trans.x;
		matrices[i].m[3][1] = animSegments[i].trans.y;
		matrices[i].m[3][2] = animSegments[i].trans.z;
		matrices[i] = matrices[modelSegments[i].parent] * matrices[i];
	}
	if (!fall && instance->objectFamilyId == 0x53)
		animatedHistory.Record(std::span<const Matrix>(matrices,numSegments));
	if (fall) {
		const float *feet = matrices[parent0].m[3];
		if (fall->NeedsParents()) {
			std::vector<uint32_t> parents(numSegments);
			std::vector<RagdollVector> pivots(numSegments);
			for (uint32_t i = 0; i < numSegments; ++i) {
				parents[i] = modelSegments[i].parent;
				pivots[i] = {modelSegments[i].pivot.x, modelSegments[i].pivot.y, modelSegments[i].pivot.z};
			}
			fall->Apply(matrices, parents.data(), numSegments, {feet[0], feet[1], feet[2], 0.f}, pivots.data());
		} else {
			fall->Apply(matrices, nullptr, numSegments, {feet[0], feet[1], feet[2], 0.f});
		}
		static std::FILE *trace = []() -> std::FILE* {
			const char *path = std::getenv("ICARUS_RAGDOLL_TRACE");
			if (!path || !*path) return nullptr;
			std::FILE *file = std::fopen(path, "w");
			if (file)
				std::fputs("instance,authored,variant,sample,seconds,body,bone,center_x,center_y,center_z,"
				           "bone_xx,bone_xy,bone_xz,bone_yx,bone_yy,bone_yz,bone_zx,bone_zy,bone_zz,"
				           "bone_px,bone_py,bone_pz\n", file);
			return file;
		}();
		if (trace) fall->WriteTrace(trace, instance->introUniqueID, matrices, numSegments);
	}
	// HACK for as long as we don't have a proper cloth sim
	for (int i=numSegments; i<numSegments2; i++) {
		matrices[i] = matrices[1];
	}
	if (parent0 == -1)
		matrices[parent0] = placed; // else the offset would add up with each frame
	HoldSegment(placed);
}

void AnimComponentV2::HoldSegment(const Matrix& placed) {
	const uint32_t numSegments = model->oldNumSegments;
	if (heldSegment < 0 || uint32_t(heldSegment) >= numSegments || fall)
		return;
	const Segment *segments = model->GetSegmentList();
	Matrix built = placed; // where the instance was placed for: its model as it was built
	Vector3 offset {0.f, 0.f, 0.f, 0.f};
	uint32_t segment = uint32_t(heldSegment);
	for (uint32_t depth = 0; segment < numSegments && segments[segment].parent != ~0u && depth < numSegments; depth++) {
		offset += Vector3{segments[segment].pivot};
		segment = segments[segment].parent;
	}
	for (uint32_t i = 0; i < 3; i++)
		built.m[3][i] += placed.m[0][i] * offset.x + placed.m[1][i] * offset.y + placed.m[2][i] * offset.z;
	Matrix inverse;
	OrthonormalInverse3x4(&inverse, matrices[heldSegment]);
	const Matrix back = built * inverse;
	for (uint32_t i = 0; i < uint32_t(model->GetNumSegments()); i++)
		matrices[i] = back * matrices[i];
}

}
