#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <vector>
#include "AudioDevice.h"
#include "Reverb.h"
#include "SoundBank.h"

// miniaudio provides the output device and the MPEG decoder. Mixing is done here, because the engine
// depends on how FMOD Ex mixes. The formulas were measured on the bundled library, see tests/audio.cpp.
#ifndef NOMINMAX
#define NOMINMAX // it includes windows.h
#endif
#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_ENGINE
#define MA_NO_NODE_GRAPH
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_GENERATION
#define MA_NO_FLAC
#define MA_NO_WAV
#include "3rdParty/miniaudio/miniaudio.h"

namespace cdc {
namespace {

constexpr uint32_t kRate = AudioDevice::mixClockRate;
constexpr uint32_t kUpdateFrames = 1024; // mixed per Update without output
constexpr uint32_t kRampFrames = 64; // that gains take to change

// Decoded completely, which takes more memory than FMOD's compressed samples
struct Pcm {
	std::vector<int16_t> data; // interleaved
	uint32_t channels, sampleRate, frames;
	uint32_t length; // in frames, as reported. Differs from frames for ping-pong loops, which are unrolled.
	uint32_t loopStart, loopEnd;
	bool loops;
};

struct MiniaudioSound : AudioSound {
	std::shared_ptr<const Pcm> pcm; // also held by what is playing
	bool CanRelease() const override { return true; }
	uint64_t GetMixLength() const override { return (uint64_t(pcm->length) * kRate + pcm->sampleRate / 2) / pcm->sampleRate; }
};

struct Source {
	// for the mixer, protected by the mutex of the device
	std::shared_ptr<const Pcm> pcm;
	uint64_t position = 0, step, normalStep; // in frames, 32.32 fixed point
	uint64_t start = 0, stop = 0; // of the clock, no stop at 0
	bool paused = true, finished = false;
	bool fold = false; // both channels go to both speakers
	float gain[2] = {}, target[2] = {}, change[2] = {};
	uint32_t ramp = 0; // frames left of the change
	float pole = 0; // of the occlusion filter, which is off at 0
	float filter[2][2] = {};
	float send = 0; // to the reverb

	// for the engine
	std::array<float, 8> speakers {1, 1, 1, 0, 1, 1, 1, 1};
	float volume = 1, x = 0, z = 0, occlusion = 0, roomOcclusion = 0;
	bool reverb = true;
	bool positional = true; // until the engine says otherwise, also if the bank says it is not

	void UpdateMix() {
		const float before[2] = {target[0], target[1]};
		fold = positional && pcm->channels == 2;
		if (!positional) {
			// Speakers a stereo device does not have are folded in by power. Side and LFE are dropped.
			for (int i = 0; i < 2; i++)
				target[i] = std::sqrt(speakers[i] * speakers[i] + speakers[2] * speakers[2] * 0.5f + speakers[4 + i] * speakers[4 + i] * 0.25f);
		} else if (const float distance = std::fabs(x) + std::fabs(z); distance > 0) {
			// Height and distance have no effect. The engine applies its own distance curve.
			target[0] = std::sqrt(0.5f * (1 - x / distance));
			target[1] = std::sqrt(0.5f * (1 + x / distance));
		} else {
			target[0] = target[1] = std::sqrt(fold ? 0.5f : 0.875f);
		}
		for (float& t : target)
			t *= volume;
		if (target[0] != before[0] || target[1] != before[1]) {
			ramp = kRampFrames;
			for (int i = 0; i < 2; i++)
				change[i] = (target[i] - gain[i]) / kRampFrames;
		}
		send = reverb ? volume * (positional ? 1 - roomOcclusion : 1) : 0;
		pole = 0;
		if (positional && occlusion > 0) {
			const float open = 1 - occlusion;
			pole = 1 / (1 + 6.2831853f * std::max(10.f, 22050.f * open * open) / kRate);
			// Weaker below 0.17. This is a fit to measured values, the actual formula is unknown.
			pole = std::clamp(-0.0022f + 2.17f * occlusion - 0.98f * occlusion * occlusion, 0.f, pole);
		}
	}

	void Mix(float *out, float *room, uint32_t count, uint64_t clock) { // `room` is null without a reverb
		const uint32_t channels = pcm->channels;
		const int16_t *data = pcm->data.data();
		const uint64_t end = uint64_t(pcm->loops ? pcm->loopEnd : pcm->frames) << 32;
		const uint64_t loop = uint64_t(pcm->loopEnd - pcm->loopStart) << 32;
		for (uint32_t i = 0; i < count; i++, out += 2) {
			if (stop && clock + i >= stop) {
				finished = true;
				return;
			}
			if (clock + i >= start) {
				const uint32_t index = uint32_t(position >> 32);
				uint32_t next = index + 1;
				const bool last = next == end >> 32;
				if (last)
					next = pcm->loopStart;
				const bool silent = last && !pcm->loops; // it fades to zero within its last frame
				const float fraction = float(uint32_t(position)) * (1.f / 4294967296.f);
				float sample[2], dry = 0;
				for (uint32_t c = 0; c < channels; c++) {
					const float a = data[size_t(index) * channels + c], b = silent ? 0 : data[size_t(next) * channels + c];
					float value = (a + (b - a) * fraction) * (1.f / 32768);
					dry += value;
					if (pole > 0)
						for (float& state : filter[c])
							value = state = value + (state - value) * pole;
					sample[c] = value;
				}
				if (channels == 1)
					sample[1] = sample[0];
				else if (fold)
					sample[0] = sample[1] = sample[0] + sample[1];
				out[0] += sample[0] * gain[0];
				out[1] += sample[1] * gain[1];
				if (room)
					room[i] += dry * send;
				position += step;
				if (position >= end) {
					if (!pcm->loops) {
						finished = true;
						return;
					}
					position = end - loop + (position - end) % loop;
				}
			}
			if (ramp) {
				ramp--;
				for (int s = 0; s < 2; s++)
					gain[s] = ramp ? gain[s] + change[s] : target[s];
			}
		}
	}
};

class MiniaudioDevice;

class MiniaudioChannel : public AudioChannel {
	friend class MiniaudioDevice;
	MiniaudioDevice& m_device;
	Source m_source;
	AudioChannelEvents *m_events = nullptr;
	bool m_virtual = false, m_ended = false;

	void End() {
		if (m_ended)
			return;
		m_ended = true;
		if (m_events)
			m_events->OnEnd();
	}
	template<typename F> void Change(F change);
public:
	explicit MiniaudioChannel(MiniaudioDevice& device) : m_device(device) {}
	~MiniaudioChannel() override;
	void SetEvents(AudioChannelEvents *events) override { m_events = events; }
	void SetPaused(bool paused) override { Change([&](Source& s) { s.paused = paused; }); }
	bool IsPaused() const override { return !m_ended && m_source.paused; }
	bool IsVirtual() const override { return !m_ended && m_virtual; }
	void StartAt(uint64_t mixClock) override { Change([&](Source& s) { s.start = mixClock; }); }
	void StopAt(uint64_t mixClock) override { Change([&](Source& s) { s.stop = mixClock; }); }
	void SetVolume(float volume) override { Change([&](Source& s) { s.volume = std::clamp(volume, 0.f, 1.f); }); }
	void SetSpeakerMix(float frontLeft, float frontRight, float center, float lfe,
		float backLeft, float backRight, float sideLeft, float sideRight) override
	{
		Change([&](Source& s) { s.speakers = {frontLeft, frontRight, center, lfe, backLeft, backRight, sideLeft, sideRight}; });
	}
	void SetPositional(bool positional) override { Change([&](Source& s) { s.positional = positional; }); }
	void SetPosition(float x, float, float z) override { Change([&](Source& s) { s.x = x; s.z = z; }); }
	void SetOcclusion(float direct, float reverb) override {
		Change([&](Source& s) { s.occlusion = std::clamp(direct, 0.f, 1.f); s.roomOcclusion = std::clamp(reverb, 0.f, 1.f); });
	}
	void SetPitch(float ratio) override {
		if (ratio > 0 && ratio < 1000)
			Change([&](Source& s) { s.step = ratio == 1 ? s.normalStep : std::max<uint64_t>(1, uint64_t(double(s.normalStep) * ratio)); });
	}
	void SetReverb(bool audible) override { Change([&](Source& s) { s.reverb = audible; }); }
	bool GetTime(uint32_t& position, uint32_t& length) const override;
};

class MiniaudioDevice : public AudioDevice {
	friend class MiniaudioChannel;
	// The callback of the output holds this while it mixes, the engine only for short changes
	mutable std::mutex m_mutex;
	std::vector<MiniaudioChannel*> m_channels; // changed by the engine with the mutex held
	std::vector<std::unique_ptr<Source>> m_once; // the same
	uint64_t m_clock = 0;
	uint32_t m_largestMix = 480;
	ReverbMixer m_reverb;
	std::vector<float> m_room;

	ma_device m_output;
	bool m_hasOutput = false;
	FILE *m_recording = nullptr;
	uint32_t m_recorded = 0;

	void Mix(float *out, uint32_t frames) { // out is silent already
		std::lock_guard lock(m_mutex);
		m_largestMix = std::max(m_largestMix, frames);
		float *room = nullptr;
		if (m_reverb.IsOn()) {
			m_room.assign(frames, 0.f);
			room = m_room.data();
		}
		auto mix = [&](Source& source) {
			if (!source.paused && !source.finished)
				source.Mix(out, room, frames, m_clock);
		};
		for (auto *channel : m_channels)
			mix(channel->m_source);
		for (auto& source : m_once)
			mix(*source);
		if (room)
			m_reverb.Mix(room, out, frames);
		m_clock += frames;
	}
	void Record(const float *samples) {
		int16_t out[2 * kUpdateFrames];
		for (uint32_t i = 0; i < 2 * kUpdateFrames; i++)
			out[i] = int16_t(std::lrint(std::clamp(samples[i], -1.f, 1.f) * 32767));
		m_recorded += uint32_t(fwrite(out, 1, sizeof(out), m_recording));
	}
	void WriteRecordingHeader() {
		const uint32_t header[11] = {
			0x46464952, 36 + m_recorded, 0x45564157, // RIFF, WAVE
			0x20746D66, 16, 1 | 2 << 16, kRate, kRate * 4, 4 | 16 << 16, // fmt: PCM, 2 channels, 16 bits
			0x61746164, m_recorded}; // data
		fseek(m_recording, 0, SEEK_SET);
		fwrite(header, 1, sizeof(header), m_recording);
	}
	static bool Prepare(Source& source, AudioSound *sound) {
		if (!sound)
			return false;
		source.pcm = static_cast<MiniaudioSound*>(sound)->pcm;
		source.step = source.normalStep = ((uint64_t(source.pcm->sampleRate) << 32) + kRate - 1) / kRate; // up, to end on time
		source.UpdateMix();
		return true;
	}
public:
	~MiniaudioDevice() override {
		if (m_hasOutput)
			ma_device_uninit(&m_output);
		if (m_recording) {
			WriteRecordingHeader();
			fclose(m_recording);
		}
	}
	bool Open(bool output, const char *recording) {
		if (recording) {
			m_recording = fopen(recording, "wb");
			if (!m_recording)
				return false;
			WriteRecordingHeader();
		}
		if (!output)
			return true;
		ma_device_config config = ma_device_config_init(ma_device_type_playback);
		config.playback.format = ma_format_f32;
		config.playback.channels = 2; // converted if the hardware differs
		config.sampleRate = kRate;
		config.periodSizeInFrames = 480;
		config.pUserData = this;
		config.dataCallback = [](ma_device *device, void *out, const void*, ma_uint32 frames) {
			static_cast<MiniaudioDevice*>(device->pUserData)->Mix(static_cast<float*>(out), frames);
		};
		ma_result result = ma_device_init(nullptr, &config, &m_output);
		if (result == MA_SUCCESS) {
			m_hasOutput = true;
			result = ma_device_start(&m_output);
		}
		if (result != MA_SUCCESS)
			printf("miniaudio: %s\n", ma_result_description(result));
		return result == MA_SUCCESS;
	}

	std::unique_ptr<AudioSound> CreateSound(const AudioSoundDesc& desc) override {
		SoundBank bank;
		if (const char *error = ReadSoundBank(desc.data, desc.size, bank)) {
			printf("Upload: %s\n", error);
			return nullptr;
		}
		auto pcm = std::make_shared<Pcm>();
		pcm->channels = bank.channels;
		pcm->sampleRate = bank.sampleRate; // like FMOD, not the one of the engine
		if (bank.codec == SoundBank::kMpeg) {
			const auto frames = UnpadMpeg(bank);
			ma_decoder_config config = ma_decoder_config_init(ma_format_s16, bank.channels, 0);
			config.encodingFormat = ma_encoding_format_mp3;
			ma_decoder decoder;
			ma_uint64 decoded = 0;
			if (!frames.empty() && ma_decoder_init_memory(frames.data(), frames.size(), &config, &decoder) == MA_SUCCESS) {
				pcm->data.resize(size_t(bank.frames) * bank.channels);
				ma_decoder_read_pcm_frames(&decoder, pcm->data.data(), bank.frames, &decoded);
				ma_decoder_uninit(&decoder);
			}
			if (!decoded) {
				puts("Upload: no MPEG audio in the sound bank");
				return nullptr;
			}
			// What the bank promises and the data lacks stays silent
		} else {
			pcm->data = DecodeSoundBank(bank);
		}
		pcm->frames = pcm->length = bank.frames;
		pcm->loops = desc.loopEnd || bank.loop != SoundBank::kNone;
		pcm->loopStart = bank.loopStart; // like FMOD, not those of the engine
		pcm->loopEnd = bank.loopEnd;
		if (bank.loop == SoundBank::kPingPong && !desc.loopEnd) {
			auto& data = pcm->data;
			const size_t n = bank.channels;
			data.resize(bank.loopEnd * n);
			// FMOD plays the last frame three times and the first one once
			for (size_t frame = bank.loopEnd; frame > bank.loopStart; frame--)
				for (size_t c = 0; c < n; c++)
					data.push_back(int16_t(data[std::min<size_t>(frame, bank.loopEnd - 1) * n + c]));
			pcm->frames = pcm->loopEnd = uint32_t(data.size() / n);
		}
		auto sound = std::make_unique<MiniaudioSound>();
		sound->pcm = std::move(pcm);
		return sound;
	}
	std::unique_ptr<AudioChannel> Play(AudioSound *sound) override {
		auto channel = std::make_unique<MiniaudioChannel>(*this);
		if (!Prepare(channel->m_source, sound))
			return nullptr;
		std::lock_guard lock(m_mutex);
		m_channels.push_back(channel.get());
		return channel;
	}
	void PlayOnce(AudioSound *sound) override {
		auto source = std::make_unique<Source>();
		if (!Prepare(*source, sound))
			return;
		source->paused = false;
		std::lock_guard lock(m_mutex);
		m_once.push_back(std::move(source));
	}
	uint64_t GetNextMixClock() const override {
		// Leaves time to set up several channels before the output gets there
		std::lock_guard lock(m_mutex);
		return m_clock + 2 * m_largestMix;
	}
	void SetReverb(const AudioReverb& reverb) override {
		std::lock_guard lock(m_mutex);
		m_reverb.Set(reverb);
	}
	void Update() override {
		if (!m_hasOutput) {
			float buffer[2 * kUpdateFrames] = {};
			Mix(buffer, kUpdateFrames);
			if (m_recording)
				Record(buffer);
		}
		std::vector<std::unique_ptr<Source>> done; // freed after the lock
		std::vector<MiniaudioChannel*> ended, changed;
		{
			std::lock_guard lock(m_mutex);
			for (size_t i = 0; i < m_once.size();) {
				if (m_once[i]->finished) {
					done.push_back(std::move(m_once[i]));
					m_once[i] = std::move(m_once.back());
					m_once.pop_back();
				} else {
					i++;
				}
			}
			for (auto *channel : m_channels) {
				if (channel->m_source.finished && !channel->m_ended)
					ended.push_back(channel);
				else if (channel->m_virtual != (!channel->m_source.paused && channel->m_source.volume == 0))
					changed.push_back(channel);
			}
		}
		// An event may stop others
		auto exists = [&](MiniaudioChannel *channel) {
			return std::find(m_channels.begin(), m_channels.end(), channel) != m_channels.end();
		};
		for (auto *channel : changed)
			if (exists(channel) && !channel->m_ended) {
				channel->m_virtual = !channel->m_virtual;
				if (channel->m_events)
					channel->m_events->OnVirtual(channel->m_virtual);
			}
		for (auto *channel : ended)
			if (exists(channel))
				channel->End();
	}
};

template<typename F> void MiniaudioChannel::Change(F change) {
	if (m_ended)
		return;
	std::lock_guard lock(m_device.m_mutex);
	change(m_source);
	m_source.UpdateMix();
}

bool MiniaudioChannel::GetTime(uint32_t& position, uint32_t& length) const {
	if (m_ended)
		return false;
	std::lock_guard lock(m_device.m_mutex);
	const Pcm& pcm = *m_source.pcm;
	position = uint32_t(std::min<uint64_t>(m_source.position >> 32, pcm.length) * 1000 / pcm.sampleRate);
	length = uint32_t(uint64_t(pcm.length) * 1000 / pcm.sampleRate);
	return true;
}

MiniaudioChannel::~MiniaudioChannel() {
	{
		std::lock_guard lock(m_device.m_mutex);
		auto& channels = m_device.m_channels;
		const auto it = std::find(channels.begin(), channels.end(), this);
		if (it != channels.end()) // it never was if Play failed
			channels.erase(it);
	}
	End();
}

}

std::unique_ptr<AudioDevice> CreateMiniaudioDevice(bool output, const char *recording) {
	auto device = std::make_unique<MiniaudioDevice>();
	if (!device->Open(output, recording))
		return nullptr;
	return device;
}

}
