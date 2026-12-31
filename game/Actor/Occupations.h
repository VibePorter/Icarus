#pragma once
#include <cstdint>
#include <memory>

class Instance;
namespace cdc { struct Object; struct Occupation; }

// What the level gives a person to do while nothing happens, null without
std::shared_ptr<const cdc::Occupation> OCCUPATION_Of(const Instance& person);
// The object that has the animations of an occupation, null if it is not loaded
const cdc::Object *OCCUPATION_Object(uint32_t number);
