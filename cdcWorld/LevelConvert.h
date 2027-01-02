#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <utility>
#include <vector>
#include "StreamUnit.h"
#include "stream.h"
#include "WaypointConvert.h"
#include "game/dtp/coverpoint.h"
#include "game/dtp/markup.h"
#include "cdc/dtp/objectproperties/imfref.h"
#include "cdc/dtp/postprocessing.h"
#include "cdcCollide/CollisionMesh.h"
#include "cdc/dtp/unitdata.h"
#include "cdcScene/SceneConvert.h"
#include "cdcSound/SfxMarkerConvert.h"
#include "cdcSound/SoundConvert.h"

namespace cdc {

struct SectionRecord;
struct NativeIntroExtraData;

// Level with native pointers. Text, intro data and blocks of unknown layout stay in the
// payloads, which must outlive this. Conversion writes to none of them.
struct NativeLevel {
	Level level {};
	dtp::ADMD admd {};
	dtp::UnitData unitData {};
	const char *masterUnit = nullptr; // the unit of the region, among the neighbours of this one
	std::vector<const char*> cinematics;
	dtp::UnitData::PostProcessing postprocessing {};
	std::vector<dtp::UnitData::Sequencer> sequencers;
	std::vector<dtp::UnitData::LightGroup> lightGroups;
	dtp::PPActiveSet activeSet {};
	Terrain terrain {};
	std::vector<CollisionMesh> meshes; // of the terrain
	std::vector<CollisionMeshInstance> meshInstances;
	std::vector<StreamUnitPortal> portals;
	std::vector<dtp::Intro> intros;
	std::vector<dtp::IMFRef> imfRefs;
	std::vector<std::vector<dtp::IMFRef::MaterialOverride>> materialOverrides;
	NativeSounds sounds; // of the markers
	std::vector<std::unique_ptr<NativeSfxMarker>> markerStorage;
	std::vector<dtp::sfxmarker*> markers;
	std::unique_ptr<NativeCellGroup> cells;
	NativeWaypoints waypoints;
	std::vector<dtp::Markup> markupStorage;
	std::vector<const dtp::Markup*> markups;
	std::map<std::pair<uintptr_t, uint32_t>, std::unique_ptr<NativeIntroExtraData>> introExtraData; // by address and family

	NativeLevel() = default;
	~NativeLevel();
	NativeLevel(const NativeLevel&) = delete;
	NativeLevel& operator=(const NativeLevel&) = delete;

	// Converts the extra data of an intro on first use, because its layout depends on the
	// object. Returns null, and says so once, if it is malformed.
	void *convertIntroExtra(const SectionRecord& record, uintptr_t address, uint32_t family);
};

// Converts the serialized Level at `address`, the root of a unit's DRM. Returns null, and
// says which part is malformed, if a block leaves its section or required data is missing.
std::unique_ptr<NativeLevel> convertLevel(const SectionRecord& record, uintptr_t address);

}
