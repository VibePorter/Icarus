#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>
#include "SoundConvert.h"

namespace cdc {

// What sounds in a cinematic besides its own stream: above all the voices, but also steps and clothes.
// The first word of the root of its resource is the id of this list.
struct CinematicCue {
	uint16_t frame = 0;
	uint32_t object = 0; // id of the instance
	bool isInPlace = false; // it comes from there, or else from nowhere
	dtp::SoundPlex *sound = nullptr;
};

class CinematicCues {
	NativeSounds sounds;
	std::vector<CinematicCue> cues; // by frame
	size_t next = 0;
public:
	uint32_t others = 0; // effects and more, which are not read

	// `address` is the payload with `size` bytes, which must outlive this. False if it is malformed
	bool Read(const SectionRecord& record, uintptr_t address, uint32_t size);
	// The next one up to this frame, or null
	const CinematicCue *Next(uint32_t frame) { return next < cues.size() && cues[next].frame <= frame ? &cues[next++] : nullptr; }
	size_t Count() const { return cues.size(); }
};

}
