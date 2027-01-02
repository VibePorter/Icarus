#pragma once
#include <memory>
#include "AudioDevice.h"
#include "AudioMix.h"
#include "cdcSound.h"
#include "cdcSys/SList.h"
#include "Sample.h"

namespace cdc {

class Voice;
class VoiceImpl;

class VoiceCollection : protected SoundTypes { // line 28
	void Add(VoiceImpl *voice);

public:
	// FMOD::ChannelGroup *m_groupMaster; // 0, assigned in SND_Init
	uint8_t byte4 = 1; // 4
	SList<VoiceImpl*> m_voices; // 8
	AudioChannel *m_arrayChannelsToSyncStart[1024]; // C
	uint32_t m_nVoices = 0; // 100C

	Voice *Create(Sample *sample);
	void Remove(VoiceImpl *voice);
	void Update(float seconds);
	inline bool IsOutOfMemory() { // line 42
		return !byte4 || m_nVoices >= 0x200;
	}
};

class Voice { // 74
public:
	enum UpdateCode { // 127
		kNormal = 0,
		kSyncReady = 1,
		kSyncStalled = 2
	};

	virtual ~Voice() = default;

	static VoiceCollection s_voiceCollection;
};

class VoiceImpl : public Voice, private AudioChannelEvents {
	void OnEnd() override; // line 192
	void OnVirtual(bool) override; // line 233

public:
	void SetControls(
		const SoundTypes::Controls *controls, // null for full volume
		SoundTypes::Controls3d *controls3d);
	void setVolumeLeftRight(float, float);
	// At exactly this time, without waiting for other voices. See AudioDevice::GetNextMixClock
	void StartAt(uint64_t mixClock);
	void StopAt(uint64_t mixClock) { m_channel->StopAt(mixClock); }
	void Hold(bool held); // stands still. Those that go on in the same frame do so together
	UpdateCode Update();
	float Update3D(float& directOcclusion, float& reverbOcclusion);
	~VoiceImpl();

	cdc::SList<VoiceImpl*>::iterator it; // 4
	std::unique_ptr<AudioChannel> m_channel; // 8
	AudioBus bus=AudioBus::Effects;
	uint32_t group = 0; // see SoundGroups::Resolve
	Sample *m_sample; // C
	const SoundTypes::Controls *m_controls = nullptr; // 1C
	SoundTypes::Controls3d *m_controls3d = nullptr; // 20
	bool m_bPreventVol0Virtual = false; // 25
	bool m_bStoppedFMOD = false; // 26
	bool m_held = false;
	float m_volume3d = 1.f; // of the last update, by the distance only

	friend class VoiceCollection;
};

}
