#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <vector>
#include "MuzzleFlash.h"
#include "WeaponModel.h"
#include "cdc/dtp/animation.h"
#include "cdcAnim/AnimData.h"
#include "cdcAnim/AnimNodes/AnimFragmentNode.h"
#include "cdcAnim/AnimPose.h"
#include "cdcAnim/PoseMatrices.h"
#include "cdcKit/Animation/anitracker.h"
#include "cdcRender/CommonRenderDevice.h"
#include "cdcRender/CommonRenderModelInstance.h"
#include "cdcRender/PCDX11MatrixState.h"
#include "cdcRender/RenderMesh.h"
#include "cdcWorld/CalcSkeleton.h"
#include "cdcWorld/cdcWorldTypes.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/Object.h"
#include "game/DX3Player.h"

using namespace cdc;

namespace {

// Places in the animations of weapon_pistol_equip and weapon_combatrifle_equip, from the installed files. TODO: retail gets there
// through the graphs that this object lends to the player.
enum WeaponAnimation : uint16_t {
	WeaponIdle = 1, WeaponDraw = 2, WeaponFire = 3, WeaponReload = 4, WeaponEmpty = 260, WeaponReloadLoaded = 296,
	// Complete poses, the others are added to them
	ArmsStand = 86, ArmsWalk = 60, ArmsRun = 58, ArmsSprint = 61, ArmsAir = 63, ArmsLand = 62,
	ArmsDraw = 89, ArmsFire = 91, ArmsHolster = 93, ArmsIdle = 94, ArmsReload = 95
};
// Bones of the player, by their ids
constexpr uint16_t eyeBone = 92, weaponBone = 149;
// Parts of the models: the arms as the player sees them (2 is the body as others do), and the weapon
// without upgrades, silencer, laser and cartridge
constexpr uint32_t armsGroup = 1, weaponGroup = 0;
constexpr float ticks = 3000.f; // per second

class Clip : public AnimFragmentNode {
public:
	explicit Clip(AnimFragment *fragment) : AnimFragmentNode(nullptr, fragment, false) {}
	const AnimFragment *Fragment() const { return fragment; }
	void At(float seconds, bool repeats) {
		const float end = float(fragment->mTimePerKey) * fragment->mKeyCount;
		elapsedTime = end <= 0.f ? 0.f : repeats ? std::fmod(seconds * ticks, end) : std::min(seconds * ticks, end);
	}
};
std::map<uint16_t, std::unique_ptr<Clip>> clips; // by animation

AnimFragment *findFragment(const Object *object, uint16_t number) {
	if (!object || !object->animations || number >= object->numAnims || !object->animations[number].animID)
		return nullptr;
	const int32_t i = ANITRACKER_FindAnimation(object->animations[number].animID);
	AnimFragment *fragment = i == -1 ? nullptr : aniTracker[i].animationData;
	return fragment && fragment->mKeyCount > 0 ? fragment : nullptr;
}

Clip *findClip(const Object *object, uint16_t number) {
	AnimFragment *fragment = findFragment(object, number);
	if (!fragment)
		return nullptr;
	auto& clip = clips[number];
	if (!clip || clip->Fragment() != fragment)
		clip = std::make_unique<Clip>(fragment);
	return clip.get();
}

// A model that no instance shows
class Shown {
	dtp::Model *model = nullptr;
	std::unique_ptr<RenderModelInstance> instance;
	std::unique_ptr<IMatrixState> state;
	AnimPose pose, part;
	std::vector<Matrix> matrices; // the first one is before the root

	void evaluate(Clip *clip, AnimPose& into) {
		BoneSet all {1.f, 0, 249};
		AnimContextData data {.instance = nullptr, .model = model, .boneSet = &all, .weight = 1.f, .pose = &into};
		clip->PrePhysics(&data);
		into.KeepBindOffsets(model->GetSegmentList(), model->oldNumSegments);
		into.clearedByFragment = true; // the next one adds
	}
public:
	bool Set(dtp::Model *newModel) {
		if (model == newModel)
			return instance != nullptr;
		Clear();
		if (!newModel || !newModel->renderMesh || newModel->oldNumSegments == 0 || newModel->GetNumSegments() < newModel->oldNumSegments)
			return false;
		model = newModel;
		instance.reset(g_renderDevice->createRenderModelInstance(model->renderMesh));
		state.reset(g_renderDevice->createMatrixState());
		matrices.assign(model->GetNumSegments() + 1, identity4x4);
		return instance != nullptr;
	}
	void Clear() {
		model = nullptr;
		instance.reset();
		state.reset();
	}

	void Begin() {
		pose.AllocSegs(model->oldNumSegments, nullptr, 1);
		pose.ClearSegValues(1.f);
	}
	void Mix(Clip *clip, float weight) { // complete ones, that are 1 together
		if (!clip || weight <= 0.f)
			return;
		part.AllocSegs(model->oldNumSegments, nullptr, 1);
		part.ClearSegValues(1.f);
		evaluate(clip, part);
		pose.Mix(part, weight, part, 0.f);
	}
	void Add(Clip *clip) { // what is only movement
		if (!clip)
			return;
		evaluate(clip, pose);
	}
	void HoldRoot() { // the first bone is where it is placed
		if (pose.buffer->numSegments)
			pose.buffer->segments[0] = {};
	}
	bool Place(const Matrix& root) {
		matrices[0] = root;
		if (!ANIM_PoseMatrices(model->GetSegmentList(), model->oldNumSegments, *pose.buffer, root, &matrices[1]))
			return false;
		// Like in AnimComponentV2: there is no cloth
		for (size_t i = model->oldNumSegments + 1; i < matrices.size(); i++)
			matrices[i] = matrices[std::min<size_t>(2, model->oldNumSegments)];
		return true;
	}
	void Move(const Matrix& by) {
		for (Matrix& matrix : matrices)
			matrix = by * matrix;
	}
	const Matrix *Bone(uint16_t id) const {
		const int32_t i = model->GetBoneIndexFromID(id);
		return i < 0 || uint32_t(i) >= model->oldNumSegments ? nullptr : &matrices[i + 1];
	}

	void Draw(uint32_t group) {
		const uint32_t count = instance->GetRenderMesh()->getBoneCount();
		state->resize(count);
		auto *first = reinterpret_cast<Matrix*>(static_cast<PCDX11MatrixState*>(state.get())->poseData->getMatrix(0));
		*first = matrices[1];
		if (count)
			CalcSkeletonMatrices(model, &matrices[1], count, state.get());
		// Which parts are hidden belongs to the mesh, that others show as well: the player of a cinematic
		ModelData *mesh = model->renderMesh->getMesh();
		PersistentPGData *parts = instance->getPersistentPGData();
		std::vector<bool> before(mesh->primGroupCount);
		for (uint32_t i = 0; i < mesh->primGroupCount; i++) {
			before[i] = parts[i].hide;
			parts[i].hide = before[i] || mesh->primGroups[i].dword20 != group;
		}
		instance->recordDrawables(state.get());
		for (uint32_t i = 0; i < mesh->primGroupCount; i++)
			parts[i].hide = before[i];
	}
};
Shown arms, weapon;

float lengthOf(const AnimFragment *fragment) {
	return fragment ? fragment->mTimePerKey * fragment->mKeyCount / ticks : 0.f;
}

dtp::Model *firstModel(const Object *object) {
	return object && object->models && object->numModels ? object->models[0] : nullptr;
}

}

bool WEAPON_GetMotionLengths(const Object *object, WeaponMotion::Lengths& lengths) {
	if (!findFragment(object, ArmsStand) || !firstModel(object))
		return false;
	lengths = {lengthOf(findFragment(object, ArmsDraw)), lengthOf(findFragment(object, ArmsFire)), lengthOf(findFragment(object, ArmsHolster))};
	return true;
}

ArmsMovement::Lengths WEAPON_GetMovementLengths(const Object *object) {
	return {lengthOf(findFragment(object, ArmsWalk)), lengthOf(findFragment(object, ArmsRun)),
		lengthOf(findFragment(object, ArmsSprint)), lengthOf(findFragment(object, ArmsLand))};
}

bool WEAPON_DrawModel(const WeaponPicture& picture, const Matrix& view, const Vector& eyes) {
	if (picture.motion == WeaponMotion::Hidden)
		return false;
	DX3Player *player = PlayerPair::s_pair ? PlayerPair::s_pair->getPlayer() : nullptr;
	if (!player || !player->instance || !findClip(picture.object, ArmsStand) || !arms.Set(firstModel(player->instance->object)) || !weapon.Set(firstModel(picture.object)))
		return false;

	uint16_t armsNow = ArmsIdle, weaponNow = picture.empty ? WeaponEmpty : WeaponIdle;
	float seconds = picture.clock;
	bool repeats = true;
	auto once = [&](uint16_t forArms, uint16_t forWeapon) {
		armsNow = forArms, weaponNow = forWeapon;
		seconds = picture.seconds, repeats = false;
	};
	switch (picture.motion) {
	case WeaponMotion::Draw: once(ArmsDraw, picture.empty ? WeaponEmpty : WeaponDraw); break;
	case WeaponMotion::Fire: once(ArmsFire, picture.empty ? WeaponEmpty : WeaponFire); break;
	case WeaponMotion::Reload: once(ArmsReload, picture.empty || !findFragment(picture.object, WeaponReloadLoaded) ? WeaponReload : WeaponReloadLoaded); break;
	case WeaponMotion::Holster: once(ArmsHolster, weaponNow); break;
	default: break;
	}

	arms.Begin();
	const ArmsMovement& movement = picture.movement;
	const ArmsMovement::Lengths lengths = WEAPON_GetMovementLengths(picture.object);
	float standing = movement.Weight(ArmsMovement::Stand);
	auto mix = [&](ArmsMovement::Pose pose, uint16_t number, float at, bool repeats) {
		Clip *clip = findClip(picture.object, number);
		if (!clip) {
			standing += movement.Weight(pose);
			return;
		}
		clip->At(at, repeats);
		arms.Mix(clip, movement.Weight(pose));
	};
	mix(ArmsMovement::Walk, ArmsWalk, movement.Step() * lengths.walk, true);
	mix(ArmsMovement::Run, ArmsRun, movement.Step() * lengths.run, true);
	mix(ArmsMovement::Sprint, ArmsSprint, movement.Step() * lengths.sprint, true);
	mix(ArmsMovement::Air, ArmsAir, movement.AirSeconds(), true);
	mix(ArmsMovement::Land, ArmsLand, movement.LandSeconds(), false);
	Clip *stand = findClip(picture.object, ArmsStand);
	stand->At(0.f, false);
	arms.Mix(stand, standing);
	if (Clip *clip = findClip(picture.object, armsNow)) {
		clip->At(seconds, repeats);
		arms.Add(clip);
	}
	if (!arms.Place(identity4x4))
		return false;
	const Matrix *eye = arms.Bone(eyeBone), *hand = arms.Bone(weaponBone);
	if (!eye || !hand)
		return false;

	// The player looks along -y, with x to the left. The eyes of the pose come to the camera.
	Matrix body = identity4x4;
	for (int i = 0; i < 3; i++) {
		body.m[0][i] = -view.m[i][0];
		body.m[1][i] = -view.m[i][2];
		body.m[2][i] = view.m[i][1];
	}
	const float *from = eye->m[3], to[3] {eyes.x, eyes.y, eyes.z};
	for (int i = 0; i < 3; i++)
		body.m[3][i] = to[i] - (body.m[0][i] * from[0] + body.m[1][i] * from[1] + body.m[2][i] * from[2]);
	arms.Move(body);

	weapon.Begin();
	if (Clip *clip = findClip(picture.object, weaponNow)) {
		clip->At(seconds, repeats);
		weapon.Add(clip);
	}
	// The animations of the weapon place it in front of the player, but the hand moves
	weapon.HoldRoot();
	if (!weapon.Place(*hand))
		return false;
	arms.Draw(armsGroup);
	weapon.Draw(weaponGroup);
	return FLASH_Draw(picture.kind, *hand, view, picture.sinceShot, picture.shots);
}

void WEAPON_ReleaseModel() {
	clips.clear();
	arms.Clear();
	weapon.Clear();
	FLASH_Release();
}
