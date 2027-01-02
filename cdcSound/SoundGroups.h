#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include "AudioDevice.h"
#include "AudioMix.h"
#include "cdc/dtp/soundgroup.h"

namespace cdc {

struct SectionRecord;

// Every sound belongs to a group, and every group except the first to another one. What a group has
// applies to all below it: volumes multiply, pitches add up, and one that is paused pauses them.
// The table comes from globalsoundinfo.drm. Without it every sound is as loud as its own controls say,
// and the options work by the AudioBus.
class SoundGroups {
public:
	using Controls = dtp::SoundGroup::Controls;
	enum Control { kVolume, kPitch, kFilter, kReverb };
	static constexpr float minFilter = 10.f, maxFilter = 22000.f;
	static constexpr uint32_t maxGroups = 1024, maxPresets = 1024;

	// `record` is null for data whose pointers are patched in place. Changes nothing if the data is malformed
	bool Load(const SectionRecord *record, uintptr_t address);
	void Clear();
	bool IsLoaded() const { return !m_groups.empty(); }
	uint32_t Count() const { return uint32_t(m_groups.size()); }

	// The group of a sound that asks for `group`. Zero and -1 stand for none
	uint32_t Resolve(uint32_t group, AudioBus bus = AudioBus::Effects) const;
	bool IsWithin(uint32_t group, uint32_t ancestor) const; // 0x5F22F0
	Controls Total(uint32_t group) const;

	// Of the group itself. Calls with a group that does not exist are ignored
	float Get(uint32_t group, Control control) const;
	void Fade(uint32_t group, Control control, float to, float seconds); // at the next update if `seconds` is 0
	void Change(uint32_t group, Control control, float by, float seconds);
	void Pause(uint32_t group, bool paused);
	void SetOption(AudioBus bus, float volume); // of the menu. Scripts and levels leave these groups alone
	void Update(float seconds); // 0x5F23F0
	void Reset(); // at the start of a level, 0x5F0620

	const AudioReverb *Preset(uint32_t index) const { return index < m_presets.size() ? &m_presets[index] : nullptr; }

private:
	struct Running { float to = 0, left = 0; bool active = false; };
	struct Group {
		Controls own, authored;
		uint32_t parent; // none if it is the group itself
		Running fades[4];
	};
	std::vector<Group> m_groups;
	std::vector<AudioReverb> m_presets;
	uint32_t m_options[3][3] {}; // by AudioBus
	uint32_t m_music = 0, m_default = 0;
	bool Keeps(uint32_t group) const;
};

extern SoundGroups gSoundGroups;

AudioReverb ReadReverb(const void *words); // 15 of them, as in presets and in scripts
void SOUND_SetReverb(const AudioReverb& reverb); // 0x5EFEF0, in Sound.cpp

inline float PitchRatio(float semitones) { return std::pow(2.f, std::clamp(semitones, -60.f, 60.f) / 12.f); } // 0x5F0140

}
