#pragma once
#include "cdc/dtp/soundplex.h"
#include "SoundPlex.h"

namespace cdc {

class SoundPlexAssignment : public SoundPlexSingleChild {
public:
	SoundPlexAssignment(
		dtp::SoundPlex::Assignment *data,
		Controls *controls,
		Controls3d *controls3d,
		SoundOwner *owner);

	SoundPlex *Update(float) override;
	void End(EndType) override;

private:
	const float m_volume, m_pitch, m_reverb; // of 1C
	const uint32_t m_group;
	Controls m_ownControls; // 0 of 24, what the sound below gets
	Controls3d m_ownControls3d; // 20 of 24

	void Combine();
};

}
