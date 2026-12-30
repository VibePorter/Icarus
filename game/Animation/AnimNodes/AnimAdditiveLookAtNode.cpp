#include <algorithm>
#include <cmath>
#include "AnimAdditiveLookAtNode.h"
#include "cdcAnim/AnimData.h"
#include "cdcAnim/AnimNodes/AnimGraphFragmentNode.h"
#include "cdcMath/VectorInlines.h"
#include "cdcWorld/cdcWorldTypes.h"

namespace cdc {
namespace {

constexpr float pi = 3.14159265f;

float wrap(float angle) {
	return angle > pi ? angle - 2.f * pi : angle < -pi ? angle + 2.f * pi : angle;
}

}

float LookAtAngle::Step(const dtp::LookAtGains& gains, float error, float seconds) { // 0x822CC0
	if (!(seconds > 0.f))
		return 0.f;
	still = std::fabs(error) < 0.01f ? still + seconds : 0.f;
	if (still > 5.f) {
		Reset();
		return 0.f;
	}
	integral += gains.i * seconds * error;
	const float speed = gains.p * error + integral + gains.d / seconds * (error - previous);
	previous = error;
	return std::clamp(speed * seconds, -8.f * seconds, 8.f * seconds);
}

void LookAtAngle::Move(float step) {
	const float next = value - step;
	if (value >= min && value <= max) {
		value = std::clamp(next, min, max);
		if (value == min || value == max)
			Reset();
	} else if (next >= min && next <= max) {
		value = next;
	}
}

void LookAtAngle::Ease(float left, float seconds) { // 0x6A2210
	if (value >= min && value <= max)
		return;
	const float limit = value > max ? max : min;
	if (left < 1.f)
		value = limit + (value - limit) * std::pow(std::max(left, 0.f), seconds);
}

void LookAtAngles::Update(const Vector *target, const dtp::LookAtGains& yawGains, const dtp::LookAtGains& pitchGains,
	float yawEase, float pitchEase, float seconds)
{
	if (target) {
		const float x = target->x, y = target->y, z = target->z;
		float yawError = wrap(std::atan2(y, x) - 0.5f * pi);
		float pitchError = std::atan2(z, std::sqrt(x * x + y * y));
		// It keeps turning to the same side if the target is behind
		if (std::fabs(yawError) > 2.7925267f) {
			if (yaw.value < 0.f && yawError < 0.f)
				yawError += 2.f * pi;
			else if (yaw.value > 0.f && yawError > 0.f)
				yawError -= 2.f * pi;
		}
		yaw.min = pitch.min = -1.f;
		yaw.max = pitch.max = 1.f;
		if (y < 63.21f && x * x + y * y + z * z < 8989.88f) { // too close, it stays as it is
			yawError = pitchError = 0.f;
			yaw.min = yaw.max = yaw.value;
			pitch.min = pitch.max = pitch.value;
		}
		const float yawStep = yaw.Step(yawGains, yawError, seconds);
		const float pitchStep = pitch.Step(pitchGains, pitchError, seconds);
		if (std::fabs(yaw.value - yawStep) > 1.f) { // it cannot turn that far, so it does not look up or down either
			const float limit = std::clamp((0.5f * pi - std::fabs(yawError)) / (0.5f * pi), 0.f, 1.f);
			pitch.min = std::max(pitch.min, -limit);
			pitch.max = std::min(pitch.max, limit);
		}
		yaw.Move(yawStep);
		pitch.Move(pitchStep);
	} else {
		yaw.min = yaw.max = pitch.min = pitch.max = 0.f;
		yaw.Reset();
		pitch.Reset();
	}
	yaw.Ease(yawEase, seconds);
	pitch.Ease(pitchEase, seconds);
}

void LookAtAngles::GetWeights(float (&weights)[9]) const {
	const float columns[3] {std::max(-yaw.value, 0.f), 1.f - std::fabs(yaw.value), std::max(yaw.value, 0.f)};
	const float rows[3] {std::max(-pitch.value, 0.f), 1.f - std::fabs(pitch.value), std::max(pitch.value, 0.f)};
	for (uint32_t i = 0; i < 9; i++)
		weights[i] = rows[i / 3] * columns[i % 3];
}

float BoneSet_GetWeight(const BoneSet *set, int32_t bone) {
	if (!set)
		return 1.f;
	while (bone > set->lastBone && set->lastBone != -1)
		set++;
	return set->weight;
}

AnimAdditiveLookAtNode::AnimAdditiveLookAtNode(AnimGraphRun& run, IAnimGraphNode *pose, const Inputs& inputs, const Settings& settings) :
	AnimPipelineNode(&run.component, 1, false), run(run), inputs(inputs), settings(settings)
{
	SetInput(0, pose);
	for (uint32_t i = 0; i < 9; i++)
		if (i != 4 && settings.animations[i].animation >= 0)
			directions[i] = std::make_unique<AnimGraphFragmentNode>(run, settings.animations[i], 1.f);
}

AnimAdditiveLookAtNode::~AnimAdditiveLookAtNode() = default;

void AnimAdditiveLookAtNode::Activate(Instance *instance, float time) {
	AnimPipelineNode::Activate(instance, time);
	for (auto& direction : directions)
		if (direction)
			direction->Activate(instance, 0.f);
}

void AnimAdditiveLookAtNode::GetSyncInfo(AnimSyncInfoData *sync, float *elapsedOut, float *durationOut) {
	if (GetInput(0))
		GetInput(0)->GetSyncInfo(sync, elapsedOut, durationOut);
	else
		AnimPipelineNode::GetSyncInfo(sync, elapsedOut, durationOut);
}

void AnimAdditiveLookAtNode::Update(AnimUpdateData *data) {
	AnimPipelineNode::Update(data);
	if (updated == run.step)
		return;
	updated = run.step;
	seconds += data->dt / 3000.f;
}

// The error is measured with the pose of the last frame, so it shrinks while the bone turns
void AnimAdditiveLookAtNode::Turn() { // 0x766E20
	Vector target;
	bool looks = run.GetNumber(inputs.enabled) != 0.f && run.GetVector(inputs.target, target) &&
		run.component.matrices && settings.bone < run.component.model->oldNumSegments;
	if (looks) {
		const Matrix& bone = run.component.matrices[settings.bone];
		const float to[3] {target.x - bone.m[3][0], target.y - bone.m[3][1], target.z - bone.m[3][2]};
		for (uint32_t i = 0; i < 3; i++) { // bones look along -y, so they are turned around first. 0x828320
			target.vec128[i] = (i < 2 ? -1.f : 1.f) * (to[0] * bone.m[i][0] + to[1] * bone.m[i][1] + to[2] * bone.m[i][2]);
			looks &= std::isfinite(target.vec128[i]);
		}
	}
	Vector yaw {}, pitch {};
	run.GetVector(inputs.yawGains, yaw);
	run.GetVector(inputs.pitchGains, pitch);
	angles.Update(looks ? &target : nullptr, {yaw.x, yaw.y, yaw.z}, {pitch.x, pitch.y, pitch.z},
		settings.yawEase, settings.pitchEase, seconds);
	seconds = 0.f;
}

void AnimAdditiveLookAtNode::PrePhysics(AnimContextData *data) { // 0x7671E0
	if (seconds > 0.f)
		Turn();
	if (!GetInput(0) || !data->pose || !data->pose->buffer)
		return;
	GetInput(0)->PrePhysics(data);

	float weights[9];
	angles.GetWeights(weights);
	const uint32_t numSegments = data->model->oldNumSegments;
	bool bound = false;
	for (uint32_t i = 0; i < 9; i++) {
		const float weight = weights[i] * data->weight;
		if (weight < 0.00001f || !directions[i] || !directions[i]->HasAnimation())
			continue;
		if (!directions[i]->IsMovement()) {
			AnimGraphRun::Report("an animation for looking somewhere is not a movement");
			continue;
		}
		if (!bound) // before something is added to a bone that no animation mentions
			data->pose->KeepBindOffsets(data->model->GetSegmentList(), numSegments);
		bound = true;
		scratch.AllocSegs(numSegments, data->instance, 1);
		scratch.ClearSegValues(1.f);
		AnimContextData own {data->instance, data->model, nullptr, 1.f, &scratch};
		directions[i]->PrePhysics(&own);
		AnimSegment *to = data->pose->buffer->segments;
		for (uint32_t bone = 0; bone < numSegments && bone < data->pose->buffer->numSegments; bone++) {
			const float share = weight * BoneSet_GetWeight(inputs.bones, bone);
			to[bone].rot += scratch.buffer->segments[bone].rot * share;
			to[bone].trans += scratch.buffer->segments[bone].trans * share;
		}
	}
	data->pose->clearedByFragment = true;
}

}
