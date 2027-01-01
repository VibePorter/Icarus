#pragma once
#include "Cover.h"

// The player in cover, at the lines of all loaded levels (Cover.h). See docs/COVER.md
// Ours: which wall is too low to stand behind, and how fast one gets there.
struct PlayerCoverInput {
	CoverView view;
	bool able = false; // on the ground, and not in a cinematic
	bool pressed = false, held = false; // the key for cover
	bool holdToStay = true; // otherwise the key enters and leaves
};

class PlayerCover {
public:
	void Update(const PlayerCoverInput& input, float seconds); // once per frame, before the player walks
	void Leave() { stay.Leave(); }

	bool IsIn() const { return stay.IsIn(); }
	bool CanEnter() const { return !stay.IsIn() && found; }
	bool HasArrived() const { return stay.HasArrived(); }
	bool IsLow() const { return stay.IsIn() && low; } // one has to crouch there
	const cdc::Vector& Place() const { return place; } // where the feet belong
	cdc::Vector Along(cdc::VectorArg direction) const { return stay.Along(direction); }

private:
	CoverTuning tuning;
	std::vector<CoverLine> lines;
	CoverStay stay;
	CoverSpot found;
	uint32_t foundLine = 0; // its id
	float age = 0.f; // seconds since it was found
	bool low = false;
	cdc::Vector place {};
};
