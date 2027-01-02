#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "AudioDevice.h"
#if defined(_WIN32) && !defined(WIN32)
#define WIN32 // make fmod use stdcall
#endif
#include "3rdParty/fmod/fmod.hpp"
#include "3rdParty/fmod/fmod_errors.h"

namespace cdc {
namespace {

void ERRCHECK(FMOD_RESULT result) {
	if (result != FMOD_OK) {
		printf("FMOD error! (%d) %s\n", result, FMOD_ErrorString(result));
		exit(-1);
	} else {
		puts("ok");
	}
}

struct FmodSound : AudioSound {
	FMOD::Sound *handle = nullptr;
	FMOD::Sound *play = nullptr; // the first sound in the bank

	~FmodSound() override { handle->release(); }
	bool CanRelease() const override {
		FMOD_OPENSTATE state;
		return
			handle->getOpenState(&state, nullptr, nullptr) != FMOD_OK ||
			state == FMOD_OPENSTATE_ERROR ||
			state == FMOD_OPENSTATE_READY;
	}
	uint64_t GetMixLength() const override {
		unsigned int length = 0;
		float rate = 0, volume, pan;
		int priority;
		if (!play || play->getLength(&length, FMOD_TIMEUNIT_PCM) != FMOD_OK ||
			play->getDefaults(&rate, &volume, &pan, &priority) != FMOD_OK || !(rate > 0))
			return 0;
		return uint64_t(double(length) * AudioDevice::mixClockRate / rate + 0.5);
	}
};

FMOD_RESULT F_STDCALL FmodChannelCallback(FMOD_CHANNEL *channel, FMOD_CHANNEL_CALLBACKTYPE type, void *commanddata1, void *commanddata2) { // line 159
	void *userdata = nullptr;
	FMOD_Channel_GetUserData(channel, &userdata);
	auto *events = (AudioChannelEvents*) userdata;

	if (type == FMOD_CHANNEL_CALLBACKTYPE_END)
		events->OnEnd();
	else if (type == FMOD_CHANNEL_CALLBACKTYPE_VIRTUALVOICE)
		events->OnVirtual(commanddata1 != nullptr);

	return FMOD_OK;
}

void SND_SetFMODModeFlag(FMOD::Channel *channel, FMOD_MODE flags) { // line 916
	FMOD_MODE mode = 0;
	channel->getMode(&mode);
	if (flags & 0x00000007)
		mode &= 0xFFFFFFF8;
	if (flags & 0x000C0000)
		mode &= 0xFFF3FFFF;
	if (flags & 0x04300000)
		mode &= 0xFBCFFFFF;
	if (flags & 0x00000018)
		mode &= 0xFFFFFFE7;
	if (flags & 0x00000060)
		mode &= 0xFFFFFF9F;
	channel->setMode(mode | flags);
}

// FMOD reports calls on a channel that has ended, and otherwise ignores them.
class FmodChannel : public AudioChannel {
	FMOD::Channel *m_channel;
	float m_frequency = 0;
public:
	explicit FmodChannel(FMOD::Channel *channel) : m_channel(channel) { channel->getFrequency(&m_frequency); }
	~FmodChannel() override { m_channel->stop(); }

	void SetEvents(AudioChannelEvents *events) override {
		m_channel->setUserData(events);
		m_channel->setCallback(events ? &FmodChannelCallback : nullptr);
	}
	void SetPaused(bool paused) override { m_channel->setPaused(paused); }
	bool IsPaused() const override {
		bool paused = false;
		m_channel->getPaused(&paused);
		return paused;
	}
	bool IsVirtual() const override {
		bool isVirtual = false;
		m_channel->isVirtual(&isVirtual);
		return isVirtual;
	}
	void StartAt(uint64_t mixClock) override {
		m_channel->setDelay(FMOD_DELAYTYPE_DSPCLOCK_START, uint32_t(mixClock >> 32), uint32_t(mixClock));
	}
	void StopAt(uint64_t mixClock) override {
		m_channel->setDelay(FMOD_DELAYTYPE_DSPCLOCK_END, uint32_t(mixClock >> 32), uint32_t(mixClock));
	}
	void SetVolume(float volume) override { m_channel->setVolume(volume); }
	void SetSpeakerMix(float frontLeft, float frontRight, float center, float lfe,
		float backLeft, float backRight, float sideLeft, float sideRight) override
	{
		m_channel->setSpeakerMix(frontLeft, frontRight, center, lfe, backLeft, backRight, sideLeft, sideRight);
	}
	void SetPositional(bool positional) override { SND_SetFMODModeFlag(m_channel, positional ? FMOD_3D : FMOD_2D); }
	void SetPosition(float x, float y, float z) override {
		FMOD_VECTOR pos {x, y, z};
		FMOD_VECTOR vel {0, 0, 0};
		m_channel->set3DAttributes(&pos, &vel);
	}
	void SetOcclusion(float direct, float reverb) override { m_channel->set3DOcclusion(direct, reverb); }
	void SetPitch(float ratio) override { m_channel->setFrequency(m_frequency * ratio); }
	void SetReverb(bool audible) override { // 0x5F99B3
		FMOD_REVERB_CHANNELPROPERTIES properties;
		memset(&properties, 0, sizeof(properties));
		properties.Flags = FMOD_REVERB_CHANNELFLAGS_INSTANCE0;
		if (m_channel->getReverbProperties(&properties) != FMOD_OK)
			return;
		properties.Room = audible ? 0 : -10000;
		m_channel->setReverbProperties(&properties);
	}
	bool GetTime(uint32_t& position, uint32_t& length) const override {
		FMOD::Sound *sound = nullptr;
		if (m_channel->getCurrentSound(&sound) != FMOD_OK || !sound)
			return false;
		unsigned int pos = 0, total = 0;
		m_channel->getPosition(&pos, FMOD_TIMEUNIT_MS);
		sound->getLength(&total, FMOD_TIMEUNIT_MS);
		position = pos;
		length = total;
		return true;
	}
};

class FmodDevice : public AudioDevice {
	FMOD::System *m_system = nullptr;
public:
	FmodDevice(bool output, const char *recording) {
		FMOD_RESULT result;
		// TODO
		result = FMOD_System_Create((FMOD_SYSTEM**)&m_system);
		ERRCHECK(result);
		// TODO
		if (!output) {
			result = m_system->setOutput(recording ? FMOD_OUTPUTTYPE_WAVWRITER_NRT : FMOD_OUTPUTTYPE_NOSOUND_NRT);
			ERRCHECK(result);
		}
#if __linux__
		else {
			result = m_system->setOutput(FMOD_OUTPUTTYPE_ALSA);
			ERRCHECK(result);
		}
#endif
		// TODO
		result = m_system->init(
			512,
			FMOD_INIT_VOL0_BECOMES_VIRTUAL | FMOD_INIT_SOFTWARE_OCCLUSION /*0x88*/,
			output ? nullptr : (void*) recording);
		ERRCHECK(result);
		// TODO
	}
	~FmodDevice() override { m_system->release(); }

	std::unique_ptr<AudioSound> CreateSound(const AudioSoundDesc& desc) override {
		uint32_t mode = 0xA040A40;
		if (desc.loopEnd)
			mode = 0xA040A42;

		FMOD_CREATESOUNDEXINFO createInfo;
		memset(&createInfo, 0, sizeof(createInfo));
		createInfo.length = desc.size;
		createInfo.defaultfrequency = desc.sampleRate;
		createInfo.cbsize = sizeof(FMOD_CREATESOUNDEXINFO); // = 0x70 on x86
		createInfo.numchannels = 1;
		createInfo.suggestedsoundtype = FMOD_SOUND_TYPE_FSB; // = 8
		FMOD::Sound *handle = nullptr;
		FMOD_RESULT result = m_system->createSound((const char*) desc.data, mode, &createInfo, &handle);
		if (result != FMOD_OK) {
			printf("Upload: FMOD error! (%d) %s\n", result, FMOD_ErrorString(result));
			return nullptr;
		}
		auto sound = std::make_unique<FmodSound>();
		sound->handle = handle;
		handle->getSubSound(0, &sound->play);
		return sound;
	}
	std::unique_ptr<AudioChannel> Play(AudioSound *sound) override {
		FMOD::Channel *channel = nullptr;
		auto *play = sound ? static_cast<FmodSound*>(sound)->play : nullptr;
		if (m_system->playSound(FMOD_CHANNEL_FREE, play, /*paused=*/ true, &channel) != FMOD_OK)
			return nullptr;
		return std::make_unique<FmodChannel>(channel);
	}
	void PlayOnce(AudioSound *sound) override {
		FMOD::Channel *channel = nullptr;
		auto *play = sound ? static_cast<FmodSound*>(sound)->play : nullptr;
		FMOD_RESULT result = m_system->playSound(FMOD_CHANNEL_FREE, play, false, &channel);
		if (result != FMOD_OK)
			printf("Play: FMOD error! (%d) %s\n", result, FMOD_ErrorString(result));
	}
	uint64_t GetNextMixClock() const override {
		unsigned int high = 0, low = 0, bufferLength = 0;
		int numBuffers = 0;
		m_system->getDSPClock(&high, &low);
		m_system->getDSPBufferSize(&bufferLength, &numBuffers);
		return (uint64_t(high) << 32 | low) + bufferLength * numBuffers;
	}
	void SetReverb(const AudioReverb& reverb) override { // 0x5EE180
		FMOD_REVERB_PROPERTIES p = FMOD_PRESET_OFF;
		if (!reverb.off) {
			p = FMOD_PRESET_GENERIC;
			p.Room = int(reverb.room);
			p.RoomHF = int(reverb.roomHF);
			p.RoomLF = int(reverb.roomLF);
			p.DecayTime = reverb.decayTime;
			p.DecayHFRatio = reverb.decayHFRatio;
			p.Reflections = int(reverb.reflections);
			p.ReflectionsDelay = reverb.reflectionsDelay;
			p.Reverb = int(reverb.reverb);
			p.ReverbDelay = reverb.reverbDelay;
			p.HFReference = reverb.hfReference;
			p.LFReference = reverb.lfReference;
			p.RoomRolloffFactor = reverb.roomRolloff;
			p.Diffusion = reverb.diffusion;
			p.Density = reverb.density;
			p.Flags = 0x3F;
		}
		m_system->setReverbProperties(&p);
	}
	void Update() override { m_system->update(); }
};

}

std::unique_ptr<AudioDevice> CreateFmodAudioDevice(bool output, const char *recording) {
	return std::make_unique<FmodDevice>(output, recording);
}

}
