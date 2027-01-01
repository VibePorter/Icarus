#include <vector>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "cdcFile/ArchiveFileSystem.h"
#include "cdcFile/FileHelpers.h"
#include "game/SequencerUpdate.h"
#include "game/Gameloop.h"
#include "game/GlobalData.h"
#include "game/dtp/objecttypes/globalplayerinfo.h"
#include "game/LogicInput.h"
#include "game/ObjectiveManager.h"
#include "game/objects/objects.h"
#include "game/ui/ui.h"
#include "cdcGameShell/cdcGameShell.h"
#include "cdcKit/Animation/anitracker.h"
#include "cdcObjects/ObjectManager.h"
#include "cdcRender/PCDX11DeviceManager.h"
#include "postprocessing/PPManager.h"
#include "cdcResource/Resolve.h"
#include "cdcResource/ResolveObject.h"
#include "cdcResource/ResolveSection.h"
#include "../spinnycube.h"
#include "cdcScript/GarbageCollector.h"
#include "cdcScript/ScriptManager.h"
#include "cdcSound/Sound.h"
#include "cdcSound/SoundGroups.h"
#include "cdcSound/MultiplexStream.h"
#include "cdcWorld/Object.h"
#include "cdcWorld/Scenario.h"
#include "cdcWorld/SceneLayer.h"
#include "cdcWorld/StreamUnit.h"
#include "cdcWorld/stream.h"
#include "DX3Player.h"
#include "Main.h"

using namespace cdc;

extern HWND hwnd1;

char buildType[16];
char pathPrefix[36];
const char *audioPrefix;
const char *cinematicPrefix;

std::vector<uint32_t> objectiveDatabase;
static ResolveObject *objectiveDatabaseResource;
void *logicActionResourceDatabase;
void *tutorialDatabase;
GlobalPlayerInfo *globalPlayerInfo;
std::vector<uint32_t> pickupDatabase;
ResolveObject *pickupDatabaseResolveObject;

void SetupBuildDir(const char *prefix) {
	char streamdir[256];
	char cinstreamdir[256];
	strcpy(buildType, prefix);
	sprintf(pathPrefix, "%s\\", prefix);
	sprintf(streamdir, "%saudio\\streams\\", pathPrefix);
	sprintf(cinstreamdir, "%sart\\cinematics\\cinstream\\", pathPrefix);
	MultiplexStream::SetSoundDirectory(streamdir);
	MultiplexStream::SetCinematicDirectory(cinstreamdir);
}

void loadDatabases() {
	char objectivePath[256];
	char logicActionResourcePath[256];
	char tutorialPath[256];
	
	GameShell::LOAD_ObjectFileName(objectivePath, "objective_database");
	objectiveDatabaseResource = ResolveObject::create(
		objectivePath, nullptr, nullptr, nullptr,
		nullptr, nullptr, nullptr, 0, cdc::FileRequest::NORMAL);

	GameShell::LOAD_ObjectFileName(logicActionResourcePath, "logicactionresource_database");
	ResolveObject::create(
		logicActionResourcePath, nullptr, nullptr, nullptr,
		&logicActionResourceDatabase, nullptr, nullptr, 0, cdc::FileRequest::NORMAL);

	GameShell::LOAD_ObjectFileName(tutorialPath, "tutorial_database");
	ResolveObject::create(
		tutorialPath, nullptr, nullptr, nullptr,
		&tutorialDatabase, nullptr, nullptr, 0, cdc::FileRequest::NORMAL);

	// The settings of weapons. The objects in the hands refer to them, so they come first
	char weaponPath[256];
	GameShell::LOAD_ObjectFileName(weaponPath, "primaryweaponsettings_database");
	ResolveObject::create(
		weaponPath, nullptr, nullptr, nullptr,
		nullptr, nullptr, nullptr, 0, cdc::FileRequest::NORMAL);

	// Settings that the data of people refers to, so it has to be there before them (0x81E9F2)
	char behaviorPath[256];
	GameShell::LOAD_ObjectFileName(behaviorPath, "behaviorarchetype_database");
	ResolveObject::create(
		behaviorPath, nullptr, nullptr, nullptr,
		nullptr, nullptr, nullptr, 0, cdc::FileRequest::NORMAL);

	getDefaultFileSystem()->processAll();
	if (!objectiveDatabaseResource->readRootIds(objectiveDatabase)) {
		objectiveDatabase.clear();
		std::fprintf(stderr, "Invalid objective database\n");
	}

	uint32_t globalSmartScriptsId = objectIdByName("GlobalSmartScripts");
	requestObjectNormal(globalSmartScriptsId);

	uint32_t globalDatabaseId = objectIdByName("GlobalDatabase");
	requestObjectNormal(globalDatabaseId);

	uint32_t globalPlayerInfoId = objectIdByName("GlobalPlayerInfo");
	requestObjectNormal(globalPlayerInfoId);

	uint32_t globalDLCInfoId = objectIdByName("GlobalDLCInfo");
	if (globalDLCInfoId)
		requestObjectNormal(globalDLCInfoId);

	uint32_t globalScriptingId = objectIdByName("GlobalScripting");
	requestObjectNormal(globalScriptingId);

	// TODO

	getDefaultFileSystem()->processAll();

	// TODO

	globalDatabase = getGlobalDatabase(getByObjectListIndex(globalDatabaseId));
	globalPlayerInfo = getGlobalPlayerInfo(getByObjectListIndex(globalPlayerInfoId));
	if (!globalDatabase || !globalPlayerInfo)
		exit(1); // the game can't run without them
}

void unloadDatabases() {
	// TODO

	releaseObject(objectIdByName("GlobalPlayerInfo"));
	if (true) // TODO
		releaseObject(objectIdByName("GlobalDLCInfo"));
	releaseObject(objectIdByName("GlobalScripting"));
	releaseObject(objectIdByName("GlobalDatabase"));
	releaseObject(objectIdByName("GlobalSmartScripts"));

	char weaponPath[256];
	GameShell::LOAD_ObjectFileName(weaponPath, "primaryweaponsettings_database");
	auto *primaryweaponsettings_database_ro = ResolveObject::find(weaponPath);
	Resolve::Release(primaryweaponsettings_database_ro);

	char logicActionResourcePath[256];
	char tutorialPath[256];

	objectiveDatabase.clear();
	Resolve::Release(objectiveDatabaseResource);

	GameShell::LOAD_ObjectFileName(logicActionResourcePath, "logicactionresource_database");
	auto *logicactionresource_database_ro = ResolveObject::find(logicActionResourcePath);
	Resolve::Release(logicactionresource_database_ro);

	GameShell::LOAD_ObjectFileName(tutorialPath, "tutorial_database");
	auto *tutorial_database_ro = ResolveObject::find(tutorialPath);
	Resolve::Release(tutorial_database_ro);

	char behaviorPath[256];
	GameShell::LOAD_ObjectFileName(behaviorPath, "behaviorarchetype_database");
	auto *behaviorarchetype_database_ro = ResolveObject::find(behaviorPath);
	Resolve::Release(behaviorarchetype_database_ro);
}

void Init_NativeScripts();

void MAIN_DoMainInit() {
	setupDX3PlayerDelegate();

	// TODO

	PlayerPair::init();

	// TODO

	GarbageCollector::Create();
	ScriptManager::s_instance = new ScriptManager();
	Init_NativeScripts();

	// TODO

	STREAM_Init();

	// TODO

	ANITRACKER_Init();
	SOUND_Init();

	// TODO

	SceneLayer::init();

	// TODO

	pickupDatabaseResolveObject = cdc::ResolveObject::create(
		"pc-w\\pickup_database.drm",
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		0,
		cdc::FileRequest::NORMAL
	);

	// MAIN_LoadGlobalObjects
	uint32_t generalBankId = objectIdByName("generalbank");
	uint32_t globalSoundInfoId = objectIdByName("globalsoundinfo");
	uint32_t globalAnimInfoId = objectIdByName("globalaniminfo");

	requestObjectNormal(generalBankId);
	requestObjectNormal(globalSoundInfoId);
	requestObjectNormal(globalAnimInfoId);
	if (const uint32_t scripting = objectIdByName("globalscripting"))
		requestObjectNormal(scripting); // its script creates the controllers of people

	getDefaultFileSystem()->processAll();

	loadSoundGroups(getByObjectListIndex(globalSoundInfoId));

	// TODO

	if (!pickupDatabaseResolveObject->readRootIds(pickupDatabase)) {
		pickupDatabase.clear();
		std::fprintf(stderr, "Invalid pickup database\n");
	}
	logicinput_load_database();

	// TODO

	loadDatabases();

	// TODO

	UI_Begin();
	/* inlined */ {
		// TODO
		DX3Player *player0 = PlayerPair::s_pair->getPlayer0();
		PlayerPair::unknown(player0); // call DX3Player::method_4
		player0->objectiveManager->loadAll();
		// TODO
	}

	// TODO
}

void MAIN_DoMainUninit() { // ?
	// TODO

	unloadDatabases();

	// TODO

	if (const uint32_t scripting = objectIdByName("globalscripting"))
		releaseObject(scripting);
	releaseObject(objectIdByName("globalaniminfo"));
	gSoundGroups.Clear();
	releaseObject(objectIdByName("globalsoundinfo"));
	releaseObject(objectIdByName("generalbank"));

	// TODO

	logicinput_unload_database();
	pickupDatabase.clear();
	Resolve::Release(pickupDatabaseResolveObject);
}

void MAIN_Init() { // 2312

	const char *prefix;
	if (archiveFileSystem_default && archiveFileSystem_default)
		prefix = archiveFileSystem_default->getPrefix();
	else
		prefix = ""; // TODO
	SetupBuildDir(prefix); // WinMain2 already does this
	ensureObjectManager();

	// TODO
	Resolve::Create();
	// TODO
	RegisterGameObjects(); // TODO: call through other function
	// TODO
	MAIN_DoMainInit();
	// TODO

	PPManager::s_instance = new PPManager();

	// Gameloop::InitiateLevelLoad("det_sarifhq_rail_tutorial", nullptr);
	getDefaultFileSystem()->processAll();
}


void MAIN_Uninit() { // 2573

	SEQUENCER_Destroy();
	SCENARIO_Destroy();
	STREAM_DumpAllLevels(0, false);
	// TODO
	STREAM_FreeResources(); 
	// TODO
	MAIN_DoMainUninit();
	// TODO
	Resolve::Destroy();
}

bool readStartScene(int argc, char **argv, const char *&scene) {
	for (int i = 1; i < argc; ++i) {
		if (std::strcmp(argv[i], "--scene") != 0) continue;
		if (scene || i + 1 == argc || !argv[i + 1][0] ||
			std::strlen(argv[i + 1]) >= sizeof(StreamUnit::name) ||
			std::strspn(argv[i + 1], "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::strlen(argv[i + 1]) ||
			argv[i + 1][0] == '-') {
			std::fprintf(stderr, "Usage: dxhr --scene <unit-name>\n");
			return false;
		}
		scene = argv[++i];
	}
	return true;
}

int MainG2(const char *startScene) { // 2892
	MAIN_Init();

	// HACK
	const int result = spinnyCube(
		hwnd1,
		deviceManager->getD3DDevice(),
		deviceManager->getD3DDeviceContext(),
		startScene);

	MAIN_Uninit();
	return result;
}
