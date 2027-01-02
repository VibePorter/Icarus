#pragma once
#include <cstdint>
#include <vector>
#include "cdcMath/Math.h"

namespace cdc {

struct SectionRecord;

// How loud sounds are at a distance. The values come from globalsoundinfo.drm, these are those of the game
struct SoundDistances {
	float radius = 3160.556f; // of sounds that have none
	float nearest = 158.028f; // they get no louder than here
	float closing = 4740.834f; // the way gets longer by this much each time the openness of a room halves
	uint8_t volume[16] {0xFF, 0xD2, 0xA5, 0x7F, 0x64, 0x4F, 0x40, 0x34, 0x2B, 0x24, 0x1D, 0x16, 0x10, 0x0B, 0x05, 0x00};
	uint8_t direct[16] {0x00, 0x11, 0x22, 0x32, 0x43, 0x54, 0x65, 0x76, 0x87, 0x97, 0xA8, 0xB9, 0xCA, 0xDB, 0xEC, 0xFC};
	uint8_t reverb[16] {0xAF, 0x9B, 0x86, 0x71, 0x5F, 0x51, 0x47, 0x40, 0x3A, 0x35, 0x31, 0x2D, 0x29, 0x26, 0x22, 0x1E};

	float RadiusOf(float authored) const { return authored < 0.f ? radius : authored; } // 0x5E69C0. Zero is heard everywhere
	float At(const uint8_t (&curve)[16], float distance, float radius) const; // 0x5E6950
};

extern SoundDistances gSoundDistances;

// The rooms of the loaded levels, through which sound reaches the listener: around corners, and quieter through
// a closed door. Each room is a box, portals join it to others, and its openness says how well it lets sound through.
// A door usually is a small room of its own. Retail also joins the rooms of two levels, which needs levels that are
// moved together. Here sound between two levels takes the straight way.
class SoundRooms {
public:
	struct Portal {
		uint32_t to; // another room of the level
		Vector3 center;
		std::vector<Vector3> points; // a convex polygon
	};
	struct Room {
		int32_t id; // -1 for none
		float openness; // 0 to 1
		float planes[6][4]; // inside if all are below zero
		std::vector<Portal> portals;
	};
	struct Heard {
		bool isHeard; // whether there is a way that is not too long
		Vector3 direction; // from the listener, of length 1 or 0
		float distance; // along the way, with closed doors in it
	};
	struct Change { uint32_t unit; int32_t room; float openness; };

	// `address` is Level + 0x28. `record` is null for data whose pointers are patched in place.
	// The unit has no rooms if the data is malformed
	bool Load(const SectionRecord *record, uintptr_t address, uint32_t unit);
	void Remove(uint32_t unit);

	float Openness(uint32_t unit, int32_t room) const; // -1 if there is no such room
	void SetOpenness(uint32_t unit, int32_t room, float openness, float seconds = 0.f); // 0x70C4C0
	void Update(float seconds); // 0x70D530

	// What was changed, also in levels that are not loaded at the moment. Fades count as done
	const std::vector<Change>& GetChanges() const { return changes; }
	void Restore(const std::vector<Change>& from);

	Heard Hear(const Vector3& listener, const Vector3& sound, float radius, const SoundDistances& distances = gSoundDistances);

	static Vector3 Nearest(const std::vector<Vector3>& polygon, const Vector3& from, const Vector3& to); // to this line. 0x495AE0

private:
	struct Level {
		uint32_t unit;
		std::vector<Room> rooms;
		std::vector<float> authored; // openness
	};
	struct Place { uint32_t level, room; };
	struct Fade { uint32_t unit; int32_t room; float to, left; };
	struct Step { uint32_t room, portal; int32_t before; float length; bool isDone; }; // through a portal of that room

	std::vector<Level> levels;
	std::vector<Change> changes;
	std::vector<Fade> fades;

	// The ways from the listener to all portals, which all sounds of a frame share
	std::vector<Step> steps;
	std::vector<uint32_t> starts; // rooms the listener is in
	Vector3 searchedFrom {};
	float searchedClosing = 0.f;
	uint32_t searchedLevel = 0;
	bool isSearched = false;

	Room *Find(uint32_t unit, int32_t room);
	bool FindPlace(const Vector3& at, Place& place) const;
	void Search(const Vector3& listener, Place place, float closing);
};

extern SoundRooms gSoundRooms;

}
