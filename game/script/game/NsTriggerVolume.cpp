#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <vector>
#include "NsTriggerVolume.h"
#include "TriggerVolumeData.h"
#include "GameValues.h"
#include "cdcNative/game/NsInstance.h"
#include "cdcScript/NativeScriptType.h"
#include "cdcScript/NativeValues.h"
#include "cdcScript/ScriptManager.h"
#include "cdcScript/Skipped.h"
#include "cdcCollide/Collide.h"
#include "cdcResource/DTPDataSection.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/InstanceManager.h"
#include "cdcWorld/Object.h"
#include "cdc/dtp/objectbasedata.h"
#include "cdcWorld/GameTracker.h"
#include "game/Actor/HealthUpdate.h"
#include "game/DX3Player.h"
#include "game/GameState.h"

// Trigger volumes tell their script while something enters, stays in or leaves a box or sphere: the
// player, instances the script asks for, and on request all objects that are made for triggers.
//
// Trigger planes are rectangles that tell who crosses them.
//
// Missing: functions 17, 19 and 20 (sides of people), that a volume can be removed after its checkpoint and what happens to the player's effects in
// a volume that gets visible.

using namespace cdc;

namespace {

// How something moved since the last time, as the scripts get it
enum TriggerType : int32_t { MOVED = 0, INTRODUCED = 1, TELEPORTED = 2 }; // TODO: nothing reports the last one yet

class NsTriggerVolume final : public NsInstance {
public:
	bool forPlayer = true; // 2C, bit 30
	bool forOthers = false; // bit 29
	bool ignoresCloaked = false; // bit 31, TODO: nobody can be cloaked yet
	std::vector<uint32_t> tracked; // 30, ids

	const bool isPlane; // these derive from volumes in the scripts

	static std::vector<NsTriggerVolume*> all;

	explicit NsTriggerVolume(ScriptType *type) : NsInstance(type), isPlane(FindNativeBase(type, "triggerplanebase")) { all.push_back(this); }
	~NsTriggerVolume() override { all.erase(std::remove(all.begin(), all.end(), this), all.end()); }

	bool contains(const TriggerVolumeExtraData& data, Vector3 point, const Vector3& position, const Euler& rotation) const;
};

std::vector<NsTriggerVolume*> NsTriggerVolume::all;

// The functions of the scripts, for the player. Those for others follow.
enum Event : uint32_t { ENTER = 10, LEAVE = 11, INSIDE = 12, OTHERS = 3 };
enum PlaneEvent : uint32_t { CROSS = 8, CROSS_OTHER = 9 };

struct Report {
	GCPtr<NsInstance> volume;
	uint32_t id;
	uint32_t event;
	TriggerType type;
	bool plane = false;
};

NsTriggerVolume& volumeOf(void *self) { return *static_cast<NsTriggerVolume*>(static_cast<ScriptObject*>(self)); }

uint32_t idOf(DataValue *args) {
	auto *script = static_cast<NsInstance*>(static_cast<ScriptObject*>(args[0].object));
	return script && script->m_instance ? script->m_instance->introUniqueID : 0;
}

void track(void *self, int32_t, DataValue *args, void*) { // 0x4D68C0
	auto& tracked = volumeOf(self).tracked;
	const uint32_t id = idOf(args);
	if (id && std::find(tracked.begin(), tracked.end(), id) == tracked.end())
		tracked.push_back(id);
}

void stopTracking(void *self, int32_t, DataValue *args, void*) {
	auto& tracked = volumeOf(self).tracked;
	tracked.erase(std::remove(tracked.begin(), tracked.end(), idOf(args)), tracked.end());
}

template<auto flag> void set(void *self, int32_t, DataValue *args, void*) {
	volumeOf(self).*flag = args[0].int8Value;
}

template<auto flag> void get(void *self, int32_t, DataValue*, void *result) {
	*static_cast<uint8_t*>(result) = volumeOf(self).*flag;
}

bool NsTriggerVolume::contains(
	const TriggerVolumeExtraData& data, Vector3 point, const Vector3& position, const Euler& rotation) const
{
	point.z += 200.0f; // above the feet, 0xA8F500
	const float d[] = {point.x - position.x, point.y - position.y, point.z - position.z};
	if (data.shape == TriggerVolumeExtraData::SPHERE)
		return d[0] * d[0] + d[1] * d[1] + d[2] * d[2] < data.radius * data.radius;
	if (data.shape != TriggerVolumeExtraData::BOX)
		return false;
	Euler angles = rotation;
	Matrix axes;
	axes.Build_XYZOrder(angles.vec128);
	for (uint32_t i = 0; i < 3; i++) // 0x495280
		if (std::fabs(axes.m[i][0] * d[0] + axes.m[i][1] * d[1] + axes.m[i][2] * d[2]) > data.halfSize[i])
			return false;
	return true;
}

// Retail waits for up to two seconds since the last save. Checkpoints always do
void requestCheckpoint(void*, int32_t, DataValue*, void*) { GAME_RequestCheckpoint(); } // 0x78B590

// What a fire does to somebody inside, in each frame that the script asks for it. 0x78B7E0
void harm(void *self, int32_t, DataValue *args, void*) {
	const Instance *at = volumeOf(self).m_instance;
	auto *script = static_cast<NsInstance*>(static_cast<ScriptObject*>(args[0].object));
	Instance *who = script ? script->m_instance : nullptr;
	if (!at || !at->introData || at->objectFamilyId != TriggerVolumeExtraData::family || !who)
		return;
	DX3Player *player = PlayerPair::s_pair ? PlayerPair::s_pair->getPlayer() : nullptr;
	if (player && player->instance != who)
		player = nullptr;
	if (!player && !HEALTH_Of(who)) // things are not harmed by it
		return;
	auto& data = *static_cast<const TriggerVolumeExtraData*>(at->introData);
	const float damage = (player ? data.playerDamage : data.peopleDamage) * gameTrackerX.seconds;
	if (damage > 0.001f)
		HEALTH_Damage(who, damage, data.damageType);
	if (player && data.playerEnergy > 0.f)
		player->energy.Lose(data.playerEnergy); // not by the time, like in retail
}

// Whether something went through the rectangle since the last time. 0x623E20. Retail takes the movement of
// the plane off, but has the plane at its new place, so moving planes do not notice whom they pass.
// TODO: height is for what has 0x53 at 164 of its instance, which is not clear for the player
bool crosses(const TriggerVolumeExtraData& data, const Instance& plane, Vector3 before, Vector3 now, bool person) {
	Euler angles = plane.rotation;
	Matrix axes;
	axes.Build_XYZOrder(angles.vec128);
	auto corner = [&](float x, float z) {
		x *= data.halfSize[0], z *= data.halfSize[2];
		return Vector {
			plane.position.x + axes.m[0][0] * x + axes.m[2][0] * z,
			plane.position.y + axes.m[0][1] * x + axes.m[2][1] * z,
			plane.position.z + axes.m[0][2] * x + axes.m[2][2] * z, 0.f};
	};
	const float height = person ? 200.0f : 0.0f; // above the feet, 0xA8F500
	const Vector from {before.x, before.y, before.z + height, 0.f};
	const Vector to {
		now.x - (plane.position.x - plane.oldPosition.x),
		now.y - (plane.position.y - plane.oldPosition.y),
		now.z - (plane.position.z - plane.oldPosition.z) + height, 0.f};
	const Vector a = corner(-1, -1), b = corner(1, -1), c = corner(1, 1), d = corner(-1, 1);
	for (const CollideTriangle& half : {CollideTriangle {{a, b, c}}, CollideTriangle {{c, d, a}}}) { // these have one side
		CollideHit hit;
		if (CollideLine(half, from, to, hit) || (!data.oneSided && CollideLine(half, to, from, hit)))
			return true;
	}
	return false;
}

class NsTriggerVolumeBase_ScriptType final : public NativeScriptType {
public:
	NsTriggerVolumeBase_ScriptType() : NativeScriptType("game/script/game/game", "triggervolumebase") {}
	bool InitType(ScriptType *scriptType) override {
		NativeScriptType::InitType(scriptType);
		InitFunction(0, track);
		InitFunction(1, stopTracking);
		InitFunction(2, set<&NsTriggerVolume::visible>);
		InitFunction(3, get<&NsTriggerVolume::visible>);
		InitFunction(4, set<&NsTriggerVolume::forPlayer>);
		InitFunction(5, get<&NsTriggerVolume::forPlayer>);
		InitFunction(6, set<&NsTriggerVolume::forOthers>);
		InitFunction(7, get<&NsTriggerVolume::forOthers>);
		InitFunction(8, set<&NsTriggerVolume::ignoresCloaked>);
		InitFunction(9, get<&NsTriggerVolume::ignoresCloaked>);
		InitFunction(16, requestCheckpoint);
		InitFunction(18, harm);
		InitFunction(19, skipped<"another side for people in a volume">); // 0x78B700
		InitFunction(20, skipped<"the side of people who leave a volume">); // 0x78B770
		return true;
	}
	ScriptObject *CreateObject(ScriptType *scriptType) override { return new NsTriggerVolume(scriptType); }
};

class NsTriggerPlaneBase_ScriptType final : public NativeScriptType { // 0x855610
public:
	NsTriggerPlaneBase_ScriptType() : NativeScriptType("game/script/game/game", "triggerplanebase") {}
	bool InitType(ScriptType *scriptType) override {
		NativeScriptType::InitType(scriptType);
		InitFunction(0, set<&NsTriggerVolume::visible>);
		InitFunction(1, get<&NsTriggerVolume::visible>);
		InitFunction(2, set<&NsTriggerVolume::forPlayer>);
		InitFunction(3, get<&NsTriggerVolume::forPlayer>);
		InitFunction(4, set<&NsTriggerVolume::forOthers>);
		InitFunction(5, get<&NsTriggerVolume::forOthers>);
		InitFunction(6, get<&NsTriggerVolume::ignoresCloaked>);
		InitFunction(7, set<&NsTriggerVolume::ignoresCloaked>);
		return true;
	}
	ScriptObject *CreateObject(ScriptType *scriptType) override { return new NsTriggerVolume(scriptType); }
};

// Volumes that act on everything inside them when a script says so, 0x7C8D60. The one in the
// script of an e-mail removes loose physics objects.
class NsVolume_ScriptType final : public NativeScriptType {
public:
	NsVolume_ScriptType() : NativeScriptType("game/script/game/game", "volume") {}
	bool InitType(ScriptType *scriptType) override {
		NativeScriptType::InitType(scriptType);
		InitFunction(0, skipped<"what a volume does to things inside">); // TODO
		return true;
	}
	ScriptObject *CreateObject(ScriptType *scriptType) override { return new NsTriggerVolume(scriptType); }
};

float squaredDistance(const Vector3& a, const Vector3& b) {
	const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
	return x * x + y * y + z * z;
}

}

void RegisterTriggerVolumes(ScriptManager& manager) {
	static NsTriggerVolumeBase_ScriptType type;
	manager.RegisterNativeScriptType(&type);
	static NsTriggerPlaneBase_ScriptType plane;
	manager.RegisterNativeScriptType(&plane);
	static NsVolume_ScriptType volume;
	manager.RegisterNativeScriptType(&volume);
}

std::map<uint32_t, TriggerVolumeFlags> SaveTriggerVolumes() {
	std::map<uint32_t, TriggerVolumeFlags> saved;
	for (const NsTriggerVolume *volume : NsTriggerVolume::all)
		if (volume->m_instance)
			saved[volume->m_instance->introUniqueID] = {volume->visible, volume->forPlayer, volume->forOthers, volume->ignoresCloaked};
	return saved;
}

void RestoreTriggerVolumes(const std::map<uint32_t, TriggerVolumeFlags>& saved) {
	for (NsTriggerVolume *volume : NsTriggerVolume::all)
		if (const auto it = volume->m_instance ? saved.find(volume->m_instance->introUniqueID) : saved.end(); it != saved.end()) {
			volume->visible = it->second.visible;
			volume->forPlayer = it->second.forPlayer;
			volume->forOthers = it->second.forOthers;
			volume->ignoresCloaked = it->second.ignoresCloaked;
		}
}

void UpdateTriggerVolumes(Instance *player, const Vector3& playerPosition) { // 0x624D00
	static const bool trace = [] { const char *mode = std::getenv("ICARUS_MENU_SMOKE"); return mode && !std::strcmp(mode, "first-level"); }();
	static std::set<uint32_t> listed;
	static uint32_t lastPlayer = 0;
	static Vector3 oldPlayerPosition;
	if (!player || player->isNew || lastPlayer != uint32_t(player->introUniqueID))
		oldPlayerPosition = playerPosition;
	lastPlayer = player ? player->introUniqueID : 0;

	std::vector<Report> reports; // the scripts run afterwards
	for (NsTriggerVolume *volume : NsTriggerVolume::all) {
		Instance *at = volume->m_instance;
		if (!at || !at->introData || at->objectFamilyId != (volume->isPlane ? TriggerVolumeExtraData::planeFamily : TriggerVolumeExtraData::family) || !volume->visible)
			continue;
		auto& data = *static_cast<const TriggerVolumeExtraData*>(at->introData);
		if (trace && listed.insert(uint32_t(at->introUniqueID)).second){
			const uint32_t script=volume->GetType()?volume->GetType()->sectionId:0;
			const char* path=script?DTPDataSection::GetName(script):nullptr;
			std::fprintf(stderr,"First-level volume id=%x script=%x path=%s state=%d center=%.1f,%.1f,%.1f distance_m=%.2f shape=%u radius_m=%.2f half_m=%.2f,%.2f,%.2f\n",uint32_t(at->introUniqueID),script,path?path:"",volume->GetState(),at->position.x,at->position.y,at->position.z,std::sqrt(squaredDistance(at->position,playerPosition))/316.056f,unsigned(data.shape),data.radius/316.056f,data.halfSize[0]/316.056f,data.halfSize[1]/316.056f,data.halfSize[2]/316.056f);
		}
		auto check = [&](Instance *instance, const Vector3& before, const Vector3& now, uint32_t others) {
			if (volume->isPlane) {
				if (crosses(data, *at, before, now, instance == player || instance->objectFamilyId == 0x53))
					reports.push_back({GCPtr<NsInstance>(volume), uint32_t(instance->introUniqueID), others ? CROSS_OTHER : CROSS, MOVED, true});
				return;
			}
			const bool was = volume->contains(data, before, at->oldPosition, at->oldRotation);
			const bool is = volume->contains(data, now, at->position, at->rotation);
			if (!was && !is) // it does not notice what passes through between two frames, like in retail
				return;
			const TriggerType type = instance->isNew ? INTRODUCED : MOVED;
			auto report = [&](Event event) {
				reports.push_back({GCPtr<NsInstance>(volume), uint32_t(instance->introUniqueID), event + others, type});
			};
			if (!is) {
				report(LEAVE);
				return;
			}
			if (!was || type != MOVED)
				report(ENTER);
			report(INSIDE);
		};

		if (volume->forPlayer && player)
			check(player, oldPlayerPosition, playerPosition, 0);
		auto& tracked = volume->tracked;
		tracked.erase(std::remove_if(tracked.begin(), tracked.end(), [](uint32_t id) { return !Instance::Find(id); }), tracked.end());
		for (uint32_t id : tracked) {
			Instance *instance = Instance::Find(id);
			if (instance != player) check(instance, instance->oldPosition, instance->position, OTHERS);
		}
		if (volume->forOthers && player && squaredDistance(at->position, playerPosition) < 998876160.0f) // 100 m
			for (Instance *instance : InstanceManager::s_instances)
				if (instance != player && instance->object->dtpData->dword0 & 0x100)
					check(instance, instance->oldPosition, instance->position, OTHERS);
	}

	oldPlayerPosition = playerPosition;
	for (Instance *instance : InstanceManager::s_instances) {
		instance->oldPosition = instance->position;
		instance->oldRotation = instance->rotation;
		instance->isNew = false;
		instance->wasPlaced = false;
	}

	for (const Report& report : reports) {
		Instance *instance = Instance::Find(report.id);
		if (!report.volume->m_instance || !instance)
			continue;
		const bool edge = report.plane || report.event==ENTER || report.event==LEAVE || report.event==ENTER+OTHERS || report.event==LEAVE+OTHERS;
		Function *function = FindNativeFunction(report.volume->GetType(), report.plane ? "triggerplanebase" : "triggervolumebase", report.event, report.plane ? 1 : 2);
		if(trace&&edge)std::fprintf(stderr,"First-level trigger volume=%x subject=%x event=%u binding=%d\n",uint32_t(report.volume->m_instance->introUniqueID),report.id,report.event,function!=nullptr);
		if (!function)
			continue;
		DataValue args[2] {};
		args[0].object = instance->m_scriptObject.Get();
		args[1].intValue = report.type;
		NsInstance *script = report.volume.Get();
		Function *handler=script->GetFunction(script->GetState(), function->prototype->vtIndex);
		const bool called=script->CallFunction(handler, report.plane ? 1 : 2, args, nullptr);
		if(trace&&edge)std::fprintf(stderr,"First-level trigger-call volume=%x event=%u state=%d handler=%d ok=%d\n",uint32_t(report.volume->m_instance->introUniqueID),report.event,script->GetState(),handler!=nullptr,called);
	}
}
