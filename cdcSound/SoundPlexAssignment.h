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
	const float m_volume; // 0 of 1C
	Controls m_ownControls; // 0 of 24, what the sound below gets

	void Combine();
};

}
