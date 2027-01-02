#pragma once
#include <cstdint>
#include "cdc/dtp/admd.h"
#include "cdcNative/game/NsUnit.h"
#include "cdcScene/cdcScene.h"
#include "Terrain.h"

namespace dtp { struct UnitData; }

namespace cdc {

struct CellGroupData;
class ResolveObject;

// The layout is the serialized one on x86 only. Elsewhere LevelConvert.h fills it.
struct Level { // UnitBlob
	Terrain *terrain; // 0
	float float4; // waterZLevel
	uint32_t dword8_deref2C; // worldName
	uint32_t dwordC; // SignalIDList
	uint32_t version; // 10
	uint32_t dword14;
	int32_t streamUnitID; // 18
	uint32_t dword1C;
	const void *navMesh; // 20, see cdcCollide/NavMesh.h
	const void *navMeshEnd; // 24, a word before the end of its section
	const void *soundRooms; // 28, of the payload on all platforms, see cdcSound/SoundRooms.h
	dtp::UnitData *unitData; // 2C
	dtp::ADMD *admdData; // 30
	uint32_t dword34; // unused?
	uint32_t dword38; // unused?
	uint32_t dword3C; // unused?
	float origin[4]; // 40, place of the collision meshes. Retail can move a loaded level to another one (0x4B6E20)
	CellGroupData *pSceneData; // 50
};

static_assert(sizeof(void*) != 4 || sizeof(Level) == 0x54);

}

struct StreamUnit {
	// Values of `used`. Retail has 1 while a level is loading and 2 afterwards, here it is 1 for both and `level` tells
	static constexpr uint8_t Loaded = 1;
	bool IsLoaded() const { return used == Loaded && level; }

	uint32_t StreamUnitID; // 0
	uint32_t scenarioId; // 4, zero if the unit does not belong to a scenario
	uint8_t used; // 8
	bool hidden; // 9, the objects of a scenario that did not start wait
	cdc::Level *level; // C
	uint8_t name[128]; // 10
	cdc::ResolveObject *resolveObject_streamGroup; // 90
	cdc::ResolveObject *resolveObject; // 98
	cdc::GCPtr<NsUnit> scriptObject; // CC, null if the unit has no script
	cdc::ISceneCellGroup *sceneCellGroup; // D4
	StreamUnit *coreUnit; // D8, the level that the unit of a scenario was added to
	bool introduced; // whether a scenario's objects were added

	int introShowRange[2] = {0, 99999};
	int imfShowRange[2] = {0, 0};
};
