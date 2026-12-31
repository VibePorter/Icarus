#include <algorithm>
#include <cmath>
#include "Cinematic.h"
#include "cdcResource/SequencerData.h"

using Graph = cdc::SequencerGraph;

Cinematics *g_cinematics = nullptr;

const Cinematics::Cinematic *Cinematics::Find(CinematicId id) const {
	const auto it = std::find_if(loaded.begin(), loaded.end(), [&](auto& c) { return c.id == id; });
	return it == loaded.end() ? nullptr : &*it;
}

bool Cinematics::Load(CinematicId id) {
	if (const Cinematic *cinematic = Find(id)) {
		if (!cinematic->skipped)
			return true;
		Stop(id); // from the beginning again
	}
	Cinematic cinematic {id, 0};
	if (loaded.size() >= maxLoaded || !host.Open(id, cinematic.frames) || cinematic.frames < 2)
		return false;
	loaded.push_back(cinematic);
	return true;
}

bool Cinematics::Start(CinematicId id) {
	if (!Load(id))
		return false;
	auto& cinematic = const_cast<Cinematic&>(*Find(id));
	if (!cinematic.started) {
		cinematic.started = true;
		host.Started(id);
	}
	return true;
}

void Cinematics::Stop(CinematicId id) { // 0x4802C0
	const Cinematic *cinematic = Find(id);
	if (!cinematic)
		return;
	const bool playing = cinematic->frame != 0;
	loaded.erase(loaded.begin() + (cinematic - loaded.data()));
	if (playing)
		host.Happened(id, Graph::CinematicEnded, 0);
}

void Cinematics::Skip(CinematicId id) {
	auto *cinematic = const_cast<Cinematic*>(Find(id));
	if (!cinematic || cinematic->skipped)
		return;
	cinematic->skipped = 1;
	host.Happened(id, Graph::CinematicSkipped, 0);
}

bool Cinematics::IsPlaying(CinematicId id) const {
	const Cinematic *cinematic = Find(id);
	return cinematic && cinematic->frame && !cinematic->skipped;
}

bool Cinematics::IsAnyPlaying() const {
	return std::any_of(loaded.begin(), loaded.end(), [](auto& cinematic) { return cinematic.started; });
}

float Cinematics::Time(CinematicId id) const {
	const Cinematic *cinematic = Find(id);
	return cinematic ? cinematic->seconds * framesPerSecond : 0.f;
}

uint32_t Cinematics::Length(CinematicId id) const {
	const Cinematic *cinematic = Find(id);
	return cinematic ? cinematic->frames : 0;
}

void Cinematics::Update(float seconds) {
	for (size_t i = 0; i < loaded.size();) {
		Cinematic& cinematic = loaded[i];
		const CinematicId id = cinematic.id;
		if (cinematic.skipped) {
			if (cinematic.skipped++ == 1)
				++i;
			else
				Stop(id);
			continue;
		}
		if (!cinematic.started) {
			if (host.UnitLoaded(id.unit))
				++i;
			else
				loaded.erase(loaded.begin() + i);
			continue;
		}
		const bool first = !cinematic.frame;
		if (!first) {
			// The sound tells the time, and after its end the clock goes on (0x5E7120, 0x5FAE70). Its position
			// moves in steps, which would show in the picture, so small differences are made up for slowly.
			const float before = cinematic.seconds;
			cinematic.seconds += seconds;
			float sound;
			if (host.SoundTime(id, sound)) {
				const float ahead = sound - cinematic.seconds;
				cinematic.seconds = std::max(before, cinematic.seconds + (std::fabs(ahead) > .1f ? ahead : ahead * .1f));
			}
		}
		const uint32_t last = cinematic.frames - 1;
		const float now = cinematic.seconds * framesPerSecond;
		if (cinematic.frame == last && now >= float(last)) {
			Stop(id);
			continue;
		}
		// After a long update the last frame still comes before the end, for graphs that wait for one near it
		cinematic.frame = now >= float(last) ? last : uint32_t(now) + 1;
		const uint32_t frame = cinematic.frame;
		if (first)
			host.Happened(id, Graph::CinematicStarted, 0);
		host.Happened(id, Graph::CinematicFrame, frame);
		++i;
	}
}
