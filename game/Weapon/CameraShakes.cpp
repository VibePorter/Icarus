#include <algorithm>
#include "CameraShakes.h"
#include "game/dtp/camerashake.h"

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
		if (!rests(channel))
			return false;
	if (active.size() >= most)
		return false;
	active.push_back({&shake, 0.f});
	return true;
}

void CameraShakes::Update(float seconds) {
	for (Active& one : active)
		one.time += seconds;
	active.erase(std::remove_if(active.begin(), active.end(),
		[](const Active& one) { return !(one.time < one.shake->seconds); }), active.end());
}

Vector CameraShakes::Offset() const {
	Vector sum {0.f, 0.f, 0.f, 0.f};
	for (const Active& one : active) {
		const float at = one.time / one.shake->seconds;
		sum.x += follow(one.shake->right, at) * one.shake->right.amplitude * unitsPerCentimeter;
		sum.y += follow(one.shake->down, at) * one.shake->down.amplitude * unitsPerCentimeter;
		sum.z += follow(one.shake->forward, at) * one.shake->forward.amplitude * unitsPerCentimeter;
	}
	return sum;
}
