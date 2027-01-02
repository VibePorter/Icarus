#include <algorithm>
#include <cmath>
#include "LightAnimation.h"
#include "cdcMath/QuatInlines.h"

using cdc::Matrix;
using cdc::Quat;

namespace {

// Calls one of both with the index of a key, or with that of the later one and the way to it. Retail
// remembers the key of the last frame and goes on from there, which finds the same one.
template<class Animation, class One, class Two>
auto evaluate(const Animation& animation, const dtp::LightPlayback& playback, float time, One one, Two two) {
	const auto at = [&](uint32_t key) { return float(double(animation.keys[key].time) * animation.seconds / playback.speed * 1000.); };
	const float offset = playback.offset * 1000.f * (playback.offsetIsFraction ? animation.seconds / playback.speed : 1.f); // 0x6ED9E0
	time += offset;
	if (playback.loops)
		time = std::fmod(time, float(double(animation.seconds) / playback.speed * 1000.));
	const uint32_t last = animation.numKeys - 1;
	uint32_t key = 0;
	while (key <= last && at(key) < time)
		key++;
	if (key == 0 || at(last) < time)
		return one(std::min(key, last));
	if (playback.blend == dtp::LightPlayback::KeyBefore)
		return one(key - 1);
	if (playback.blend == dtp::LightPlayback::NextKey)
		return one(key);
	const double before = at(key - 1);
	return two(key, float((time - before) / (at(key) - before)));
}

LightColor colorAt(const dtp::LightColors& animation, uint32_t index) { // 0x718210
	const auto& key = animation.keys[index];
	const cdc::Vector color = key.color.unpack();
	return {{color.x, color.y, color.z, color.w}, key.scale};
}

Quat rotationAt(const dtp::LightRotations& animation, uint32_t index) { // 0x71D660
	Quat q {0.f, 0.f, 0.f, 1.f};
	for (uint32_t i = 0; i <= index; i++) {
		const auto& key = animation.keys[i];
		const float *axis = key.axis;
		const float square = axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2];
		if (!(square > 1.1754944e-38f))
			return {0.f, 0.f, 0.f, 1.f};
		const float half = float(key.degrees / 360. * 2. * 3.14f) / 2; // not quite pi in retail either
		const float scale = std::sin(half) / std::sqrt(square);
		q = q * Quat {axis[0] * scale, axis[1] * scale, axis[2] * scale, std::cos(half)};
	}
	return q;
}

}

bool LightColor::IsDark() const { // 0x6EB9C0
	const auto isZero = [](float x) { return std::abs(x) <= 1 / 16384.f; };
	return (isZero(color[0]) && isZero(color[1]) && isZero(color[2])) || scale < 1.1754944e-38f;
}

LightColor LIGHT_Color(const dtp::LightColors& animation, const dtp::LightPlayback& playback, float milliseconds) { // 0x6ECDD0
	if (!animation.numKeys)
		return {};
	return evaluate(animation, playback, milliseconds, [&](uint32_t key) { return colorAt(animation, key); }, [&](uint32_t key, float t) { // 0x6EB980
		const LightColor a = colorAt(animation, key - 1), b = colorAt(animation, key);
		LightColor mixed;
		for (int i = 0; i < 4; i++)
			mixed.color[i] = (b.color[i] - a.color[i]) * t + a.color[i];
		mixed.scale = (b.scale - a.scale) * t + a.scale;
		return mixed;
	});
}

Quat LIGHT_Rotation(const dtp::LightRotations& animation, const dtp::LightPlayback& playback, float milliseconds) { // 0x6ED7B0
	if (!animation.numKeys)
		return {0.f, 0.f, 0.f, 1.f};
	return evaluate(animation, playback, milliseconds, [&](uint32_t key) { return rotationAt(animation, key); }, [&](uint32_t key, float t) {
		const Quat a = rotationAt(animation, key - 1), b = rotationAt(animation, key);
		Quat mixed;
		cdc::Slerp(&a.x, &b.x, t, &mixed.x);
		return mixed;
	});
}

Matrix LIGHT_Matrix(const Quat& q) { // 0x4CEE70
	return {
		1 - 2 * (q.y * q.y + q.z * q.z), 2 * (q.x * q.y + q.z * q.w), 2 * (q.x * q.z - q.y * q.w), 0,
		2 * (q.x * q.y - q.z * q.w), 1 - 2 * (q.x * q.x + q.z * q.z), 2 * (q.y * q.z + q.x * q.w), 0,
		2 * (q.x * q.z + q.y * q.w), 2 * (q.y * q.z - q.x * q.w), 1 - 2 * (q.x * q.x + q.y * q.y), 0,
		0, 0, 0, 1
	};
}

// 0x7CCA10, 0x7CCA40, 0x7CCA60, 0x7CCAA0, 0x7CCAD0, 0x7CCAF0. An animation that is replaced stays off if it was
void LightState::Do(LightCommand command, const dtp::LightAnimations *animations, float now) {
	const bool isColor = command < LightCommand::StartRotation;
	Part& part = isColor ? color : rotation;
	switch (command) {
	case LightCommand::StartColor: case LightCommand::StartRotation:
		part.enabled = true;
		part.start = now;
		break;
	case LightCommand::StopColor: case LightCommand::StopRotation:
		part.enabled = false;
		break;
	default:
		if (!animations)
			return;
		part.playback = isColor ? animations->color : animations->rotation;
		part.animation = isColor ? animations->colors : animations->rotations;
		part.start = now;
	}
}
