#include <algorithm>
#include <vector>
#include "AudioDevice.h"

namespace cdc {
namespace {

struct SilentSound : AudioSound {
	bool loops;
	explicit SilentSound(bool loops) : loops(loops) {}
	bool CanRelease() const override { return true; }
	uint64_t GetMixLength() const override { return 0; }
};

class SilentDevice;

class SilentChannel : public AudioChannel {
	friend class SilentDevice;
	SilentDevice& m_device;
	AudioChannelEvents *m_events = nullptr;
	bool m_loops;
	bool m_paused = true, m_ended = false;

	void End() {
		if (m_ended)
			return;
		m_ended = true;
		if (m_events)
			m_events->OnEnd();
	}
public:
	SilentChannel(SilentDevice& device, bool loops) : m_device(device), m_loops(loops) {}
	~SilentChannel() override;
	void SetEvents(AudioChannelEvents *events) override { m_events = events; }
	void SetPaused(bool paused) override { m_paused = paused; }
	bool IsPaused() const override { return m_paused; }
	bool IsVirtual() const override { return false; } // the engine waits for virtual channels before it starts any
	void StartAt(uint64_t) override {}
	void StopAt(uint64_t mixClock) override { m_loops = m_loops && !mixClock; }
	void SetVolume(float) override {}
	void SetSpeakerMix(float, float, float, float, float, float, float, float) override {}
	void SetPositional(bool) override {}
	void SetPosition(float, float, float) override {}
	void SetOcclusion(float, float) override {}
	void SetPitch(float) override {}
	void SetReverb(bool) override {}
	bool GetTime(uint32_t&, uint32_t&) const override { return false; }
};

class SilentDevice : public AudioDevice {
	friend class SilentChannel;
	std::vector<SilentChannel*> m_channels;
	uint64_t m_updates = 0;
public:
	std::unique_ptr<AudioSound> CreateSound(const AudioSoundDesc& desc) override {
		return desc.data && desc.size ? std::make_unique<SilentSound>(desc.loopEnd != 0) : nullptr;
	}
	std::unique_ptr<AudioChannel> Play(AudioSound *sound) override {
		if (!sound)
			return nullptr;
		auto channel = std::make_unique<SilentChannel>(*this, static_cast<SilentSound*>(sound)->loops);
		m_channels.push_back(channel.get());
		return channel;
	}
	void PlayOnce(AudioSound*) override {}
	uint64_t GetNextMixClock() const override { return m_updates + 1; }
	void SetReverb(const AudioReverb&) override {}
	void Update() override {
		m_updates++;
		const auto channels = m_channels; // an event may stop or start others
		for (auto *channel : channels)
			if (std::find(m_channels.begin(), m_channels.end(), channel) != m_channels.end() &&
				!channel->m_paused && !channel->m_loops)
				channel->End();
	}
};

SilentChannel::~SilentChannel() {
	auto& channels = m_device.m_channels;
	channels.erase(std::find(channels.begin(), channels.end(), this));
	End();
}

}

std::unique_ptr<AudioDevice> CreateSilentAudioDevice() {
	return std::make_unique<SilentDevice>();
}

}
