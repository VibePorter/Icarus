#pragma once
#include <cstdint>
#include <memory>

namespace cdc {

// What the engine needs from an audio library. No types of any library may appear here.
// All calls and events happen on the thread that calls AudioDevice::Update.

struct AudioSoundDesc {
	const void *data; // an FMOD sound bank (FSB). Only borrowed during CreateSound.
	uint32_t size;
	// FMOD ignores these except for whether loopEnd is zero, and takes the rest from the bank.
	uint32_t sampleRate;
	uint32_t loopStart, loopEnd; // in samples. Loops if loopEnd is not zero, or if the bank says so.
};

// Must outlive the channels playing it.
class AudioSound {
public:
	virtual ~AudioSound() = default;
	virtual bool CanRelease() const = 0; // false while it is still being opened
	virtual uint64_t GetMixLength() const = 0; // of playing it once, in ticks of the mix clock. 0 if unknown
};

// The room, as in EAX and FMOD. Levels are in hundredths of a decibel, times in seconds.
struct AudioReverb {
	bool off = true;
	float room = -10000, roomHF = 0, roomRolloff = 0; // of everything that goes to the reverb
	float decayTime = 1, decayHFRatio = 1;
	float reflections = -10000, reflectionsDelay = 0;
	float reverb = -10000, reverbDelay = 0;
	float diffusion = 100, density = 100; // percent
	float hfReference = 5000, roomLF = 0, lfReference = 250;
};

class AudioChannelEvents {
public:
	virtual void OnEnd() = 0; // also when the channel is stopped by destroying it
	virtual void OnVirtual(bool nowVirtual) = 0;
protected:
	~AudioChannelEvents() = default;
};

// One playing instance of a sound. Destroying it stops playback. After the end all calls are ignored.
class AudioChannel {
public:
	virtual ~AudioChannel() = default;
	virtual void SetEvents(AudioChannelEvents *events) = 0; // must outlive the channel
	virtual void SetPaused(bool paused) = 0;
	virtual bool IsPaused() const = 0;
	virtual bool IsVirtual() const = 0; // not mixed because it is inaudible
	virtual void StartAt(uint64_t mixClock) = 0; // see AudioDevice::GetNextMixClock
	virtual void StopAt(uint64_t mixClock) = 0; // ends there, to the sample. 0 for never
	virtual void SetVolume(float volume) = 0;
	virtual void SetSpeakerMix(float frontLeft, float frontRight, float center, float lfe,
		float backLeft, float backRight, float sideLeft, float sideRight) = 0;
	virtual void SetPositional(bool positional) = 0; // 3D or plain 2D
	virtual void SetPosition(float x, float y, float z) = 0; // relative to the listener
	virtual void SetOcclusion(float direct, float reverb) = 0; // 0 is not occluded
	virtual void SetPitch(float ratio) = 0; // times the rate of the sound
	virtual void SetReverb(bool audible) = 0; // whether it is heard in the reverb. It is, unless told otherwise
	virtual bool GetTime(uint32_t& position, uint32_t& length) const = 0; // in milliseconds, false if unknown
};

class AudioDevice {
public:
	static constexpr uint32_t mixClockRate = 48000; // ticks per second

	virtual ~AudioDevice() = default;
	virtual std::unique_ptr<AudioSound> CreateSound(const AudioSoundDesc& desc) = 0; // null on failure
	// Starts paused. Null if there is no sound or no free channel.
	virtual std::unique_ptr<AudioChannel> Play(AudioSound *sound) = 0;
	virtual void PlayOnce(AudioSound *sound) = 0;
	virtual uint64_t GetNextMixClock() const = 0; // the first time that has not been mixed yet
	virtual void SetReverb(const AudioReverb& reverb) = 0; // off at first
	virtual void Update() = 0; // delivers events
};

extern AudioDevice *gAudioDevice; // assigned in SND_Init

// Without output no hardware is used. Time then advances by 1024 frames of 48000 Hz per Update, and
// what is mixed goes to the WAV file recording, if given. Recording requires output to be false.

// The bundled FMOD Ex, the reference. x86 only. Exits on failure.
std::unique_ptr<AudioDevice> CreateFmodAudioDevice(bool output = true, const char *recording = nullptr);

// Mixes like the bundled FMOD Ex. Null if there is no usable output.
std::unique_ptr<AudioDevice> CreateMiniaudioDevice(bool output = true, const char *recording = nullptr);

// Plays nothing and does not read the sounds, so their length is unknown. Sounds end at the first
// Update after they are started. Those with a loopEnd go on until they are stopped, or until the first
// Update after StopAt.
std::unique_ptr<AudioDevice> CreateSilentAudioDevice();

}
