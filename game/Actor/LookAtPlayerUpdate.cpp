#include <algorithm>
#include <cmath>
#include <unordered_map>
#include "LookAtPlayer.h"
#include "cdc/dtp/npcmovement.h"
#include "cdcAnim/AnimComponentV2.h"
#include "cdcAnim/AnimGraph.h"
#include "cdcAnim/AnimGraphRun.h"
#include "cdcCollide/Walk.h"
#include "cdcResource/DTPTypes.h"
#include "cdcWorld/CollisionWorld.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/InstanceManager.h"
#include "cdcWorld/Object.h"
#include "game/dtp/objecttypes/globaldatabase.h"

// People turn towards a player who comes near and whom they see. Retail has more occasions, which are
// other rules in the same table: talking, scripts and scenes. They do not exist here.
//
// Not from retail: what a person sees. Retail asks its system for senses, here the player has to be in
// the half in front and in plain sight. Hiding does not exist, and for a state of the player that is not
// known (0x25) retail has a rule of its own.

using namespace cdc;

extern GlobalDatabase *globalDatabase;

static const dtp::NpcSettings *getSettings(const Object *object) {
	const dtp::NpcMovement *data = object && object->dtpData ? AnimGraph_Movement(*object->dtpData) : nullptr;
	// TODO: the data of an intro can name other settings (at 0x38, if its type is 0x409)
#ifdef ICARUS_NATIVE_RESOURCES
	return data && data->settings ? getDtp<dtp::NpcSettings>(data->settings) : nullptr;
#else
	return data ? data->settings : nullptr;
#endif
}

static uint32_t roll() {
	return std::min(1 + uint32_t(AnimGraphRun::Random() * 100.f), 100u);
}

constexpr float eyesOfPeople = 553.f; // bone 92 in the skeleton of Megan at rest, taken for everybody

static bool sees(const Instance& person, const Instance& player, VectorArg eyes) {
	const Vector to = eyes + -person.position;
	const float z = person.rotation.z;
	if (to.x * std::sin(z) - to.y * std::cos(z) <= 0.f) // people face -y
		return false;
	const Vector from = person.position + Vector {0.f, 0.f, eyesOfPeople, 0.f};
	const uint32_t ignored[] {uint32_t(person.introUniqueID), uint32_t(player.introUniqueID)};
	CollisionHit hit;
	return !COLLISION_Line(from, eyes, {CollisionQuery::SIGHT, ignored, 2}, hit);
}

void UpdateLookAtPlayer(Instance *player, VectorArg feet, VectorArg eyes, float seconds) {
	struct Person {
		LookAtPlayer look;
		uint32_t seen = 0;
	};
	static std::unordered_map<int32_t, Person> people; // by id
	static uint32_t frame = 0;
	frame++;
	for (Instance *instance : InstanceManager::s_instances) {
		if (instance->objectFamilyId != 0x53 || !instance->animComponentV2 || !instance->animComponentV2->HasGraph())
			continue;
		const dtp::NpcSettings *settings = globalDatabase ? getSettings(instance->object) : nullptr;
		if (!settings)
			continue;
		Person& person = people[instance->introUniqueID];
		person.seen = frame;
		float distance = INFINITY;
		if (player) {
			const Vector to = feet + -instance->position;
			distance = std::sqrt(to.x * to.x + to.y * to.y + to.z * to.z);
		}
		const dtp::LookAtRule *rule = person.look.Update(*globalDatabase, *settings, distance,
			distance <= settings->nearDistance && sees(*instance, *player, eyes), seconds, roll);
		AnimLook look;
		if (rule) {
			look = AnimLook::Make(*rule, eyes, globalDatabase->lookAtGains, globalDatabase->lookAtTunings,
				globalDatabase->lookAtTunings ? globalDatabase->numLookAtTunings : 0);
		}
		instance->animComponentV2->SetLook(look);
	}
	for (auto it = people.begin(); it != people.end();)
		it = it->second.seen == frame ? std::next(it) : people.erase(it);
}
