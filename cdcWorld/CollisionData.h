#pragma once
#include <cstdint>
#include <vector>
#include "cdcCollide/Collide.h"

struct HHull;
class Instance;
namespace cdc {
struct Object;
struct SectionRecord;
}

// What collision needs from data that keeps its serialized form on all platforms. Everything is looked up
// in the loaded files, and what is not found there counts as absent.

// Whether an NPC is one of the robots, which stop bodies with their own shapes: trait 5 (0x77FA20)
bool COLLISION_IsRobot(const cdc::Object& object);

// Bodies lying about only stop others if the level says so (0x6CF1E0)
bool COLLISION_IsSolidCorpse(const Instance& instance);

// Corners of the shape that a serialized geometry describes. Round ones get corners instead, which is not
// from retail. False if it is damaged or of a kind that no shipped file has.
bool COLLISION_HullPoints(const cdc::SectionRecord& record, uintptr_t geometry, std::vector<cdc::Vector>& points);

// Faces in the space of the hull. Read from its currently loaded file each time shapes are placed.
std::vector<cdc::CollideTriangle> COLLISION_HullFaces(const cdc::Object& object, const HHull& hull);
