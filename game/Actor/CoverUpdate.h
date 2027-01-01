#pragma once
#include "Cover.h"

// The player in cover, at the lines of all loaded levels (Cover.h). See docs/COVER.md
// Ours: which wall is too low to stand behind, and how fast one gets there.
struct PlayerCoverInput {
	CoverView view;
	bool able = false; // on the ground, and not in a cinematic
	bool pressed = false, held = false; // the key for cover
	bool movePressed = false, moveHeld = false; // the key to another cover
	cdc::Vector wish {}; // where one wants to go
	bool holdToStay = true; // otherwise the key enters and leaves
};

class PlayerCover {
public:
	void Update(const PlayerCoverInput& input, float seconds); // once per frame, before the player walks
	void Leave() { stay.Leave(); travel.Stop(); corner = swap = {}; }

	bool IsIn() const { return stay.IsIn() || travel.IsOn(); }
	// What the key does now: with both, a short press swaps and a long one goes round the corner
	bool CanRoundCorner() const { return bool(corner); }
	bool CanSwap() const { return bool(swap); }
	bool UsesMoveKey() const { return travel.IsOn() || corner || swap || holds >= 0.f; }
	bool CanEnter() const { return !IsIn() && found; }
	bool HasArrived() const { return stay.HasArrived(); }
	bool IsLow() const { return IsIn() && low; } // one has to crouch there
	const cdc::Vector& Place() const { return place; } // where the feet belong
	cdc::Vector Along(cdc::VectorArg direction) const { return travel.IsOn() ? cdc::Vector {} : stay.Along(direction); }

private:
	void Look(const PlayerCoverInput& input); // for other cover
	void Go(const CoverMove& to, const PlayerCoverInput& input);

	CoverTuning tuning;
	std::vector<CoverLine> lines;
	CoverStay stay;
	CoverTravel travel;
	CoverMove corner, swap;
	float holds = -1.f; // seconds for which the key is down, -1 if it did its work
	CoverSpot found;
	uint32_t foundLine = 0; // its id
	float age = 0.f; // seconds since it was found
	bool low = false;
	cdc::Vector place {};
};
