#pragma once
#include "cdcSound.h"
#include "cdcSys/RCObject.h"
#include "Speech.h"

namespace dtp { struct SoundPlex; }

namespace cdc {

class SoundPlex;
class Vector;

class SoundOwner : public RCObject, protected SoundTypes {
public:
	SoundPlex *plex; // 8
	dtp::SoundPlex *source = nullptr; // what was started
	std::shared_ptr<Speaker> speaker; // null without, set it right after the start
	Controls controls = {{.volume = 1.f, .pitch = 0.f, .filter = 22000.f, .reverb = 1.f, .flags = 0}}; // 14. Bit 0 of the flags is paused.
	Controls3d controls3d = {{.playbackType=0}}; // 50

	void SetPosition(Vector pos);
	void End(EndType endType);
};

using SoundHandle = Handle<SoundOwner>;

}
