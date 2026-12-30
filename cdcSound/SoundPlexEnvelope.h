#pragma once
#include "SoundPlex.h"

namespace cdc {

class SoundPlexEnvelope : public SoundPlexSingleChild {
public:
	SoundPlexEnvelope(
		void *data,
		Controls *controls,
		Controls3d *controls3d,
		SoundOwner *owner)
	:
		SoundPlexSingleChild(controls, controls3d, owner)
	{
		// TODO
	}

	SoundPlex *Update(float) override { /*TODO*/ delete this; return nullptr; }
	void End(EndType) override { /*TODO*/ }
};

}
