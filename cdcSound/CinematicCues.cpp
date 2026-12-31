#include "CinematicCues.h"
#include <algorithm>
#include <cstring>
#include "cdcResource/GraphReader.h"

namespace cdc {

// Two floats and two words, and then rows until the kind 0xFFFF. A row has the kind, the frame, the id of
// an instance, a bone of it, and as many words as the upper four bits of the kind say.
bool CinematicCues::Read(const SectionRecord& record, uintptr_t address, uint32_t size) { // 0x604D70
	enum : uint16_t { End = 0xFFFF, What = 3, Sound = 0, Off = 4, Variant = 0xC00 };
	const GraphReader reader {record, address, size};
	cues.clear();
	next = 0;
	others = 0;
	for (uint32_t at = 0x10;;) {
		SharedBlock row;
		uint16_t kind, frame;
		if (!reader.open(row, address + at, 1, 4))
			return false;
		std::memcpy(&kind, row.start, 2);
		std::memcpy(&frame, row.start + 2, 2);
		if (kind == End)
			break;
		const uint32_t bytes = 12 + (kind >> 12) * 4;
		if (!reader.open(row, address + at, 1, bytes))
			return false;
		at += bytes;
		if (kind & (Off | Variant)) // retail leaves them out as well
			continue;
		if ((kind & What) != Sound) {
			others++;
			continue;
		}
		CinematicCue cue {frame, row.raw(4), false, nullptr};
		uintptr_t sound;
		SharedBlock plex;
		if (bytes < 20 || !row.follow(16, sound))
			return false;
		cue.isInPlace = row.start[13] != 0;
		if (!sound)
			continue;
		if (!reader.open(plex, sound, 1, 8))
			return false;
		if (!record.nativeStorage())
			cue.sound = reinterpret_cast<dtp::SoundPlex*>(sound);
		else if (!sounds.convert(record, sound, cue.sound))
			return false;
		cues.push_back(cue);
	}
	std::stable_sort(cues.begin(), cues.end(), [](auto& a, auto& b) { return a.frame < b.frame; });
	return true;
}

}
