#pragma once
#include <cstdint>
#include <memory>
#include "cdcAnim/AnimGraphRun.h"

class Instance;
namespace cdc { struct Object; struct Occupation; }

// What the level gives a person to do while nothing happens, null without. Somebody who belongs to a chair, a
// railing or another anchor is away from it at first, and OCCUPATION_Update puts them there.
std::shared_ptr<const cdc::Occupation> OCCUPATION_Of(const Instance& person, cdc::AnimGraphHost::Place& place);
void OCCUPATION_Update(); // once per frame, before the animations go on
// The object that has the animations of an occupation, null if it is not loaded
const cdc::Object *OCCUPATION_Object(uint32_t number);
