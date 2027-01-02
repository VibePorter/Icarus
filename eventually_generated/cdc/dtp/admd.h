#pragma once
#include "cdc/dtp/objectproperties/intro.h"

class BlobXXX;
class UnitBlobSignal;

namespace dtp {

struct IMFRef;
struct CoverPoint;
struct Markup;
struct WaypointSet;
struct sfxmarker;

// The layout is the serialized one on x86 only. Elsewhere cdcWorld/LevelConvert.h fills it.
struct ADMD {
	uint32_t numLightTable4;
	uint32_t lightTable4;
	uint32_t dword8;
	uint32_t numLightTable10;
	uint32_t lightTable10;
	uint32_t numObjects;
	Intro *objects; // 18
	uint32_t smallerObjects;
	uint32_t numSmallerObjects;
	uint32_t numMarkups; // 24
	const Markup *const *markups; // 28, see game/dtp/markup.h
	uint32_t dword2C;
	uint32_t dword30;
	uint32_t dword34;
	uint32_t dword38;
	uint32_t dword3C;
	uint32_t dword40;
	uint32_t dword44;
	uint32_t num_signals;
	UnitBlobSignal *signals;
	uint32_t dword50;
	uint32_t dword54;
	uint32_t m_SfxMarkerCount; // 58
	sfxmarker **m_ppSfxMarkers; // 5C
	sfxmarker *SfxMarkers; // 60
	uint32_t dword64;
	uint32_t dword68;
	uint32_t numWaypointSets; // 6C
	const WaypointSet *waypointSets; // 70, see game/dtp/waypoint.h
	uint32_t dword74;
	uint32_t dword78;
	uint32_t dword7C;
	uint32_t dword80;
	uint32_t dword84;
	uint32_t dword88;
	uint32_t dword8C;
	uint32_t dword90;
	uint32_t dword94;
	uint32_t dword98;
	uint32_t dword9C;
	uint32_t dwordA0;
	uint32_t numIMFRefs;
	IMFRef *imfrefs;
	uint32_t dwordAC;
	uint32_t unknownB0[22];
	uint32_t numCoverPoints; // 108
	const CoverPoint *coverPoints; // 10C, see game/dtp/coverpoint.h
};

static_assert(sizeof(void*) != 4 || sizeof(ADMD) == 0x110);

}
