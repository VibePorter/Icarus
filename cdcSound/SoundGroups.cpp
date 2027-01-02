#include <cstdio>
#include <cstring>
#include "SoundGroups.h"
#include "SoundRooms.h"
#include "cdcResource/SectionBlock.h"

namespace cdc {

SoundGroups gSoundGroups;

static constexpr uint32_t infoBytes = 0x40, groupBytes = 0x9C, defaultCount = 13, reverbBytes = 0x3C, distanceBytes = 0x68;
static constexpr SoundGroups::Controls untouched {1.f, 0.f, SoundGroups::maxFilter, 1.f, 0};

static bool isFinite(const SoundGroups::Controls& c) {
	return std::isfinite(c.volume) && std::isfinite(c.pitch) && std::isfinite(c.filter) && std::isfinite(c.reverb);
}

bool SoundGroups::Load(const SectionRecord *record, uintptr_t address) {
	SectionReader info(record), groups(record), defaults(record), presets(record), distances(record);
	if (!info.open(address, 1, infoBytes))
		return false;
	const uint32_t count = info.raw(4), numPresets = info.raw(0x38);
	if (!count || count > maxGroups || numPresets > maxPresets ||
		!groups.open(info.follow(8), count, groupBytes) || !defaults.open(info.follow(0x2C), defaultCount, 4) ||
		(numPresets && !presets.open(info.follow(0x3C), numPresets, reverbBytes)))
		return false;

	std::vector<Group> loaded(count);
	for (uint32_t i = 0; i < count; i++) {
		const uint32_t at = i * groupBytes;
		Group& group = loaded[i];
		group.own = untouched;
		group.authored = {groups.real(at + 0x14), groups.real(at + 0x18), groups.real(at + 0x1C), groups.real(at + 0x20), groups.raw(at + 0x24)};
		group.parent = groups.raw(at + 0x70);
		if (group.parent == UINT32_MAX)
			group.parent = i;
		if (group.parent >= count || !isFinite(group.authored))
			return false;
	}
	for (uint32_t i = 0; i < count; i++) { // every chain ends
		uint32_t at = i, steps = 0;
		while (loaded[at].parent != at && steps++ < count)
			at = loaded[at].parent;
		if (steps > count)
			return false;
	}
	uint32_t ids[defaultCount];
	for (uint32_t i = 0; i < defaultCount; i++)
		ids[i] = defaults.raw(i * 4);
	for (uint32_t i : {0, 1, 2, 3, 4, 5, 6, 7, 8})
		if (ids[i] >= count)
			return false;

	if (const uintptr_t at = info.follow(0x30)) {
		SoundDistances to;
		if (!distances.open(at, 1, distanceBytes))
			return false;
		to.radius = distances.real(4), to.nearest = distances.real(8), to.closing = distances.real(0x30);
		if (!(to.radius > 0.f) || !(to.nearest >= 0.f) || !(to.closing >= 0.f) || !std::isfinite(to.radius + to.nearest + to.closing))
			return false;
		std::memcpy(to.volume, distances.start + 0x38, 16);
		std::memcpy(to.direct, distances.start + 0x48, 16);
		std::memcpy(to.reverb, distances.start + 0x58, 16);
		gSoundDistances = to;
	}

	m_groups = std::move(loaded);
	m_presets.clear();
	for (uint32_t i = 0; i < numPresets; i++)
		m_presets.push_back(ReadReverb(presets.start + i * reverbBytes));
	// 0x5EFC10, 0x5EFB70 and 0x5EFCB0. Only the effects have three
	const auto option = [&](AudioBus bus, uint32_t a, uint32_t b, uint32_t c) {
		uint32_t *to = m_options[unsigned(bus)];
		to[0] = ids[a], to[1] = ids[b], to[2] = ids[c];
	};
	option(AudioBus::Music, 0, 1, 1);
	option(AudioBus::Effects, 2, 3, 6);
	option(AudioBus::Dialog, 4, 5, 5);
	m_music = ids[7];
	m_default = ids[8];
	return true;
}

void SoundGroups::Clear() {
	m_groups.clear();
	m_presets.clear();
}

uint32_t SoundGroups::Resolve(uint32_t group, AudioBus bus) const {
	if (group && group < m_groups.size())
		return group;
	return bus == AudioBus::Music ? m_music : m_default;
}

bool SoundGroups::IsWithin(uint32_t group, uint32_t ancestor) const {
	if (group >= m_groups.size())
		return false;
	while (group != ancestor && m_groups[group].parent != group)
		group = m_groups[group].parent;
	return group == ancestor;
}

SoundGroups::Controls SoundGroups::Total(uint32_t group) const {
	Controls total = untouched;
	while (group < m_groups.size()) {
		const Group& g = m_groups[group];
		total.volume *= g.own.volume * g.authored.volume;
		total.pitch += g.own.pitch + g.authored.pitch;
		total.reverb *= g.own.reverb * g.authored.reverb;
		total.flags |= g.own.flags | g.authored.flags;
		if (g.parent == group)
			break;
		group = g.parent;
	}
	return total; // The filter stays open: retail combines it as well, but 0x5F9830 does not apply it
}

static float& pick(SoundGroups::Controls& controls, SoundGroups::Control control) {
	switch (control) {
	case SoundGroups::kPitch: return controls.pitch;
	case SoundGroups::kFilter: return controls.filter;
	case SoundGroups::kReverb: return controls.reverb;
	default: return controls.volume;
	}
}

float SoundGroups::Get(uint32_t group, Control control) const {
	Controls own = group < m_groups.size() ? m_groups[group].own : untouched;
	return pick(own, control);
}

void SoundGroups::Fade(uint32_t group, Control control, float to, float seconds) { // 0x5F24B0, 0x5F24F0, 0x5F2970, 0x5F2530
	if (group >= m_groups.size() || !std::isfinite(to) || !std::isfinite(seconds))
		return;
	if (control == kFilter)
		to = std::clamp(to, minFilter, maxFilter);
	m_groups[group].fades[control] = {to, seconds, true};
}

void SoundGroups::Change(uint32_t group, Control control, float by, float seconds) { // 0x5F25D0, without limits
	if (group >= m_groups.size() || !std::isfinite(by) || !std::isfinite(seconds))
		return;
	m_groups[group].fades[control] = {Get(group, control) + by, seconds, true};
}

void SoundGroups::Pause(uint32_t group, bool paused) { // 0x5F2600
	if (group < m_groups.size())
		m_groups[group].own.flags = (m_groups[group].own.flags & ~1u) | paused;
}

void SoundGroups::SetOption(AudioBus bus, float volume) {
	for (uint32_t group : m_options[unsigned(bus)])
		if (group < m_groups.size() && std::isfinite(volume))
			m_groups[group].own.volume = std::clamp(volume, 0.f, 1.f);
}

// One step of a fade, 0x5F86A0. The first is the value, the second what is left of the time
static bool step(float& value, float to, float& left, float seconds) {
	if (left > 0)
		value += (to - value) * (seconds / left);
	left -= seconds;
	if (left > 0)
		return true;
	value = to;
	return false;
}

void SoundGroups::Update(float seconds) {
	for (Group& group : m_groups)
		for (Control control : {kVolume, kPitch, kFilter, kReverb}) {
			Running& fade = group.fades[control];
			if (fade.active)
				fade.active = step(pick(group.own, control), fade.to, fade.left, seconds);
		}
}

bool SoundGroups::Keeps(uint32_t group) const {
	for (auto& option : m_options)
		if (group == option[0] || group == option[1] || group == option[2])
			return true;
	return false;
}

void SoundGroups::Reset() {
	for (uint32_t i = 0; i < m_groups.size(); i++) {
		for (Running& fade : m_groups[i].fades)
			fade = {};
		if (!Keeps(i))
			m_groups[i].own = untouched;
	}
}

AudioReverb ReadReverb(const void *words) {
	AudioReverb reverb;
	float v[15];
	std::memcpy(v, words, sizeof(v));
	reverb.off = *static_cast<const uint8_t*>(words) != 0;
	for (int i = 1; i < 15; i++)
		if (!std::isfinite(v[i]))
			return {};
	reverb.room = v[1];
	reverb.roomHF = v[2];
	reverb.roomRolloff = v[3];
	reverb.decayTime = v[4];
	reverb.decayHFRatio = v[5];
	reverb.reflections = v[6];
	reverb.reflectionsDelay = v[7];
	reverb.reverb = v[8];
	reverb.reverbDelay = v[9];
	reverb.diffusion = v[10];
	reverb.density = v[11];
	reverb.hfReference = v[12];
	reverb.roomLF = v[13];
	reverb.lfReference = v[14];
	return reverb;
}

}
