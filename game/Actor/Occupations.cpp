#include <cstdio>
#include "Occupations.h"
#include "cdcAnim/AnimGraphRun.h"
#include "cdcObjects/ObjectManager.h"
#include "cdcResource/DTPTypes.h"
#include "cdcResource/OccupationData.h"
#include "cdcResource/SectionRecord.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/Object.h"
#include "game/dtp/objecttypes/npcintro.h"

using namespace cdc;

const Object *OCCUPATION_Object(uint32_t number) {
	const ObjectTracker *tracker = getByObjectListIndex(number);
	return tracker ? tracker->objBlob : nullptr;
}

std::shared_ptr<const Occupation> OCCUPATION_Of(const Instance& person) {
	const auto *intro = static_cast<const dtp::IntroDataNpc*>(person.introData);
	if (!intro || intro->type != dtp::IntroDataNpc::kType || !intro->numBehaviours || !intro->behaviours)
		return nullptr;
	const dtp::NpcBehaviour& behaviour = intro->behaviours[0]; // there never is a second one
	if (behaviour.kind != dtp::NpcBehaviour::Here) {
		static bool known = false;
		if (!known)
			fprintf(stderr, "Occupation: going to a chair, a railing or another place is not implemented, so person %x and others stand where they are\n", person.introUniqueID);
		known = true;
		return nullptr;
	}
	const dtp::NpcOccupations *list = behaviour.here;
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
	return graph;
}
