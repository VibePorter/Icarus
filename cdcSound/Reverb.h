#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include "AudioDevice.h"

namespace cdc {

// The room for devices that mix by themselves: a few early reflections and a network of eight delays. It is not
// the algorithm of FMOD Ex, whose source is not available. tests/audio.cpp compares how loud both are over time.
class ReverbMixer {
	static constexpr float rate = AudioDevice::mixClockRate;
	static constexpr uint32_t lines = 8;
	static constexpr std::array<uint32_t, lines> lengths {1427, 1637, 1801, 2011, 2251, 2473, 2719, 2999};
	static constexpr uint32_t history = 1u << 15; // 0.68 s, more than the longest delays together
	static constexpr std::array<uint32_t, 2> diffusers {211, 557};

	struct OnePole { // falls to `gain` at `frequency`, is 1 at low ones
		float pole = 0, state = 0;
		void Set(float gain, float frequency) {
			gain = std::clamp(gain, 0.001f, 1.f);
			pole = 0;
			if (gain > 0.9999f)
				return;
			const float c = std::cos(6.2831853f * std::clamp(frequency, 20.f, rate * 0.49f) / rate), g = gain * gain;
			const float b = (1 - g * c) / (1 - g); // pole^2 - 2 b pole + 1 = 0
			pole = std::clamp(b - std::sqrt(std::max(0.f, b * b - 1)), 0.f, 0.9999f);
		}
		float operator()(float in) { return state = in + (state - in) * pole; }
	};

	bool m_on = false;
	float m_early = 0, m_late = 0, m_diffusion = 0;
	uint32_t m_earlyDelay = 1, m_lateDelay = 1;
	OnePole m_input;
	std::array<OnePole, lines> m_damping;
	std::array<float, lines> m_feedback {};
	std::vector<float> m_history;
	std::array<std::vector<float>, lines> m_lines;
	std::array<std::vector<float>, diffusers.size()> m_allpasses;
	uint32_t m_at = 0;

	static float level(float hundredths) { return hundredths <= -10000 ? 0.f : std::pow(10.f, std::min(hundredths, 2000.f) / 2000.f); }

public:
	bool IsOn() const { return m_on; }

	void Set(const AudioReverb& r) {
		const float room = r.off ? 0 : level(std::min(r.room, 0.f));
		const bool on = room > 0;
		if (on && !m_on) {
			m_history.assign(history, 0.f);
			for (uint32_t i = 0; i < lines; i++)
				m_lines[i].assign(lengths[i], 0.f);
			for (uint32_t i = 0; i < diffusers.size(); i++)
				m_allpasses[i].assign(diffusers[i], 0.f);
		}
		m_on = on;
		if (!on)
			return;
		const float decay = std::clamp(r.decayTime, 0.1f, 20.f), highDecay = std::clamp(decay * std::clamp(r.decayHFRatio, 0.1f, 2.f), 0.1f, 20.f);
		float energy = 0;
		for (uint32_t i = 0; i < lines; i++) {
			m_feedback[i] = std::pow(10.f, -3.f * lengths[i] / (rate * decay)); // 60 dB in this time
			m_damping[i].Set(std::pow(10.f, -3.f * lengths[i] / (rate * highDecay)) / m_feedback[i], r.hfReference);
			energy += m_feedback[i] * m_feedback[i] / lines;
		}
		// How much less of a noise is heard was measured: 4.5, 6.9 and 8.3 dB for 5, 15 and 25
		const float heard = std::pow(10.f, -0.24f * std::pow(std::clamp(-r.roomHF / 100.f, 0.f, 100.f), 0.385f));
		m_input.pole = (1 - heard) / (1 + heard);
		m_early = room * level(r.reflections);
		m_late = room * level(r.reverb) * std::sqrt(1 - energy) * 1.3f; // the same energy for every decay time
		m_diffusion = 0.6f * std::clamp(r.diffusion, 0.f, 100.f) / 100.f;
		m_earlyDelay = 1 + uint32_t(std::clamp(r.reflectionsDelay, 0.f, 0.3f) * rate);
		m_lateDelay = m_earlyDelay + uint32_t(std::clamp(r.reverbDelay, 0.f, 0.1f) * rate);
	}

	// Adds what is heard of `in` to two interleaved channels
	void Mix(const float *in, float *out, uint32_t count) {
		if (!m_on)
			return;
		static constexpr uint32_t taps[2][4] {{0, 331, 797, 1319}, {97, 467, 941, 1543}};
		static constexpr float tapGains[4] {0.7f, -0.5f, 0.4f, -0.32f};
		auto past = [&](uint32_t delay) { return m_history[(m_at - delay) & (history - 1)]; };
		for (uint32_t n = 0; n < count; n++, out += 2, m_at++) {
			m_history[m_at & (history - 1)] = m_input(in[n]);
			for (int side = 0; side < 2; side++)
				for (int t = 0; t < 4; t++)
					out[side] += m_early * tapGains[t] * past(m_earlyDelay + taps[side][t]);

			float late = past(m_lateDelay);
			for (auto& allpass : m_allpasses) {
				float& slot = allpass[m_at % allpass.size()];
				const float delayed = slot;
				slot = late + delayed * m_diffusion;
				late = delayed - slot * m_diffusion;
			}
			float values[lines], sum = 0;
			for (uint32_t i = 0; i < lines; i++) {
				values[i] = m_damping[i](m_lines[i][m_at % lengths[i]]) * m_feedback[i];
				sum += values[i];
			}
			sum *= 2.f / lines;
			float sides[2] = {};
			for (uint32_t i = 0; i < lines; i++) {
				const float back = values[i] - sum; // a reflection, so it keeps the energy
				m_lines[i][m_at % lengths[i]] = late * (i & 2 ? -0.35355339f : 0.35355339f) + back + 1e-20f; // no denormals
				sides[i & 1] += i & 4 ? -values[i] : values[i];
			}
			for (int side = 0; side < 2; side++)
				out[side] += m_late * sides[side];
		}
	}
};

}
