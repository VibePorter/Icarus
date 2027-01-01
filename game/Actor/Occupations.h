#pragma once
#include <cstdint>
#include <memory>
#include "cdcAnim/AnimGraphRun.h"

class Instance;
struct OccupationPlace;
namespace dtp { struct NpcAtAnchor; struct NpcOccupations; }
namespace cdc { struct Object; struct Occupation; }

// What the level gives a person to do while nothing happens, null without. Somebody who belongs to a chair, a
// railing or another anchor is away from it at first, and OCCUPATION_Update puts them there.
std::shared_ptr<const cdc::Occupation> OCCUPATION_Of(const Instance& person, cdc::AnimGraphHost::Place& place);
// Something to do from now on, at an anchor if there is one. False if that is not possible. `seconds` is how long
bool OCCUPATION_Begin(Instance& person, const dtp::NpcOccupations& list, const dtp::NpcAtAnchor *at, float& seconds);
void OCCUPATION_End(Instance& person);
// Where somebody has to go to begin at an anchor. False if it has no such place
bool OCCUPATION_GetArrival(const dtp::NpcAtAnchor& at, OccupationPlace& place);
void OCCUPATION_Update(); // once per frame, before the animations go on
// The object that has the animations of an occupation, null if it is not loaded
const cdc::Object *OCCUPATION_Object(uint32_t number);
