#pragma once
#include <cstdint>
#include "cdcScene/cdcSceneCookdata.h"

namespace dtp {

// The layout is the serialized one on x86 only. Elsewhere cdcWorld/LevelConvert.h fills it.
struct Intro {
	float rotation[4];
	float position[4];
	float scale[4];
	uint16_t objectListIndex;
	uint16_t word32;
	uint8_t padding1[4];
	uint32_t uniqueID;
	uint32_t field3C;
		// 0x40: ObjectStreamingCallback has increased the referenced object's refcount
	uint8_t field40;
	uint8_t field41;
	uint8_t flags;
	uint8_t field43;
	void *extraData1; // 44
	uint32_t field48;
	uint16_t stridx_name; // 4C, of an uber object, zero for none. 0x704940
	uint16_t field4E;
	uint32_t m_scriptTypeID; // 50
	uint32_t field54;
	uint32_t field58_extraData2;
	cdc::CellStreamGroupData *sceneCellIdent; // 5C
	char field_60[16];
};

static_assert(sizeof(void*) != 4 || sizeof(Intro) == 0x70);

}
