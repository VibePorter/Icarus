#include <algorithm>
#include <random>
#include "SoundPlexAssignment.h"

namespace cdc {

static float vary(float value, float variation) { // 0x5F00E0
	if (variation == 0.f)
		return value;
	static std::minstd_rand generator{std::random_device{}()};
	return std::max(0.f, value + variation * std::uniform_real_distribution<float>(-1.f, 1.f)(generator));
}

SoundPlexAssignment::SoundPlexAssignment(
	dtp::SoundPlex::Assignment *data,
	Controls *controls,
	Controls3d *controls3d,
	SoundOwner *owner)
:
	SoundPlexSingleChild(controls, controls3d, owner),
	m_volume(vary(data->m_volume, data->m_volumeVariation)),
	m_ownControls(*controls)
{
	Combine();
	// TODO: delay, pitch, reverb, distances, group and how many may play at once
	m_plex = SoundPlexCollection::Create(
		data->m_sound,
		&m_ownControls,
		controls3d /*TODO*/,
		m_owner);
}

// What is above can change at any time. 0x5F29F0 TODO: pitch, which adds up, and reverb
void SoundPlexAssignment::Combine() {
	m_ownControls.volume = m_controls->volume * m_volume;
	m_ownControls.flags = m_controls->flags;
}

SoundPlex *SoundPlexAssignment::Update(float time) {
	Combine();
	// TODO

	if (m_plex)
		m_plex = m_plex->Update(time);

	if (m_plex) {
		m_state = m_plex->m_state;
		return this;

	} else {
		delete this; // SoundPlexSingleChild::~SoundPlexSingleChild will free m_plex
		return nullptr;
	}
}

void SoundPlexAssignment::End(EndType end) {
	// TODO
	if (m_plex)
		m_plex->End(end);
}

}