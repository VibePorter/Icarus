#pragma once
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>
#include "game/dtp/objecttypes/globaldatabase.h"
#include "game/dtp/objecttypes/globalloading.h"
#include "game/dtp/objecttypes/globalplayerinfo.h"
#include "postprocessing/VarPassTexConvert.h"

namespace cdc {
	struct ObjectTracker;
	class ResolveObject;
	struct SectionRecord;
}

// The data of the objects that the game loads at startup. On x86 it is used in place, in native
// builds it is converted once. Either way it belongs to the resource of the object. These return
// null if the object is missing or malformed, after a message.
GlobalDatabase *getGlobalDatabase(cdc::ObjectTracker *tracker);
GlobalPlayerInfo *getGlobalPlayerInfo(cdc::ObjectTracker *tracker);
void loadSoundGroups(cdc::ObjectTracker *tracker); // into gSoundGroups. Without it all groups are equal

// Script types from the data of "generalbank", whose other members are not known yet
struct DefaultScripts {
	uint32_t instance = 0;
	uint32_t unit = 0;
	uint32_t globals = 0; // of the object with the variables of the game
};
DefaultScripts getDefaultScripts(cdc::ObjectTracker *generalBank); // zeros if it is missing or malformed
// The script type that creates controllers, which the tune data of "globalscripting" begins with. 0 as above
uint32_t getControllerFactory(cdc::ObjectTracker *globalScripting);

struct GlobalLoadingData {
	GlobalLoading *loading = nullptr;
	dtp::PPVarPassTexBlobs *effects = nullptr; // a DTP section of the same file
};
GlobalLoadingData getGlobalLoading(cdc::ResolveObject *resolveObject);

// Native copies of the serialized structures. Strings and arrays without pointers stay in the
// payload, which must outlive them.
struct NativeGlobalDatabase {
	GlobalDatabase data{};
	std::vector<GoalDesc> goals;
	std::vector<ScaleformString> scaleformStrings;
	std::vector<const char*> barkEvents;
	std::vector<dtp::LookAtRule> lookAtRules;
	std::vector<BarkFact> facts;
	std::vector<Faction> factions;
};
struct NativeGlobalPlayerInfo {
	GlobalPlayerInfo data{};
	UpgradeInfo upgradeInfo{};
	std::vector<uint32_t> augmentations;
};
struct NativeGlobalLoading {
	GlobalLoading data{};
	std::vector<cdc::IMaterial*> marks;
	std::unordered_map<uintptr_t, dtp::PPActiveSet> activeSets; // by serialized address, shared ones stay shared
	std::unique_ptr<cdc::NativeVarPassTex> effects; // set by getGlobalLoading
};

std::unique_ptr<NativeGlobalDatabase> convertGlobalDatabase(const cdc::SectionRecord& record, uintptr_t address);
std::unique_ptr<NativeGlobalPlayerInfo> convertGlobalPlayerInfo(const cdc::SectionRecord& record, uintptr_t address);
std::unique_ptr<NativeGlobalLoading> convertGlobalLoading(const cdc::SectionRecord& record, uintptr_t address);
