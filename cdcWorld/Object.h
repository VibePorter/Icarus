#pragma once
#include <cstdint>
#include "cdc/dtp/animation.h"
#include "cdc/dtp/objectbasedata.h"
#include "cdcWorld/cdcWorldTypes.h"

namespace dtp { struct ModularHuman; }

namespace cdc {

struct BoneSet;
struct CharacterData;

// On x86 this overlays the serialized payload. In native builds ObjectSection
// converts the payload field by field (offsets below are the serialized ones).
struct Object {
	// many of these fields are populated from dtpData by ObjectSection::construct
	dtp::ObjectBaseData *dtpData;
	uint16_t *punsigned4;
	uint32_t dword8;
	uint32_t dwordC;
	uint32_t dword10;
	uint32_t dword14; // own object list id
	const CharacterData *character; // 18, the same. Null if this is not a person or the player
	const BoneSet *const *boneSets; // 1C, set by ObjectSection. Null, or a table for AnimGraph_BoneSet
	uint16_t word20;
	uint8_t f22[10];
	uint32_t dword2C;
	uint32_t dword30;
	uint16_t word34;
	uint16_t numModels;
	uint16_t numAnims; // 38
	uint16_t numPatterns; // 3A
	uint16_t word3C;
	uint8_t f3E[2];
	dtp::Model **models;
	dtp::AnimEntry *animations; // 44
	uint32_t patterns; // 48
	uint32_t dword4C;
	uint32_t dword50;
	dtp::ObjectBaseData *dtpDataCopy; // 54
	void *data; // 58
	char *name; // 5C
	uint32_t dword60;
	uint16_t word64;
	uint16_t word66;
	uint16_t word68;
	uint16_t word6A;
	uint32_t dword6C_lod1_distance_maybe;
	uint32_t dword70_lod2_distance_maybe;
	uint8_t byte74_lod1_model_selector_maybe;
	uint8_t byte75_lod2_model_selector_maybe;
	uint16_t trackerID;
	uint32_t dword78;
	uint32_t dword7C;
	uint32_t dword80;
	uint32_t dword84;
	uint32_t dword88;
#ifdef ICARUS_NATIVE_RESOURCES
	dtp::ModularHuman *modularHuman;
	uint32_t startupEventBytes;
#endif
};

#ifndef ICARUS_NATIVE_RESOURCES
static_assert(sizeof(Object) == 0x8C);
#endif

}
