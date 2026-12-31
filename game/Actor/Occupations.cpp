#include <cmath>
#include <cstdio>
#include <unordered_map>
#include "OccupationPlace.h"
#include "Occupations.h"
#include "cdcAnim/AnimComponentV2.h"
#include "cdcAnim/AnimGraphRun.h"
#include "cdcMath/VectorInlines.h"
#include "cdcObjects/ObjectManager.h"
#include "cdcObjects/UberObject.h"
#include "cdcResource/DTPTypes.h"
#include "cdcResource/OccupationData.h"
#include "cdcResource/SectionRecord.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/InstncG2.h"
#include "cdcWorld/Object.h"
#include "game/dtp/objecttypes/npcintro.h"
#include "cdc/dtp/objecttypes/uberobject.h"

using namespace cdc;

namespace {

constexpr float metre = 316.05f;
constexpr float farthest = 30.f * metre; // ours: a person who is farther from an anchor stays where they are

struct Anchored {
	uint32_t anchor, section;
	bool placed = false;
	Vector position {};
	AnimGraphHost::Place arrival {};
};
std::unordered_map<uint32_t, Anchored> anchored; // people by id

// Puts a person at their anchor. False if they can't go there, now or ever
bool place(Instance *person, Instance *anchor, Anchored& at) {
	uint32_t part = 0;
	const auto *prop = UBEROBJECT_GetSectionProp(at.anchor, at.section, part);
	Instance *section = prop ? Instance::Find(part) : nullptr;
	// Who is there when the level starts did not have to arrive. 0x651D20, called by 0x7A7F30
	const bool there = prop && prop->occupiedMarker >= 0;
	const uint32_t id = !prop ? 0 : there ? prop->occupiedMarker : prop->arrivalMarker;
	const HMarker *marker = nullptr;
	int32_t segment = 0;
	if (section && prop->modelIndex < section->GetNumModels()) {
		const uint32_t number = InstanceMarkers::Find(section->GetModels()[prop->modelIndex], id);
		if (number != InstanceMarkers::none)
			marker = section->markers.Get(section->GetModels(), section->GetNumModels(), prop->modelIndex, number, segment);
	}
	if (!marker || segment != 0) { // all known ones are on the root, which is where the instance is
		fprintf(stderr, "Occupation: anchor %x has no usable marker %u, so person %x stands where they are\n", at.anchor, id, person->introUniqueID);
		return false;
	}
	const OccupationPlace to = OCCUPATION_PlaceAt(section->position, section->rotation, *marker);
	const float away = std::hypot(to.position.x - person->position.x, to.position.y - person->position.y, to.position.z - person->position.z);
	if (!(away <= farthest)) {
		fprintf(stderr, "Occupation: anchor %x is %.0f m from person %x, who stands where they are\n", at.anchor, away / metre, person->introUniqueID);
		return false;
	}
	Vector3 position = person->position;
	for (int i = 0; i < 3; i++)
		position.vec128[i] = to.position.vec128[i];
	G2Instance_Place(person, position, Euler {0.f, 0.f, to.yaw});
	person->oldPosition = person->position; // nobody walked
	at.position = to.position;
	at.arrival = there ? AnimGraphHost::Place::There : AnimGraphHost::Place::Arrived;
	fprintf(stderr, "Occupation: person %x is at anchor %x\n", person->introUniqueID, at.anchor);
	return true;
}

}

void OCCUPATION_Update() {
	for (auto it = anchored.begin(); it != anchored.end();) {
		Instance *person = Instance::Find(it->first);
		Anchored& at = it->second;
		if (!person || !person->animComponentV2 || person->animComponentV2->HasFallen()) {
			it = anchored.erase(it);
			continue;
		}
		if (!at.placed) {
			Instance *anchor = Instance::Find(at.anchor);
			if (!anchor) { // it may come later
				++it;
				continue;
			}
			if (!place(person, anchor, at)) {
				it = anchored.erase(it);
				continue;
			}
			at.placed = true;
		}
		// A cinematic, script or graph can move them away. TODO: they do not go back by themselves
		const float away = std::hypot(at.position.x - person->position.x, at.position.y - person->position.y, at.position.z - person->position.z);
		person->animComponentV2->SetPlace(away < 0.1f * metre ? at.arrival : AnimGraphHost::Place::Away);
		++it;
	}
}

const Object *OCCUPATION_Object(uint32_t number) {
	const ObjectTracker *tracker = getByObjectListIndex(number);
	return tracker ? tracker->objBlob : nullptr;
}

std::shared_ptr<const Occupation> OCCUPATION_Of(const Instance& person, AnimGraphHost::Place& place) {
	anchored.erase(person.introUniqueID);
	const auto *intro = static_cast<const dtp::IntroDataNpc*>(person.introData);
	if (!intro || intro->type != dtp::IntroDataNpc::kType || !intro->numBehaviours || !intro->behaviours)
		return nullptr;
	const dtp::NpcBehaviour& behaviour = intro->behaviours[0]; // there never is a second one
	const bool atAnchor = behaviour.kind == dtp::NpcBehaviour::AtAnchor;
	if (behaviour.kind != dtp::NpcBehaviour::Here && !atAnchor) {
		fprintf(stderr, "Occupation: behaviour %u of person %x is not known\n", behaviour.kind, person.introUniqueID);
		return nullptr;
	}
	const dtp::NpcOccupations *list = !atAnchor ? behaviour.here : behaviour.atAnchor ? &behaviour.atAnchor->list : nullptr;
	if (!list || !list->entries)
		return nullptr;
	// 0x64EF70. TODO: with several, retail changes after a while. No list of the opening level has more than one
	double sum = 0;
	for (uint32_t i = 0; i < list->count; i++)
		sum += list->entries[i].weight;
	double left = AnimGraphRun::Random() * sum;
	const dtp::NpcOccupation *chosen = nullptr;
	for (uint32_t i = 0; i < list->count && !(chosen && left < 0); i++)
		if (list->entries[i].weight)
			chosen = list->entries + i, left -= chosen->weight;
	const void *payload = chosen ? DTPDataSection::getPointer(chosen->graph) : nullptr;
	if (!payload)
		return nullptr;
	auto graph = std::make_shared<Occupation>();
#ifdef ICARUS_NATIVE_RESOURCES
	const auto *converted = getDtp<Occupation>(chosen->graph);
	if (converted)
		*graph = *converted;
	const bool good = converted;
#else
	const bool good = readOccupation(SectionRecord(), reinterpret_cast<uintptr_t>(payload), DTPDataSection::getSize(chosen->graph), *graph);
#endif
	if (!good) {
		fprintf(stderr, "Occupation: graph %x is malformed\n", chosen->graph);
		return nullptr;
	}
	if (atAnchor) {
		anchored[person.introUniqueID] = {behaviour.atAnchor->anchor, behaviour.atAnchor->section};
		place = AnimGraphHost::Place::Away;
	}
	return graph;
}
