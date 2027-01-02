#pragma once
#include <cstdint>
#include "cdcAnim/FaceFx.h"
#include "cdcAnim/RagdollRig.h"
#include "game/Actor/Barks.h"
#include "game/Actor/BodyParts.h"
#include "game/Actor/HealthSystem.h"
#include "game/AI/Awareness.h"

namespace cdc {

struct SectionRecord;

// What the object of a person or the player has beside its animations. Owned on both widths, nothing points into
// the payload.
struct CharacterData {
	FaceActor face; // without bones if there is none
	BarkTable barks;
	HealthData health; // no maximum if there is none
	bool otherSex = false; // which of two animations fits. It is set for women
	BodyParts body; // of a person
	SightData sight; // of a person
	StepNoise steps; // of the player
	RagdollRig ragdoll; // authored rigid bodies of a person
};

// From the base data of an object, which has a face at +0xB8. True without one, false if it is malformed
bool readFace(const SectionRecord& record, uintptr_t base, FaceActor& out);
// From its tune data. True and empty if that is not of a person, false and empty if it is malformed
bool readBarks(const SectionRecord& record, uintptr_t tuneData, BarkTable& out);
// The flag of the sex in the tune data (0x650257), false without
bool readSex(const SectionRecord& record, uintptr_t tuneData);
// From both. True and without a maximum if they are not of a person or the player
bool readHealth(const SectionRecord& record, uintptr_t base, uintptr_t tuneData, HealthData& out);
// From both. True and empty if they are not of a person
bool readBodyParts(const SectionRecord& record, uintptr_t base, uintptr_t tuneData, BodyParts& out);
// From the tune data. True and without eyes if that is not of a person
bool readSight(const SectionRecord& record, uintptr_t tuneData, SightData& out);
// From the tune data. True and silent if that is not of the player
bool readSteps(const SectionRecord& record, uintptr_t tuneData, StepNoise& out);
// The resource that contains the tune data begins with the rig table (+0x5C count, +0x60 pointer).
// True and empty if it is not present; false for malformed rig data.
bool readRagdollRig(const SectionRecord& record, uintptr_t tuneData, RagdollRig& out);

}
