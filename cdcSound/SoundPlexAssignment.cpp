#include <algorithm>
#include <random>
#include "SoundPlexAssignment.h"

namespace cdc {

static float spread(float variation) {
	static std::minstd_rand generator{std::random_device{}()};
	return variation * std::uniform_real_distribution<float>(-1.f, 1.f)(generator);
}

static float vary(float value, float variation) { // 0x5F00E0
	return variation == 0.f ? value : std::max(0.f, value + spread(variation));
}

static float varyPitch(float value, float variation) { // 0x5F0060
	return variation == 0.f ? value : std::clamp(value + spread(variation), -60.f, 59.996f);
}

SoundPlexAssignment::SoundPlexAssignment(
	dtp::SoundPlex::Assignment *data,
	Controls *controls,
	Controls3d *controls3d,
	SoundOwner *owner)
:
	SoundPlexSingleChild(controls, controls3d, owner),
	m_volume(vary(data->m_volume, data->m_volumeVariation)),
	m_pitch(varyPitch(data->m_pitch, data->m_pitchVariation)),
	m_reverb(data->m_reverb),
	m_group(data->m_group),
	m_ownControls(*controls),
	m_ownControls3d()
{
	Combine();
	// TODO: delay, end, distances, way of playing and how many may play at once
	m_plex = SoundPlexCollection::Create(
		data->m_sound,
		&m_ownControls,
		&m_ownControls3d,
		m_owner);
}

// What is above can change at any time. 0x5F29F0
void SoundPlexAssignment::Combine() {
	m_ownControls.volume = m_controls->volume * m_volume;
	m_ownControls.pitch = m_controls->pitch + m_pitch;
	m_ownControls.reverb = m_controls->reverb * m_reverb;
	m_ownControls.flags = m_controls->flags;
	if (m_controls3d)
		m_ownControls3d = *m_controls3d;
	if (m_group && m_group != UINT32_MAX)
		m_ownControls3d.group = m_group;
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