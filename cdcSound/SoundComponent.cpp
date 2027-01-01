#include <algorithm>
#include <utility>
#include "SoundComponent.h"
#include "SoundPlex.h"

namespace cdc {

SoundComponent::~SoundComponent() { // 0x5F11D0
	for (auto *sounds : {&listed, &others})
		for (auto& sound : *sounds)
			if (sound.IsHeard())
				sound.handle->End(k4);
}

SoundHandle SoundComponent::StartAt(dtp::SoundPlex *sound, const Vector& position) {
	SoundHandle handle = SOUND_StartPaused(sound, 0.f); // TODO: it starts at once
	if (handle.isSet() && *handle) {
		handle->SetPosition(position);
		handle->controls3d.playbackType = 0x101; // 3D
	}
	return handle;
}

void SoundComponent::Play(dtp::SoundPlex *sound, int16_t marker, bool follows, const Place& place) {
	if (!sound)
		return;
	Playing playing {StartAt(sound, place(marker)), marker};
	if (follows && playing.IsHeard())
		others.push_back(std::move(playing));
}

void SoundComponent::Start(const dtp::ObjectBaseData::SoundHandle *list, uint32_t count, uint32_t index, const Place& place) {
	if (!list || index >= count)
		return;
	if (index >= listed.size())
		listed.resize(index + 1);
	auto& playing = listed[index];
	const uint8_t whileEnding = uint8_t(list[index].word6); // 0 cuts the old one, 1 and 2 let it end, others wait for it
	if (playing.IsHeard()) {
		if (!playing.isEnding || whileEnding > 2)
			return;
		if (whileEnding == 0)
			playing.handle->End(k6);
	}
	const int16_t marker = int16_t(list[index].word4);
	playing = Playing {list[index].m_plex ? StartAt(list[index].m_plex, place(marker)) : SoundHandle(), marker};
}

void SoundComponent::End(uint32_t index, uint32_t type) {
	if (index >= listed.size() || !listed[index].IsHeard() || type > k6)
		return;
	listed[index].isEnding = true;
	listed[index].handle->End(EndType(type));
}

void SoundComponent::Update(const Place& place) {
	others.erase(std::remove_if(others.begin(), others.end(), [](const Playing& sound) { return !sound.IsHeard(); }), others.end());
	for (auto *sounds : {&listed, &others})
		for (auto& sound : *sounds)
			if (sound.IsHeard())
				sound.handle->SetPosition(place(sound.marker));
}

}
