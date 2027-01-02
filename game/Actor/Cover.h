#pragma once
#include <cstdint>
#include <functional>
#include <vector>
#include "cdcCollide/Collide.h"
#include "cdcMath/Math.h"
#include "game/dtp/markup.h"

// Where somebody can take cover. No engine dependencies. See docs/COVER.md

// From GlobalPlayerInfo, 1 metre is 316.056
struct CoverTuning {
	float bodyWidth = 252.845f, slack = 3.16056f; // 670 and 698, a run must be as wide as their difference
	float closest = 94.817f, farthest = 158.028f; // 680 and 684, outside of that one is no longer in cover
	float join = 31.6056f, straight = 5.f; // 6A8 and 6AC (degrees), segments that differ less go on as one
	float below = 94.817f, above = 107.465f; // 688 and 68C, how far the line may be below and above the feet
	float slope = 50.f; // 6B0, degrees
	float reach = 474.084f; // 6B4
	float angle = 145.f; // 6B8, degrees
	float memory = 0.3f; // 6BC, seconds for which the spot found last is preferred
	float nearEnd = 158.028f; // 6C0, closer to an end than that it goes to the end
	float middle = 126.422f; // 6C8, as wide is the part in the middle where the view chooses the end
	float wall = 126.422f; // 85C, distance to keep from the line
	float end = 126.422f; // 860, and from its ends
	float lean = 79.014f; // 758, one is at an end up to this far before the place where it stops
	float narrow = 347.661f; // 6FC, round a corner one goes to the far end of less than that
	float swapReach = 1896.33f, swapAngle = 20.f, swapTurn = 20.f; // 840, 848 and 84C, 844 (degrees)
	float still = 3.16056f; // 864, half of it is too little to move
};

// A line along the foot of what covers. The free side is on the right, going along it
struct CoverLine {
	std::vector<cdc::Vector> points; // in the world
	uint32_t id = 0; // stays the same while others come and go
	cdc::Vector Normal(uint32_t segment) const; // level, to the free side. 0x675D40
};

// Puts the points into the world. False if the markup is for something else, or has no line. 0x614A40
bool COVER_Line(const dtp::Markup& markup, CoverLine& out);

// The line around the foot of an object, from the box around it. Its free side is outside. 0x6FFFA0
bool COVER_Around(const cdc::CollideShape& box, CoverLine& out);

// The nearest place to `point` between `a` and `b` that keeps `end` from both, then `offset` along `normal`.
// At the height of the point, or `onLine` at that of the line. `point` itself if that is `still`. 0x675590
cdc::Vector COVER_Place(cdc::VectorArg point, cdc::VectorArg a, cdc::VectorArg b, cdc::VectorArg normal, float end, float offset, bool onLine, float still);

struct CoverView {
	cdc::Vector feet, eyes, look; // the last one has any length
};

struct CoverSpot {
	int32_t line = -1, segment = -1;
	float score = -1.f, distance = 0.f;
	explicit operator bool() const { return line >= 0; }
};

// The best segment of a line for somebody, -1 if there is none. `last` was found there a moment ago, or -1. 0x6785F0
CoverSpot COVER_Rate(const CoverLine& line, const CoverView& view, int32_t last, const CoverTuning& tuning);

// Whether another part of the line is in the way from `from` to `to`, which is on `segment`. 0x678090
bool COVER_Sees(const CoverLine& line, int32_t segment, cdc::VectorArg from, cdc::VectorArg to, const CoverTuning& tuning);

// How far one can go from a place without turning, over segments of any line that go on straight. What comes out of the
// wall ends it. 0x6766E0, without its checks against the collision of the level
struct CoverRun {
	cdc::Vector left, right, normal; // for somebody who faces the wall. On the line, not in front of it
	float Width() const;
};
CoverRun COVER_Run(const std::vector<CoverLine>& lines, int32_t line, int32_t segment, cdc::VectorArg point, const CoverTuning& tuning);

// Somebody who is in cover, or on the way there
struct CoverMove { // to another cover
	int32_t line = -1, segment = -1;
	float score = 0.f;
	bool gentle = false; // pushing sideways is enough to go round this corner. 0x692460
	uint32_t numPlaces = 0;
	cdc::Vector places[3]; // for the feet, on the way and where it ends
	explicit operator bool() const { return line >= 0; }
};
using CoverIsFree = std::function<bool(cdc::VectorArg from, cdc::VectorArg to)>;

// At the end of a run to which somebody turned. 0x696520 and 0x6965E0
bool COVER_IsAtEnd(const CoverRun& run, cdc::VectorArg feet, bool right, const CoverTuning& tuning);

// Round the corner at that end, or onto what stands close to it. 0x694760 with 0x6928D0, and 0x6766E0 for which are close
CoverMove COVER_Corner(const std::vector<CoverLine>& lines, const CoverRun& run, const CoverView& view, bool right,
	const CoverTuning& tuning, const CoverIsFree& isFree);

// Across a gap to cover that goes on in the same direction. 0x694380
CoverMove COVER_Swap(const std::vector<CoverLine>& lines, const CoverRun& run, const CoverView& view, bool right,
	const CoverTuning& tuning, const CoverIsFree& isFree);

// Somebody on the way to another cover
class CoverTravel {
public:
	void Begin(const std::vector<CoverLine>& lines, const CoverMove& to, cdc::VectorArg feet, float speed); // units per second
	void Stop() { on = false; }
	bool IsOn() const { return on; }
	// Where to go next, and whether that is it. Stops, and returns false, if the line is gone or it takes too long
	bool Update(const std::vector<CoverLine>& lines, cdc::VectorArg feet, float seconds, cdc::Vector& place, CoverSpot& arrived);

private:
	bool on = false;
	uint32_t line = 0, next = 0; // the id of the line
	float left = 0.f; // seconds until it gives up
	CoverMove move;
};

// Somebody in cover who shoots: they stand up behind something low, or step out at an end, and go back after that.
// Retail has animations for it (Cover_OverAim, Cover_CornerAim), so the limits and times here are our own
class CoverAim {
public:
	enum Way : uint8_t { None, Over, Left, Right };
	struct Input {
		cdc::Vector feet, look;
		bool low = false, crouched = false;
		bool aims = false; // wants to be out, also while the trigger is held
		bool pressed = false; // the trigger, in this frame
	};
	static Way Find(const CoverRun& run, const Input& input, const CoverTuning& tuning, const CoverIsFree& isFree);
	void Update(const CoverRun& run, const Input& input, float seconds, const CoverTuning& tuning, const CoverIsFree& isFree);
	void Stop() { *this = {}; }
	Way Out() const { return way; }
	bool IsReady() const { return ready; } // to shoot
	bool Fires() const { return fires; } // a shot for which the trigger was pressed on the way
	cdc::Vector Place() const { return place; } // for the feet, on the left and right

private:
	Way way = None;
	bool ready = false, waits = false, fires = false;
	float since = 0.f, idle = 0.f; // seconds since it began, and since nobody wanted it
	cdc::Vector place {};
};

class CoverStay {
public:
	// False if it is too narrow there
	bool Enter(const std::vector<CoverLine>& lines, const CoverSpot& spot, cdc::VectorArg feet, const CoverTuning& tuning);
	void Leave() { in = false; }
	bool IsIn() const { return in; }
	bool HasArrived() const { return in && arrived; }
	// Where the feet belong, at their own height. Leaves, and returns false, if they are somewhere else or the line is gone
	bool Update(const std::vector<CoverLine>& lines, cdc::VectorArg feet, float seconds, const CoverTuning& tuning, cdc::Vector& place);
	// The part of a direction that goes along the cover
	cdc::Vector Along(cdc::VectorArg direction) const;
	const CoverRun& Run() const { return run; }

private:
	bool IsNear(cdc::VectorArg a, cdc::VectorArg b, cdc::VectorArg feet, const CoverTuning& tuning) const; // 0x693F60

	bool in = false, arrived = false;
	uint32_t line = 0; // its id
	int32_t segment = -1;
	float seconds = 0.f; // on the way
	CoverRun run;
};

// The best one of all. `last` counts if it is younger than `memory`. 0x679650
CoverSpot COVER_Find(const std::vector<CoverLine>& lines, const CoverView& view, const CoverSpot& last, const CoverTuning& tuning);
