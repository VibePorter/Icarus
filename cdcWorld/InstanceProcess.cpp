#include <algorithm>
#include <cstdint>
#include <vector>
#include "InstanceProcess.h"
#include "GameTracker.h"
#include "Instance.h"
#include "InstanceManager.h"
#include "InstncG2.h"
#include "cdcMath/VectorInlines.h"

using namespace cdc;

static std::vector<uint32_t> dying; // ids, because a level can be unloaded before they are removed

void INSTANCE_PlainDeath(Instance *instance) {
	dying.push_back(instance->introUniqueID);
}

static void processKillList() {
	std::vector<uint32_t> ids;
	ids.swap(dying);
	for (uint32_t id : ids)
		if (Instance *instance = Instance::Find(id))
			instance->ReallyRemoveInstance();
}

// TODO: retail goes through the families in a fixed order, suspends objects that are far away, and
// remembers the last place of each object here (NsTriggerVolume.cpp does that for now)
void INSTANCE_ProcessAll(GameTracker *gameTracker) {
	auto& instances = InstanceManager::s_instances;
	const size_t count = instances.size(); // new ones are appended, and none is removed in the loop
	for (size_t i=0; i<count; i++) {
		Instance *instance = instances[i];
		if (auto *process = instance->GetObjectComponent().m_family.process)
			process(instance, gameTracker);
	}
	processKillList();
}

void INSTANCE_AdditionalCollideAll(GameTracker *gameTracker) {
	if (gameTracker->seconds <= 0.f)
		return;
	auto& instances = InstanceManager::s_instances;
	const size_t count = instances.size();
	for (size_t i=0; i<count; i++) {
		Instance *instance = instances[i];
		if (auto *collide = instance->GetObjectComponent().m_family.additionalCollide)
			collide(instance, gameTracker);
	}
	processKillList();
}

void INSTANCE_parabola_update_vel_acc(Instance *instance, Vector& position, float time) {
	Vector& vel = instance->ballisticComponent.m_vel;
	Vector& accl = instance->ballisticComponent.m_accl;
	position += (accl * time * time * 0.5f) + (vel * time);
	vel += accl * time;
}

void INSTANCE_parabola_update_pos_untransformed(Instance *instance, float time, bool ignoreZ) {
	Vector delta {0.f, 0.f, 0.f, 0.f};
	INSTANCE_parabola_update_vel_acc(instance, delta, time);
	instance->position.x += delta.x;
	instance->position.y += delta.y;
	if (!ignoreZ)
		instance->position.z += delta.z;
}

// void INSTANCE_parabola_update_pos_transformed(Instance *instance, float time, bool ignoreZ) { ... }

void INSTANCE_parabola_update(Instance *instance, float time) {
	auto& tc = instance->GetTransformComponent();
	if (tc.m_matrix == nullptr)
		return;

	// TODO

	INSTANCE_parabola_update_pos_untransformed(instance, 30.f * time, /*ignoreZ=*/false);
}

// TODO: PhysicsSystem and NeActor do this in retail. There is no collision and no m_maxVel yet.
void INSTANCE_MoveAll(GameTracker *gameTracker) {
	const float seconds = std::min(gameTracker->seconds, 2.f / 30.f); // retail slows down instead of taking longer steps
	if (seconds <= 0.f)
		return;
	for (Instance *instance : InstanceManager::s_instances) {
		auto& ballistic = instance->ballisticComponent;
		if (ballistic.m_vel.IsZero3() && ballistic.m_accl.IsZero3())
			continue;
		INSTANCE_parabola_update(instance, seconds);
		G2Instance_Place(instance, instance->position, instance->rotation);
	}
}
