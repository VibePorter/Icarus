#pragma once
#include <cstdint>
#include <memory>
#include <vector>
#include "cdc/dtp/objectproperties/sfxmarker.h"

namespace cdc {

class NativeSounds;
struct SectionRecord;

// Marker with native pointers. Lists of sound indices stay in the payload, which must outlive this.
struct NativeSfxMarker {
	dtp::sfxmarker marker {};
	std::vector<dtp::SoundPlex*> soundData;
	std::vector<dtp::sfxmarker::Trigger> triggers;

	NativeSfxMarker() = default;
	NativeSfxMarker(const NativeSfxMarker&) = delete;
	NativeSfxMarker& operator=(const NativeSfxMarker&) = delete;
};

// Converts the serialized marker at `address`, see ADMD::m_ppSfxMarkers. Its sounds are
// added to `sounds`. Returns null if a block leaves its section or a trigger names a sound
// that the marker does not have.
std::unique_ptr<NativeSfxMarker> convertSfxMarker(const SectionRecord& record, uintptr_t address, NativeSounds& sounds);

}
