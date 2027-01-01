#include <cmath>
#include <cstdio>
#include <iterator>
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
#include "cdcWorld/GameTracker.h"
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
struct Current { uint32_t graph; float seconds; }; // those of scripts end by themselves, 0 for others
std::unordered_map<uint32_t, Current> current; // the same

// Where a person is who is there when the level starts, or who arrives. False if there is no such marker
bool find(Instance *anchor, uint32_t sectionId, bool arrives, OccupationPlace& place, bool& there) {
	uint32_t part = 0;
	const auto *prop = anchor ? UBEROBJECT_GetSectionProp(anchor->introUniqueID, sectionId, part) : nullptr;
	Instance *section = prop ? Instance::Find(part) : nullptr;
	// 0x651D20, called by 0x7A7F30 and 0x798020
	there = !arrives && prop && prop->occupiedMarker >= 0;
	const uint32_t id = !prop ? 0 : there ? prop->occupiedMarker : prop->arrivalMarker;
	const HMarker *marker = nullptr;
	int32_t segment = 0;
	if (section && prop->modelIndex < section->GetNumModels()) {
		const uint32_t number = InstanceMarkers::Find(section->GetModels()[prop->modelIndex], id);
		if (number != InstanceMarkers::none)
			marker = section->markers.Get(section->GetModels(), section->GetNumModels(), prop->modelIndex, number, segment);
	}
	if (!marker || segment != 0) // all known ones are on the root, which is where the instance is
		return false;
	place = OCCUPATION_PlaceAt(section->position, section->rotation, *marker);
	return true;
}

// Puts a person at their anchor. False if they can't go there, now or ever
bool place(Instance *person, Instance *anchor, Anchored& at, bool arrives) {
	OccupationPlace to;
	bool there;
	if (!find(anchor, at.section, arrives, to, there)) {
		fprintf(stderr, "Occupation: anchor %x has no usable marker, so person %x stands where they are\n", at.anchor, person->introUniqueID);
		return false;
	}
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
	if (!arrives)
		fprintf(stderr, "Occupation: person %x is at anchor %x\n", person->introUniqueID, at.anchor);
	return true;
}

// 0x64EF70. TODO: with several, retail changes when the time of one is over
std::shared_ptr<const Occupation> choose(const dtp::NpcOccupations& list, const dtp::NpcOccupation *&chosen) {
	chosen = nullptr;
	if (!list.entries)
		return nullptr;
	double sum = 0;
	for (uint32_t i = 0; i < list.count; i++)
		sum += list.entries[i].weight;
	double left = AnimGraphRun::Random() * sum;
	for (uint32_t i = 0; i < list.count && !(chosen && left < 0); i++)
		if (list.entries[i].weight)
			chosen = list.entries + i, left -= chosen->weight;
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
	return graph;
}

}

void OCCUPATION_Update() {
	for (auto it = current.begin(); it != current.end();) {
		Instance *person = Instance::Find(it->first);
		const bool isGone = !person || !person->animComponentV2 || person->animComponentV2->HasFallen();
		float& left = it->second.seconds;
		const bool isOver = !isGone && left > 0.f && (left -= gameTrackerX.seconds) <= 0.f;
		++it;
		if (isGone)
			current.erase(std::prev(it));
		else if (isOver)
			OCCUPATION_End(*person); // erases it
	}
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
			if (!place(person, anchor, at, false)) {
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
	current.erase(person.introUniqueID);
	const auto *intro = static_cast<const dtp::IntroDataNpc*>(person.introData);
	if (!intro || intro->type != dtp::IntroDataNpc::kType || intro->start != dtp::IntroDataNpc::Occupied || !intro->behaviour)
		return nullptr;
	const dtp::NpcBehaviour& behaviour = *intro->behaviour;
	const bool atAnchor = behaviour.kind == dtp::NpcBehaviour::AtAnchor;
	if (behaviour.kind != dtp::NpcBehaviour::Here && !atAnchor) {
		fprintf(stderr, "Occupation: behaviour %u of person %x is not known\n", behaviour.kind, person.introUniqueID);
		return nullptr;
	}
	const dtp::NpcOccupations *list = !atAnchor ? behaviour.here : behaviour.atAnchor ? &behaviour.atAnchor->list : nullptr;
	const dtp::NpcOccupation *chosen;
	auto graph = list ? choose(*list, chosen) : nullptr;
	if (graph)
		current[person.introUniqueID] = {chosen->graph, 0.f};
	if (graph && atAnchor) {
		anchored[person.introUniqueID] = {behaviour.atAnchor->anchor, behaviour.atAnchor->section};
		place = AnimGraphHost::Place::Away;
	}
	return graph;
}

bool OCCUPATION_Begin(Instance& person, const dtp::NpcOccupations& list, const dtp::NpcAtAnchor *at, float& seconds) {
	const dtp::NpcOccupation *chosen;
	auto graph = person.animComponentV2 ? choose(list, chosen) : nullptr;
	if (!graph)
		return false;
	OCCUPATION_End(person);
	if (at) {
		Anchored to {at->anchor, at->section, true};
		Instance *anchor = Instance::Find(at->anchor);
		if (!anchor || !::place(&person, anchor, to, true))
			return false;
		anchored[person.introUniqueID] = to;
	}
	seconds = chosen->min + (chosen->max - chosen->min) * AnimGraphRun::Random();
	person.animComponentV2->SetOccupation(std::move(graph));
	current[person.introUniqueID] = {chosen->graph, 0.f};
	return true;
}

bool OCCUPATION_Begin(Instance& person, uint32_t graph, float seconds) { // 0x6525B0, 0x651010
	dtp::NpcOccupation entry {};
	entry.graph = graph, entry.weight = 100, entry.min = entry.max = seconds;
	dtp::NpcOccupations list {};
	list.count = 1, list.entries = &entry;
	if (graph >= 0x18000 || !OCCUPATION_Begin(person, list, nullptr, seconds))
		return false;
	current[person.introUniqueID].seconds = seconds;
	return true;
}

uint32_t OCCUPATION_Current(const Instance& person) {
	const auto it = current.find(person.introUniqueID);
	return it == current.end() ? ~0u : it->second.graph;
}

void OCCUPATION_End(Instance& person) {
	anchored.erase(person.introUniqueID);
	current.erase(person.introUniqueID);
	if (!person.animComponentV2)
		return;
	person.animComponentV2->SetOccupation(nullptr);
	person.animComponentV2->SetPlace(AnimGraphHost::Place::Arrived);
}

bool OCCUPATION_GetArrival(const dtp::NpcAtAnchor& at, OccupationPlace& place) {
	bool there;
	return find(Instance::Find(at.anchor), at.section, true, place, there);
}
