#pragma once
#include <vector>
#include "cdc/dtp/soundplex.h"
#include "SoundPlex.h"

namespace cdc {

class VoiceImpl;

// A wave that usually repeats, and another one for its end, such as automatic fire and its last shot. The end begins
// at one of several points of the first wave, on the very sample where that stops. There is no crossfade.
class SoundPlexStitching : public SoundPlex { // 0xAB2C18
public:
	SoundPlexStitching(
		const dtp::SoundPlex::Stitching& data,
		Controls *controls,
		Controls3d *controls3d,
		SoundOwner *owner);
	~SoundPlexStitching() override;

	SoundPlex *Update(float) override;
	void End(EndType) override; // goes over to the end, k6 stops at once

	struct Switch { int point; uint64_t at; }; // point -1: stop there, and nothing follows
	// For a wave that began at `start`, takes `length` and has been updated for `elapsed`. All times are of the mix
	// clock, and nothing can begin before `now`.
	static Switch FindSwitch(
		const std::vector<dtp::SoundPlex::Stitching::Point>& points,
		uint64_t start, uint64_t length, uint64_t elapsed, uint64_t now);

private:
	// Copies, as the data can go away before the sound. Retail has a list of parts as well, but never goes to a second one
	dtp::SoundPlex::Stitching::Part m_part {};
	std::vector<dtp::SoundPlex::Stitching::Point> m_points;

	VoiceImpl *m_first = nullptr, *m_second = nullptr;
	uint64_t m_start = 0, m_length = 0; // of the first
	float m_elapsed = 0.f;
	bool m_begun = false, m_switched = false;

	VoiceImpl *Start(uint32_t wave, uint64_t at, uint64_t *length);
	void SetState(uint32_t state) { m_state = (m_state & ~0xFu) | state; }
};

}
