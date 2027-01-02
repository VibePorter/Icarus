#include <algorithm>
#include <cmath>
#include "CameraShakes.h"

using cdc::Vector;

namespace {

using Channel = dtp::CameraShake::Channel;
constexpr float unitsPerCentimeter = 3.1605f; // 0xA8F008
constexpr int rest = 127;

// -1 to 1. 0x7719F0
float value(uint8_t sample) {
	return float(sample - rest) / (sample < rest ? 127.f : 128.f);
}

// `at` goes from 0 to 1. 0x771A60
float follow(const Channel& channel, float at) {
	const float place = std::max(at, 0.f) * 127.f;
	const int i = int(std::min(place, 127.f));
	if (i >= 127)
		return value(channel.samples[127]);
	const float from = value(channel.samples[i]), to = value(channel.samples[i + 1]);
	return from + (to - from) * (place - float(i));
}

bool rests(const Channel& channel) {
	return channel.amplitude == 0.f || std::all_of(channel.samples, channel.samples + 128, [](uint8_t s) { return s == rest; });
}

}

bool CameraShakes::Start(const dtp::CameraShake& shake) {
	if (shake.kind == dtp::CameraShake::Waves || !(shake.seconds > 0.f) || shake.repeats || shake.fades || shake.fadeIn > 0.f)
		return false;
	for (const Channel *channel : {&shake.right, &shake.down, &shake.forward})
		if (!rests(*channel) && (channel->random[0] != 0.f || channel->random[1] != 0.f))
			return false;
	for (const Channel& channel : shake.angles)
		if (!rests(channel) && (&channel == &shake.angles[3] || channel.random[0] != 0.f || channel.random[1] != 0.f))
			return false;
	if (active.size() >= most)
		return false;
	active.push_back({shake, 0.f});
	return true;
}

void CameraShakes::Update(float seconds) {
	for (Active& one : active)
		one.time += seconds;
	active.erase(std::remove_if(active.begin(), active.end(),
		[](const Active& one) { return !(one.time < one.shake.seconds); }), active.end());
}

static Vector mix(const Vector& x, const Vector& y, const Vector& z, float a, float b, float c, const Vector& from = {0.f, 0.f, 0.f, 0.f}) {
	return {from.x + x.x * a + y.x * b + z.x * c, from.y + x.y * a + y.y * b + z.y * c, from.z + x.z * a + y.z * b + z.z * c, from.w};
}

void CameraShakes::Move(Camera& camera) const {
	constexpr float radians = 0.0174532925f; // 0xA89640
	for (const Active& one : active) {
		const float at = one.time / one.shake.seconds;
		const auto now = [&](const Channel& channel, float unit) { return follow(channel, at) * channel.amplitude * unit; };
		// About the ways to the right, down and forward, in one matrix. 0x4CFBC0
		const float x = now(one.shake.angles[1], radians), y = now(one.shake.angles[2], radians), z = now(one.shake.angles[0], radians);
		const float sx = std::sin(x), cx = std::cos(x), sy = std::sin(y), cy = std::cos(y), sz = std::sin(z), cz = std::cos(z);
		const Camera old = camera;
		camera.right = mix(old.right, old.down, old.forward, cy * cz, cy * sz, -sy);
		camera.down = mix(old.right, old.down, old.forward, sx * sy * cz - cx * sz, sx * sy * sz + cx * cz, sx * cy);
		camera.forward = mix(old.right, old.down, old.forward, cx * sy * cz + sx * sz, cx * sy * sz - sx * cz, cx * cy);
		camera.eyes = mix(camera.right, camera.down, camera.forward, now(one.shake.right, unitsPerCentimeter),
			now(one.shake.down, unitsPerCentimeter), now(one.shake.forward, unitsPerCentimeter), old.eyes);
	}
}
