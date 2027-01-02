#include "SoundPlexWave.h"
#include "Voice.h"
#include "cdcResource/ResolveSection.h"
#include "cdcResource/WaveSection.h"

namespace cdc {

SoundPlexWave::SoundPlexWave(
	dtp::SoundPlex::Wave *data,
	Controls *controls,
	Controls3d *controls3d,
	SoundOwner *owner)
:
	SoundPlex(controls, controls3d, owner)
{
	Wave *wave = ((WaveSection*)g_resolveSections[6])->WaveFind(data->m_id);
	if (wave && wave->sample) {	
		// TODO
		m_voice = Voice::s_voiceCollection.Create(wave->sample);
		// TODO
		if (m_voice) { // there can be too many
			static_cast<VoiceImpl*>(m_voice)->SetControls(controls, controls3d);
			static_cast<VoiceImpl*>(m_voice)->group = controls3d ? controls3d->group : 0;
		}
	}
	m_state &= ~0x1D;
	m_state |=  0x02;
	if (!m_voice) {
		m_state &= ~0xA;
		m_state |=  0x5;
	}
}

SoundPlexWave::~SoundPlexWave() {
	// TODO
	if (m_voice)
		delete m_voice;
}

SoundPlex *SoundPlexWave::Update(float time) {
	// TODO
	if (auto voice = static_cast<VoiceImpl*>(m_voice)) {
		if (voice->m_bStoppedFMOD) {
			delete voice;
			m_voice = nullptr;
		}
	}
	if (m_voice) {
		m_state &= ~0x10;
		if ((m_state & 0xF) == 2 && !(m_controls->flags & 1)) { // not paused
			m_state &= ~0xC;
			m_state |=  0x3;
		}
		return this;
	} else {
		delete this;
		return nullptr;
	}
}

void SoundPlexWave::End(SoundPlexWave::EndType end) {
	if (m_voice) {
		switch (end) {
		case k0:
		case k2:
		case k3:
			// a wave that is already playing finishes by itself
			if ((m_state & 0xF) != 2)
				return;
			[[fallthrough]];
		case k1:
		case k4:
		case k5:
		case k6:
			delete static_cast<VoiceImpl*>(m_voice); // call VoiceImpl::~VoiceImpl
			m_voice = nullptr;
		default:
			return;
		}
	}
}

}
