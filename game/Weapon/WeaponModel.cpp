#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <vector>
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

// Places in the animations of weapon_pistol_equip, from the installed files. TODO: retail gets there
// through the graphs that this object lends to the player.
enum PistolAnimation : uint16_t {
	WeaponIdle = 1, WeaponDraw = 2, WeaponFire = 3, WeaponReload = 4, WeaponEmpty = 260, WeaponReloadLoaded = 296,
	Stand = 86, // the only complete pose, the others are added to it
	ArmsDraw = 89, ArmsFire = 91, ArmsHolster = 93, ArmsIdle = 94, ArmsReload = 95
};
// Bones of the player, by their ids
constexpr uint16_t eyeBone = 92, weaponBone = 149;
// Parts of the models: the arms as the player sees them (2 is the body as others do), and the pistol
// without upgrades, silencer, laser and cartridge
constexpr uint32_t armsGroup = 1, pistolGroup = 0;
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
	AnimPose pose;
	std::vector<Matrix> matrices; // the first one is before the root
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
	void Add(Clip *clip) { // a complete one first
		if (!clip)
			return;
		BoneSet all {1.f, 0, 249};
		AnimContextData data {.instance = nullptr, .model = model, .boneSet = &all, .weight = 1.f, .pose = &pose};
		clip->PrePhysics(&data);
		pose.KeepBindOffsets(model->GetSegmentList(), model->oldNumSegments);
		pose.clearedByFragment = true; // the next one adds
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
Shown arms, pistol;

float lengthOf(const AnimFragment *fragment) {
	return fragment ? fragment->mTimePerKey * fragment->mKeyCount / ticks : 0.f;
}

dtp::Model *firstModel(const Object *object) {
	return object && object->models && object->numModels ? object->models[0] : nullptr;
}

}

bool WEAPON_GetMotionLengths(const Object *object, WeaponMotion::Lengths& lengths) {
	if (!findFragment(object, Stand) || !firstModel(object))
		return false;
	lengths = {lengthOf(findFragment(object, ArmsDraw)), lengthOf(findFragment(object, ArmsFire)), lengthOf(findFragment(object, ArmsHolster))};
	return true;
}

bool WEAPON_DrawModel(const WeaponPicture& picture, const Matrix& view, const Vector& eyes) {
	if (picture.motion == WeaponMotion::Hidden)
		return false;
	DX3Player *player = PlayerPair::s_pair ? PlayerPair::s_pair->getPlayer() : nullptr;
	Clip *stand = findClip(picture.object, Stand);
	if (!player || !player->instance || !stand || !arms.Set(firstModel(player->instance->object)) || !pistol.Set(firstModel(picture.object)))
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
	case WeaponMotion::Reload: once(ArmsReload, picture.empty ? WeaponReload : WeaponReloadLoaded); break;
	case WeaponMotion::Holster: once(ArmsHolster, weaponNow); break;
	default: break;
	}

	stand->At(0.f, false);
	arms.Begin();
	arms.Add(stand);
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

	pistol.Begin();
	if (Clip *clip = findClip(picture.object, weaponNow)) {
		clip->At(seconds, repeats);
		pistol.Add(clip);
	}
	// The animations of the pistol place it in front of the player, but the hand moves
	pistol.HoldRoot();
	if (!pistol.Place(*hand))
		return false;
	arms.Draw(armsGroup);
	pistol.Draw(pistolGroup);
	return true;
}

void WEAPON_ReleaseModel() {
	clips.clear();
	arms.Clear();
	pistol.Clear();
}
