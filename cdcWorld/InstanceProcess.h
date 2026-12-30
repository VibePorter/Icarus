#pragma once

class Instance;
struct GameTracker;

// The parts of a frame in which objects act, in the order of retail (0x631190). Animations are updated
// between the first two, and poses and collision after the last. Each part uses GameTracker::seconds.

// Calls the process function of each object. Objects that are created meanwhile wait for the next frame.
void INSTANCE_ProcessAll(GameTracker*); // 0x608E30
// Moves the objects that have a velocity or acceleration
void INSTANCE_MoveAll(GameTracker*);
// Calls the additionalCollide function of each object, unless the game stands still
void INSTANCE_AdditionalCollideAll(GameTracker*); // 0x607240

// Removes the instance after the process functions ran. They have to use this instead of ReallyRemoveInstance.
void INSTANCE_PlainDeath(Instance*); // 0x606E40
