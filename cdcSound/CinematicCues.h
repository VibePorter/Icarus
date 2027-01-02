#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>
#include "SoundConvert.h"

namespace cdc {

// What happens in a cinematic besides its movements. Mostly sounds that are not in its own stream: above all the
// voices, but also steps and clothes. It can also call a function of the script of an object, for example to open a door.
// The first word of the root of its resource is the id of this list.
struct CinematicCue {
	uint16_t frame = 0;
	uint32_t object = 0; // id of the instance
	bool isInPlace = false; // it comes from there, or else from nowhere
	dtp::SoundPlex *sound = nullptr; // or null for a call
	uint32_t script = 0; // of a call, the id of the "smartfunction" that does it. `object` is who it is for, or 0
	uint16_t function = 0; // the symbol of the function that a "smartfunction_callfunction" calls
	uint32_t actor = 0; // of a call, the instance of its row
	// For "smartfunction_actor_movement_teleport" the scripts that give the values, or 0
	uint32_t position = 0, rotation = 0;
	uint32_t positionFrom = 0; // the one that gives `position` its own position
};

// The call at this address, which effects of objects have as well. Only the members of calls are set. False if it is malformed.
// On x86 the record can be empty, then nothing is checked
bool CINEMATIC_ReadCall(const SectionRecord& record, uintptr_t address, CinematicCue& call);

class CinematicCues {
	NativeSounds sounds;
	std::vector<CinematicCue> cues; // by frame
	size_t next = 0;
public:
	uint32_t others = 0; // effects that are not read

	// `address` is the payload with `size` bytes, which must outlive this. False if it is malformed
	bool Read(const SectionRecord& record, uintptr_t address, uint32_t size);
	// The next one up to this frame, or null
	const CinematicCue *Next(uint32_t frame) { return next < cues.size() && cues[next].frame <= frame ? &cues[next++] : nullptr; }
	size_t Count() const { return cues.size(); }
};

}
