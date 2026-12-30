#pragma once
#include <cstdint>
#include "cdcAnim/FaceFx.h"
#include "game/Actor/Barks.h"

namespace cdc {

struct SectionRecord;

// What the object of a person has beside its animations. Owned on both widths, nothing points into
// the payload.
struct CharacterData {
	FaceActor face; // without bones if there is none
	BarkTable barks;
};

// From the base data of an object, which has a face at +0xB8. True without one, false if it is malformed
bool readFace(const SectionRecord& record, uintptr_t base, FaceActor& out);
// From its tune data. True and empty if that is not of a person, false and empty if it is malformed
bool readBarks(const SectionRecord& record, uintptr_t tuneData, BarkTable& out);

}
