#include <cmath>
#include "EyeMovement.h"

using namespace cdc;

static constexpr float fade = 12.f; // assumption, per second as on steps
static constexpr float farthest = 100.f; // about the radius of the body. More would be another kind of pose

EyePose EYES_FromBone(const Matrix& bone, float height) {
	EyePose pose;
	for (int i = 0; i < 3; i++)
		pose.offset[i] = bone.m[3][i] - (i == 2 ? height : 0.f);
	const float sine[3] {(bone.m[1][2] - bone.m[2][1]) * 0.5f, (bone.m[2][0] - bone.m[0][2]) * 0.5f, (bone.m[0][1] - bone.m[1][0]) * 0.5f};
	const float length = std::sqrt(sine[0] * sine[0] + sine[1] * sine[1] + sine[2] * sine[2]);
	const float angle = std::atan2(length, (bone.m[0][0] + bone.m[1][1] + bone.m[2][2] - 1.f) * 0.5f);
	const float scale = length > 1e-6f ? angle / length : 1.f;
	float away = 0.f;
	for (int i = 0; i < 3; i++) {
		pose.turn[i] = sine[i] * scale;
		away += pose.offset[i] * pose.offset[i];
	}
	if (!(away <= farthest * farthest) || !(angle < 0.5f)) // also if it is no number
		return {};
	return pose;
}

void EyeMovement::Update(const EyePose& pose, int newSource, float seconds) {
	const float left = newSource == source ? std::exp(-fade * seconds) : 1.f;
	const auto move = [&](float& shown, float& remains, float wanted) {
		remains = newSource == source ? remains * left : shown - wanted;
		shown = wanted + remains;
	};
	for (int i = 0; i < 3; i++) {
		move(now.offset[i], rest.offset[i], pose.offset[i]);
		move(now.turn[i], rest.turn[i], pose.turn[i]);
	}
	source = newSource;
}

void EYES_Move(const EyePose& pose, Matrix& view, Vector& eyes) {
	// The pose stands upright, wherever the player looks. To the right is always level
	const float right[2] {view.m[0][0], view.m[1][0]};
	const float length = std::sqrt(right[0] * right[0] + right[1] * right[1]);
	if (length > 1e-3f) {
		const float x = right[0] / length, y = right[1] / length;
		eyes.x += -x * pose.offset[0] + y * pose.offset[1];
		eyes.y += -y * pose.offset[0] - x * pose.offset[1];
	}
	eyes.z += pose.offset[2];

	const float (&t)[3] = pose.turn;
	const float angle = std::sqrt(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
	const float c = std::cos(angle), s = angle > 1e-6f ? std::sin(angle) / angle : 1.f;
	const float d = angle > 1e-3f ? (1.f - c) / (angle * angle) : 0.5f;
	const float axes[3][3] {{-1, 0, 0}, {0, 0, 1}, {0, -1, 0}}; // of the camera, in the space of the pose
	const Matrix before = view;
	for (int k = 0; k < 3; k++) {
		const float (&a)[3] = axes[k];
		const float along = (t[0] * a[0] + t[1] * a[1] + t[2] * a[2]) * d;
		const float turned[3] {
			a[0] * c + (t[1] * a[2] - t[2] * a[1]) * s + t[0] * along,
			a[1] * c + (t[2] * a[0] - t[0] * a[2]) * s + t[1] * along,
			a[2] * c + (t[0] * a[1] - t[1] * a[0]) * s + t[2] * along};
		for (int i = 0; i < 3; i++)
			view.m[i][k] = -before.m[i][0] * turned[0] + before.m[i][1] * turned[2] - before.m[i][2] * turned[1];
		view.m[3][k] = -(view.m[0][k] * eyes.x + view.m[1][k] * eyes.y + view.m[2][k] * eyes.z);
	}
}
