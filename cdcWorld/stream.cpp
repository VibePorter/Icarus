#include <cctype>
#include <cstdio>
#include <cstring>
#include <functional>
#include <iterator>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "config.h"
#include "SceneLayer.h" // for StreamingCallback
#include "Scenario.h"
#include "stream.h"
#include "StreamUnit.h"
#include "cdcCollide/Walk.h"
#include "cdcFile/FileHelpers.h"
#include "cdcFile/FileSystem.h"
#include "cdcGameShell/cdcGameShell.h" // for LOAD_UnitFileName
#include "cdcObjects/ObjectManager.h" // for readAndParseObjectList
#include "cdcResource/Resolve.h"
#include "cdcResource/ResolveObject.h"
#include "cdcResource/ScriptSection.h"
#include "cdcSound/SoundRooms.h"
#include "cdcScript/NativeScriptType.h"
#include "cdcScript/ScriptManager.h"
#include "cdcSound/sfxmarker.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/InstanceManager.h"
#ifdef ICARUS_NATIVE_RESOURCES
#include "cdcResource/SectionRecord.h"
#include "cdcWorld/IntroExtraDataConvert.h"
#include "cdcWorld/LevelConvert.h"
#endif
#include "cdc/dtp/objectproperties/sfxmarker.h"
#include "cdc/dtp/unitdata.h"
#include "game/SequencerUpdate.h"
#include "game/dtp/objecttypes/globalplayerinfo.h"

#if ENABLE_IMGUI
#include "cdcMath/VectorInlines.h"
#include "cdcScene/SceneCell.h"
#include "../game/Gameloop.h"
#include "../imgui/imgui.h"
#include "../UIActions.h"
#endif

using namespace cdc;

StreamUnit StreamTracker[80] = {};

extern char buildType[16];
extern GlobalPlayerInfo *globalPlayerInfo;

struct ObjListEntry {
	char name[128];
	uint32_t dataOffset; // from the start of the list, set by STREAM_Init
};

struct ObjList {
	uint32_t count;
	ObjListEntry entries[];
};

ObjList *objList;

const char *unitNameById(uint32_t id) {
	if (id < objList->count)
		return objList->entries[id].name;
	else
		return nullptr;
}

static bool isPlayer(uint16_t objectListIndex) {
	if (objectListIndex == 0x12) // player.drm
		return true;
	if (!objectListIndex || !globalPlayerInfo) return false;
	uint32_t numJensens = globalPlayerInfo->numJensens;
	for (auto i=0u; i<numJensens; i++)
		if (globalPlayerInfo->jensens[i] == objectListIndex)
			return true;
	return false;
}

// Levels can have many spawn points. Retail creates the player at the one that the level names,
// or else at the first (0x630223).
static uint32_t wantedSpawnPoint = 0;
void STREAM_SetSpawnPoint(uint32_t id) { wantedSpawnPoint = id; }

static dtp::Intro *findPlayerIntro(const Level& level) {
	auto *admd = level.admdData;
	for (uint32_t i = 0; wantedSpawnPoint && i < admd->numObjects; ++i)
		if (admd->objects[i].uniqueID == wantedSpawnPoint && isPlayer(admd->objects[i].objectListIndex))
			return &admd->objects[i];
	if (level.unitData && uint32_t(level.unitData->startIntro) < admd->numObjects)
		return &admd->objects[level.unitData->startIntro];
	for (uint32_t i = 0; i < admd->numObjects; ++i)
		if (isPlayer(admd->objects[i].objectListIndex)) return &admd->objects[i];
	return nullptr;
}

const dtp::Intro *STREAM_GetSceneSpawn(const StreamUnit& unit) {
	const auto *admd = unit.level->admdData;
	if (const dtp::Intro *intro = findPlayerIntro(*unit.level)) return intro;
	return admd->numObjects ? admd->objects : nullptr;
}

#if ENABLE_IMGUI

static void recommendedPostLoadActions(UIActions& uiact, ObjListEntry& entry) {
	StreamUnit *pUnit = nullptr;
	for (auto &unit : StreamTracker)
		if (unit.used != 0 && strcmp((char*)unit.name, entry.name) == 0) {
			pUnit = &unit;
			break;
		}
	if (!pUnit) {
		ImGui::Text("strange, unit not found");
		return;
	}
	StreamUnit& unit = *pUnit;

	dtp::ADMD *admd = unit.level->admdData;
	Vector3 cameraPos {uiact.getCameraPosition()};

	// [Load static objects (IMF)]
	uint32_t numIMFRefs = admd->numIMFRefs;
	ImGui::BeginDisabled(unit.imfShowRange[1] == numIMFRefs);
	if (ImGui::SmallButton("Load static objects (IMF)"))
		unit.imfShowRange[1] = numIMFRefs;
	ImGui::EndDisabled();

	// Spawnpoint N
	ImGui::SeparatorText("Spawn points");
	for (uint32_t i = 0; i < admd->numObjects; i++) {
		auto *intro = &admd->objects[i];
		if (isPlayer(intro->objectListIndex)) {
			char label[100]; sprintf(label, "%s %i", cdc::objectName(intro->objectListIndex), i);
			Vector spawnPos {
				intro->position[0],
				intro->position[1],
				intro->position[2] + walkStanding.eyes
			};
			bool match = // someone should make an operator== overload
				cameraPos.x == spawnPos.x &&
				cameraPos.y == spawnPos.y &&
				cameraPos.z == spawnPos.z;
			if (ImGui::MenuItem(label, nullptr, match)) {
				uiact.camTeleport(spawnPos, intro->rotation[2]);
			}
		}
	}

	// Cell X
	ImGui::SeparatorText("Cells");
	uint32_t limit = 30;
	if (cdc::CellGroupData *cellGroupData = unit.level->pSceneData) {
		auto *playerCell = static_cast<cdc::SceneCell*>(
			unit.sceneCellGroup->GetCellFromPoint(cameraPos, false));
		uint32_t numCells = cellGroupData->header->numTotalCells;
		for (uint32_t i=0; i < numCells; i++) {
			cdc::CellData *cell = cellGroupData->cells[i];
			bool insideCell = playerCell && playerCell->m_pCellData == cell;
			if (ImGui::MenuItem(cell->pHeader->name, nullptr, insideCell)) {
				float *center = cell->pHeader->vec10;
				Vector p { center[0], center[1], center[2] };
				uiact.camTeleport(p);
			}
			if (limit-- == 0)
				break;
		}
	}
}

static ImGuiTextFilter unitFilter("-preorder,-global_light,");

static void buildUnitsUI(UIActions& uiact, bool main, bool scn) {
	for (uint32_t i = 0; i < objList->count; i++) {
		char *name = objList->entries[i].name;
		if (name[0] == 0)
			continue;
		bool isScn = name[0] == 's' && name[1] == '_';
		if ((isScn ? scn : main) == false)
			continue;
		if (!unitFilter.PassFilter(name))
			continue;
		// ImGui::Text("%s", name);
		char filename[256];
		GameShell::LOAD_UnitFileName(filename, name);
		ImGui::BeginDisabled(getDefaultFileSystem()->FileExists(filename) == false);
		if (ImGui::SmallButton(name)) {
			Gameloop::InitiateLevelLoad(name, nullptr);
			ImGui::OpenPopup(name);
		}
		if (ImGui::BeginPopup(name)) {
			recommendedPostLoadActions(uiact, objList->entries[i]);
			ImGui::EndPopup();
		}
		ImGui::EndDisabled();
	}
}

void buildUnitsUI(UIActions& uiact) {
	static bool splitScenarios = true;
	ImGui::Checkbox("Show scenarios separately", &splitScenarios);
	ImGui::SetNextItemShortcut(ImGuiMod_Ctrl | ImGuiKey_L);
	unitFilter.Draw();
	ImGui::SetItemDefaultFocus();
	if (ImGui::IsWindowAppearing())
		ImGui::SetKeyboardFocusHere(-1);
	if (splitScenarios) {
		buildUnitsUI(uiact, true, false);
		ImGui::Separator();
		buildUnitsUI(uiact, false, true);
	} else {
		buildUnitsUI(uiact, true, true);
	}
}
#else
void buildUnitsUI() {}
#endif

static StreamingCallback *createObjectStreamingCallback();

void STREAM_Init() { // line 582
	// TODO

	// read object names
	readAndParseObjectList();

	// read unit names
	char objListPath[300];
	sprintf(objListPath, "%s\\objlist.dat", buildType);
	if (getDefaultFileSystem()->getSize(objListPath)) {
		objList = (ObjList*) FSHelper_ReadFile(objListPath);
		uint32_t count = objList->count;
		ObjListEntry *entry = objList->entries;
		uint16_t *data = (uint16_t*)&objList->entries[objList->count];
		while (count--) {
			if (entry->name[0] != '\0') {
				entry->dataOffset = uint32_t((char*)data - (char*)objList);
				data += 1 + *data;
			}
			entry++;
		}
	}

	// TODO
	static StreamingCallback *cb = createObjectStreamingCallback();
	SceneLayer::AddStreamingCallback(cb);
}

void STREAM_FreeResources() { // line 976
	for (auto &unit : StreamTracker) {
		if (unit.used == 4) {
			// if (unit.sceneCellGroup)
			//	SceneLayer::StreamUnitDataDumped(unit);
			// StreamDeferredManager::getInstance()->fun1(unit);
			// StreamDeferredManager::getInstance()->fun2(unit);

			gSoundRooms.Remove(unit.StreamUnitID);
			Resolve::Release(unit.resolveObject);
			unit.level = nullptr;
			unit.used = 0;
			unit.StreamUnitID = 0;
			unit.scenarioId = 0;
			// unit.FrameCount_B4 = 0;
			// unit.flagsA = 0;
			unit.hidden = false;
			unit.resolveObject = nullptr;
			// unit.word9A = 0;
			// unit.dword9C = 0;
			unit.coreUnit = nullptr;
		}
	}
}

StreamUnit *STREAM_GetStreamUnitWithID(int32_t id) { // line 1170
	for (auto &unit : StreamTracker)
		if ((unit.used == 1 || unit.used == 2) && unit.StreamUnitID == id)
			return &unit;
	return nullptr;
}

StreamUnit *STREAM_GetStreamUnitWithName(const char *name) { // line 1256
	for (auto &unit : StreamTracker)
		if (unit.used != 0 && unit.used != 4 && strcmp((char const*)unit.name, name) == 0) // HACK: stricmp, really
			return &unit;
	return nullptr;
}

StreamUnit *STREAM_GetAndInitStreamUnitWithID(const char *name, int32_t id) { // couldn't confirm real name
	if (std::strlen(name) >= sizeof(StreamUnit::name)) return nullptr;
	StreamUnit *unit = StreamTracker;
	while (unit < std::end(StreamTracker) && unit->used)
		unit++;
	if (unit == std::end(StreamTracker))
		return nullptr;

	unit->used = StreamUnit::Loaded; // as soon as `level` is there
	strcpy((char*)unit->name, name);
	unit->StreamUnitID = id; // might be a dummy ID, put proper ID in STREAM_LoadLevelReturn
	// unit->wordA = 0;
	// unit->word240 = 0;
	unit->scenarioId = 0;
	// unit->dwordB4 = 0;
	unit->hidden = false;
	unit->introduced = false;
	// unit->dword9C = 0;
	unit->coreUnit = nullptr;
	unit->sceneCellGroup = nullptr;
	unit->level = nullptr;
	unit->introShowRange[0] = 0;
	unit->introShowRange[1] = 99999;
	unit->imfShowRange[0] = unit->imfShowRange[1] = 0;
	unit->resolveObject_streamGroup = nullptr;
	// unit->byte94 = 0;

	// TODO
	return unit;
}

static bool isUnitScript(ScriptType *type) {
	return type && type->blob && type->nativeScriptType && strcmp(type->nativeScriptType->name, "unit") == 0;
}

static void createUnitScript(StreamUnit *unit) { // 0x61ec60
	const auto *unitData = unit->level->unitData;
	auto *scripts = static_cast<ScriptSection*>(g_resolveSections[8]);
	ScriptType *type = unitData && scripts ? scripts->FindScript(unitData->m_scriptTypeID) : nullptr;
	if (!isUnitScript(type))
		type = scripts ? scripts->FindScript(ScriptManager::s_instance->defaultUnitType) : nullptr;
	if (!isUnitScript(type))
		return;
	if (auto *object = static_cast<NsUnit*>(type->CreateObject())) {
		unit->scriptObject = object;
		object->m_unit = unit;
		printf("unit %u has script %x\n", unit->StreamUnitID, type->sectionId);
		object->Start();
	}
}

void STREAM_FinishLoad(StreamUnit *unit) { // line 1658
	printf("unit->level=%p\n", unit->level);
	dtp::ADMD *admd = unit->level->admdData;
	std::unordered_set<dtp::sfxmarker*> markers;
	for (uint32_t i = 0; i < admd->m_SfxMarkerCount; i++)
		if (auto *marker = admd->m_ppSfxMarkers[i]; marker && markers.insert(marker).second)
			SFXMARKER_Create(marker);

	// TODO
	SceneLayer::PreStreamIn(unit);
	// TODO
	SceneLayer::PostStreamIn(unit); // this calls UnitLoaded()
	// TODO
	if (unit->coreUnit)
		createUnitScript(unit); // retail does not wait for the objects. STREAM_LevelLoadAndInit has the one of the level
}

#ifdef ICARUS_NATIVE_RESOURCES
// The converted level belongs to the resource. Like the payload on x86 it keeps its
// state and its address for as long as the resource is loaded. Null if malformed.
static Level *nativeLevel(ResolveObject *resolveObj) {
	if (!resolveObj->nativeRoot)
		if (const auto *root = resolveObj->m_pRecord->get(resolveObj->rootSection))
			resolveObj->nativeRoot = convertLevel(*resolveObj->m_pRecord, reinterpret_cast<uintptr_t>(root->base()));
	auto *native = static_cast<NativeLevel*>(resolveObj->nativeRoot.get());
	return native ? &native->level : nullptr;
}
#endif

const char *STREAM_GetMasterUnitName(StreamUnit *unit) {
	if (!unit || !unit->used || !unit->level || !unit->level->unitData)
		return nullptr;
#ifdef ICARUS_NATIVE_RESOURCES
	auto *resolveObj = unit->resolveObject;
	if (!resolveObj || !resolveObj->nativeRoot)
		return nullptr;
	return static_cast<NativeLevel*>(resolveObj->nativeRoot.get())->masterUnit;
#else
	const auto *data = unit->level->unitData;
	struct Neighbour { uint32_t unknown[3]; const char *name; };
	const auto *neighbours = reinterpret_cast<const Neighbour*>(data->dword68);
	for (uint32_t i = 0; neighbours && i < data->dword64; i++)
		if (neighbours[i].name && std::strstr(neighbours[i].name, "masterunit"))
			return neighbours[i].name;
	return nullptr;
#endif
}

void *STREAM_GetIntroExtraData(dtp::Intro *intro, uint32_t family) {
#ifdef ICARUS_NATIVE_RESOURCES
	if (intro->extraData1 && NativeIntroExtraData::handles(family)) {
		for (auto &unit : StreamTracker) {
			if (!unit.used || !unit.level)
				continue;
			const auto *admd = unit.level->admdData;
			if (std::less<>()(intro, admd->objects) || !std::less<>()(intro, admd->objects + admd->numObjects))
				continue;
			auto *resolveObj = unit.resolveObject;
			if (!resolveObj || !resolveObj->nativeRoot || !resolveObj->m_pRecord)
				return nullptr;
			return static_cast<NativeLevel*>(resolveObj->nativeRoot.get())->convertIntroExtra(
				*resolveObj->m_pRecord, reinterpret_cast<uintptr_t>(intro->extraData1), family);
		}
		return nullptr; // never hand out the serialized layout
	}
#endif
	return intro->extraData1;
}

// Returns false if there is no usable level.
static bool setLevel(StreamUnit *unit, ResolveObject *resolveObj) {
#ifdef ICARUS_NATIVE_RESOURCES
	unit->level = nativeLevel(resolveObj); // replaces the serialized one
#endif
	if (!unit->level)
		return false;
	unit->StreamUnitID = unit->level->streamUnitID;
#ifdef ICARUS_NATIVE_RESOURCES
	const SectionRecord *record = resolveObj->m_pRecord.get();
#else
	const SectionRecord *record = nullptr;
#endif
	gSoundRooms.Load(record, reinterpret_cast<uintptr_t>(unit->level->soundRooms), unit->StreamUnitID);
	return true;
}

void STREAM_LoadLevelReturn(void *loadData, void *data, void *data2, ResolveObject *resolveObj) { // line 1922
	StreamUnit *unit = (StreamUnit*)data2;
	if (!setLevel(unit, resolveObj))
		return;
	// TODO
	STREAM_FinishLoad(unit);
	// TODO
}

void STREAM_StreamLoadLevelReturn(void *loadData, void *data, void *data2, ResolveObject *resolveObj) { // line 1971
	StreamUnit *unit = (StreamUnit*)data2;
	if (!setLevel(unit, resolveObj))
		return;
	// TODO
	STREAM_FinishLoad(unit);
	// TODO
}

static void loadUnit(StreamUnit *unit, void (*callback)(void*, void*, void*, ResolveObject*)) {
	char filename[256];
	GameShell::LOAD_UnitFileName(filename, (const char*)unit->name);
	ResolveObject *resolveObject = ResolveObject::create(
		filename,
		callback,
		0,
		unit,
		(void**)&unit->level, // put pointer to blob here
		0,
		0,
		0,
		cdc::FileRequest::NORMAL
	);
	unit->resolveObject = resolveObject;
	// The callback is not used if the resource was still loaded.
	if (resolveObject->m_pRecord && setLevel(unit, resolveObject))
		STREAM_FinishLoad(unit);
}

StreamUnit *STREAM_LoadLevel(const char *baseAreaName, StreamUnitPortal *streamPortal, bool loadObjects) { // line 2085
	// TODO
	if (true) {
		// TODO
		int32_t i = -1;
		if (streamPortal)
			i = streamPortal->word84;
		StreamUnit *unit = STREAM_GetAndInitStreamUnitWithID(baseAreaName, i);
		if (unit)
			loadUnit(unit, streamPortal ? &STREAM_StreamLoadLevelReturn : &STREAM_LoadLevelReturn);
		return unit;
	}
}

bool STREAM_LevelExists(const char *name) {
	char filename[256];
	if (!name || !*name || std::strlen(name) >= sizeof(StreamUnit::name))
		return false;
	GameShell::LOAD_UnitFileName(filename, name);
	return getDefaultFileSystem()->FileExists(filename);
}

StreamUnit *STREAM_LoadScenarioUnit(const char *name, StreamUnit *parent, uint32_t scenarioId) { // 0x61F640
	if (StreamUnit *preexisting = STREAM_GetStreamUnitWithName(name))
		return preexisting;
	char filename[256];
	if (std::strlen(name) < sizeof(StreamUnit::name))
		GameShell::LOAD_UnitFileName(filename, name);
	else
		return nullptr;
	if (!getDefaultFileSystem()->FileExists(filename)) // the database names some that retail does not have
		return nullptr;
	StreamUnit *unit = STREAM_GetAndInitStreamUnitWithID(name, -1);
	if (!unit) {
		fprintf(stderr, "Too many units, %s is not loaded\n", name);
		return nullptr;
	}
	unit->scenarioId = scenarioId;
	unit->hidden = true;
	unit->coreUnit = parent;
	loadUnit(unit, &STREAM_StreamLoadLevelReturn);
	return unit;
}

// HACK: retail loads all levels that portals lead to when the player comes near. Here levels are only
// changed at once, so that those with rooms and people are left out. The names tell which ones these are.
void STREAM_LoadBackgrounds(StreamUnit *unit) {
	const Terrain *terrain = unit->level ? unit->level->terrain : nullptr;
	for (uint32_t i = 0; terrain && terrain->signalConnections && i < terrain->num_signalConnections; i++) {
		const StreamUnitPortal& portal = terrain->signalConnections[i];
		if (!std::memchr(portal.name, 0, sizeof portal.name) || !std::strstr(portal.name, "_background") ||
			STREAM_GetStreamUnitWithName(portal.name)) // many portals can lead to the same one
			continue;
		if (StreamUnit *background = STREAM_LoadScenarioUnit(portal.name, unit, 0))
			background->hidden = false;
		else
			fprintf(stderr, "Could not load %s, which is seen from %s\n", portal.name, unit->name);
	}
}

bool STREAM_IsLoading() { // 0x61E720
	for (auto &unit : StreamTracker)
		if (unit.used == 1 && unit.coreUnit && !unit.introduced && !unit.hidden)
			return true;
	return false;
}

// The others wait until a cinematic, graph or script adds them. 0x61E650
static bool comesWithUnit(const dtp::Intro& intro) {
	return !(intro.field41 & 0x22);
}

void STREAM_UpdateScenarioUnits() {
	bool any = false;
	for (auto &unit : StreamTracker)
		any |= unit.used == 1 && unit.coreUnit && !unit.introduced;
	if (!any)
		return;
	// HACK: retail loads them and their objects over many frames
	getDefaultFileSystem()->processAll();
	for (auto &unit : StreamTracker) {
		if (unit.used != 1 || !unit.coreUnit || unit.introduced)
			continue;
		if (!unit.level) { // malformed
			fprintf(stderr, "Unit %s could not be loaded\n", unit.name);
			Resolve::Release(unit.resolveObject);
			unit.resolveObject = nullptr;
			unit.used = 0;
			continue;
		}
		if (unit.hidden)
			continue;
		unit.introduced = true; // first, scripts of the objects can start and stop scenarios
		dtp::ADMD *admd = unit.level->admdData; // 0x61E5A0
		for (uint32_t i = 0; i < admd->numObjects; i++)
			if (!isPlayer(admd->objects[i].objectListIndex) && comesWithUnit(admd->objects[i]))
				Instance::IntroduceInstance(&admd->objects[i], unit.StreamUnitID, /*force=*/ false);
		if (unit.coreUnit->imfShowRange[1]) // if the level shows its own
			unit.imfShowRange[1] = int(admd->numIMFRefs);
	}
}

// only called from scripting system
void STREAM_LoadLevel(const char *baseAreaName) { // line 2171
	// TODO
}

void STREAM_RemoveInstancesWithIDInInstanceList(StreamUnit *streamUnit, bool doSave) { // line 2398
	// TODO
	for (auto instance = InstanceManager::s_chain; instance;) {
		auto n = instance->next;
		if (instance->m_streamComponent__m_birthStreamUnitID == streamUnit->StreamUnitID) {
			if (doSave) {
				// TODO
			}
			instance->ReallyRemoveInstance(); // HACK
		}
		// TODO
		instance = n;
	}
}

void STREAM_DumpUnitScript(StreamUnit *unit) { // line 2511
	if (auto *object = unit->scriptObject.Get()) {
		object->Stop();
		object->m_unit = nullptr; // it lives until the next collection
	}
	unit->scriptObject = nullptr;
	// TODO: call its destructor in the script, like retail
}

void STREAM_DumpUnit(StreamUnit *unit, bool doSave) { // line 2524
	if (!unit->used || unit->used == 4)
		return;
	if (!unit->level && unit->resolveObject)
		getDefaultFileSystem()->processAll(); // a unit of a scenario that did not load yet
	for (auto &other : StreamTracker) // the units that scenarios added to it
		if (other.used == 1 && other.coreUnit == unit)
			STREAM_DumpUnit(&other, doSave);
	printf("STREAM_DumpUnit %p StreamUnitID=%d\n", unit, unit->StreamUnitID);
	SEQUENCER_UnitDumped(*unit);
	// TODO
	STREAM_RemoveInstancesWithIDInInstanceList(unit, doSave);
	// TODO
	uint32_t previousUseState = unit->used;
	unit->used = 4;
	unit->imfShowRange[1] = 0;
	// TODO
	STREAM_DumpUnitScript(unit);
	if (unit->level) {
		auto *admd = unit->level->admdData;
		for (uint32_t i = 0; i < admd->m_SfxMarkerCount; i++)
			if (auto *marker = admd->m_ppSfxMarkers[i]) SFXMARKER_Destroy(marker);
	}
	// TODO
	if (false) {
		// TODO
	} else {
		// IntroManager::RemoveIntrosInUnit()
		// TODO
		SceneLayer::StreamOut(unit);
		//  ObjectStreamingCallback::UnitDumped
		//      releaseObject
	}
}

void STREAM_DumpAllLevels(int32_t IDNoRemove, bool DoSave) { // line 2741

	for (auto &unit : StreamTracker)
		if (unit.used != 0 && unit.used != 4 && unit.StreamUnitID != IDNoRemove && unit.coreUnit)
			STREAM_DumpUnit(&unit, DoSave);

	for (auto &unit : StreamTracker)
		if (unit.used != 0 && unit.used != 4 && unit.StreamUnitID != IDNoRemove)
			STREAM_DumpUnit(&unit, DoSave);

	// gameTracker.unit0 = nullptr;
	// FX_GarbageCollect();
	// GAME_GetNotifier()->DumpLevel();
}

StreamUnit *STREAM_LevelLoadAndInit(const char *baseAreaName) { // line 2855
	// TODO

	if (StreamUnit *preexisting = STREAM_GetStreamUnitWithName(baseAreaName)) {
		// HACK
		return preexisting;
	}

	StreamUnit *streamUnit = STREAM_LoadLevel(baseAreaName, nullptr, true);

	// TODO

	// HACK: exact way of waiting for the filesystem differs
	cdc::getDefaultFileSystem()->processAll();
	// after waiting for fs to finish the following will have happened:
	//   STREAM_FinishLoad
	//     SceneLayer::PreStreamIn
	//     SceneLayer::PostStreamIn
	//       ObjectStreamingCallback::UnitLoaded

	if (!streamUnit)
		return nullptr;
	if (!streamUnit->level) { // missing or malformed
		Resolve::Release(streamUnit->resolveObject);
		streamUnit->used = 0;
		return nullptr;
	}

	// TODO

	// HACK: substitute player.drm for jensen_trenchcoat.drm or such
	// The other spawn points keep player.drm, which IntroduceInstance refuses.
	dtp::ADMD *admd = streamUnit->level->admdData;
	if (dtp::Intro *intro = findPlayerIntro(*streamUnit->level)) {
		if (intro->objectListIndex == 0x12) { // player.drm
			char *extraData = (char*)intro->extraData1;
			if (extraData && *(uint32_t*)extraData == 0x40B) {
				uint32_t jensenIndex = *(uint32_t*)(extraData+0x2C);
				uint32_t total = globalPlayerInfo->numJensens;
				uint16_t newIndex = jensenIndex < total ? globalPlayerInfo->jensens[jensenIndex] : 0;
				if (newIndex) {
					if (intro->field3C & 0x40)
						releaseObject(intro->objectListIndex);
					intro->objectListIndex = newIndex; // jensen_trenchcoat.drm, jensen_dlc.drm, etc.
					requestObjectNormal(newIndex);
					intro->field3C |= 0x40;
				}
			}
		}
	}
	cdc::getDefaultFileSystem()->processAll();

	// HACK: exact way of instantiating differs
	for (uint32_t i = 0; i < admd->numObjects; i++) {
		if (isPlayer(admd->objects[i].objectListIndex) || comesWithUnit(admd->objects[i]))
			Instance::IntroduceInstance(&admd->objects[i], streamUnit->StreamUnitID, /*force=*/ false);
	}
	createUnitScript(streamUnit); // it can use them. Retail does both in STREAM_FinishLoad
	SCENARIO_LevelLoaded(streamUnit); // this as well
	SEQUENCER_UnitLoaded(*streamUnit);

	// TODO
	return streamUnit;
}

class ObjectStreamingCallback : public StreamingCallback { // line 4088
	// What was requested because objlist.dat names it for the unit. Not only what is placed there: people
	// need the animations of their occupations, which are objects of their own.
	std::unordered_map<StreamUnit*, std::vector<uint16_t>> listed;

	void RequestListed(StreamUnit *unit) {
		for (uint32_t i = 0; objList && i < objList->count; i++) {
			const ObjListEntry& entry = objList->entries[i];
			if (!entry.name[0] || !SameUnitName(entry.name, (const char*)unit->name))
				continue;
			const auto *ids = reinterpret_cast<const uint16_t*>(reinterpret_cast<const char*>(objList) + entry.dataOffset);
			for (uint32_t k = 1; k <= ids[0]; k++) {
				if (!ids[k] || ids[k] > g_objectManager->objectList->count || !g_objectManager->objectList->entries[ids[k] - 1].name)
					continue;
				char path[256];
				GameShell::LOAD_ObjectFileName(path, g_objectManager->objectList->entries[ids[k] - 1].name);
				if (!getDefaultFileSystem()->FileExists(path)) { // like base_computer. Outside of Windows opening it would stop the game
					fprintf(stderr, "%s: there is no file for the listed object %s\n", unit->name, g_objectManager->objectList->entries[ids[k] - 1].name);
					continue;
				}
				requestObjectNormal(ids[k]);
				if (const ObjectTracker *tracker = getByObjectListIndex(ids[k]); tracker && tracker->resolveObject)
					listed[unit].push_back(ids[k]);
			}
			return;
		}
	}

	static bool SameUnitName(const char *a, const char *b) { // 0x61D2C0
		for (; *a && *b; a++, b++)
			if (std::tolower(uint8_t(*a)) != std::tolower(uint8_t(*b)) && !(*a == '\\' && *b == '_'))
				return false;
		return *a == *b;
	}
public:
	void UnitLoaded(StreamUnit *unit) override {
		// TODO
		printf("ObjectStreamingCallback::UnitLoaded(%p)\n", unit);
		// TODO
		dtp::ADMD *admd = unit->level->admdData;
		for (uint32_t i = 0; i < admd->numObjects; i++) {
			dtp::Intro *intro = &admd->objects[i];
			auto id = intro->objectListIndex;
			printf("  obj %d/%d %d %s %02x %02x\n", i, admd->numObjects, 
				id, id ? g_objectManager->objectList->entries[id-1].name : "0",
				intro->field41, intro->flags);
			if (intro->objectListIndex == 0) // HACK
				continue;
			requestObjectNormal(intro->objectListIndex);
			intro->field3C |= 0x40;
		}
		RequestListed(unit);
	}
	void UnitDumped(StreamUnit *unit) override {
		// called from STREAM_DumpUnit via SceneLayer::StreamOut
		printf("ObjectStreamingCallback::UnitDumped(%p)\n", unit);
		dtp::ADMD *admd = unit->level->admdData;
		for (uint32_t i = 0; i < admd->numObjects; i++) {
			dtp::Intro *intro = &admd->objects[i];
			// TODO
			if (intro->field3C & 0x40) {
				releaseObject(intro->objectListIndex);
				intro->field3C &= ~0x40;
			}
		}
		if (const auto it = listed.find(unit); it != listed.end()) {
			for (uint16_t id : it->second)
				releaseObject(id);
			listed.erase(it);
		}
	}
	void StreamGroupLoaded(cdc::CellStreamGroupData*) override {
		// TODO
	}
	void StreamGroupDumped(cdc::CellStreamGroupData*) override {
		// TODO
	}
};

// workaround for weird declaration order
static StreamingCallback *createObjectStreamingCallback() {
	return new ObjectStreamingCallback();
}
