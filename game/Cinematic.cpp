#include <algorithm>
#include <cstring>
#include "Cinematic.h"
#include "cdcResource/SequencerData.h"

using Graph = cdc::SequencerGraph;

Cinematics *g_cinematics = nullptr;

bool CinematicHeader::Read(const char *data, size_t size) {
	frames = 0;
	if (!data || size < bytes)
		return false;
	uint32_t segment[8]; // type and size of the first segment, then its data
	std::memcpy(segment, data + 0x800, sizeof(segment));
	// The segment begins with a name, a version, the size of the description of everybody in it, and the
	// number of frames
	if (segment[0] != 1 || segment[1] < 16 || segment[4] != 0x43494E45 || segment[5] != 13 || segment[7] < 2)
		return false;
	frames = segment[7];
	return true;
}

const Cinematics::Cinematic *Cinematics::Find(CinematicId id) const {
	const auto it = std::find_if(loaded.begin(), loaded.end(), [&](auto& c) { return c.id == id; });
	return it == loaded.end() ? nullptr : &*it;
}

bool Cinematics::Load(CinematicId id) {
	if (Find(id))
		return true;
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
	if (!Find(id))
		return;
	host.Happened(id, Graph::CinematicSkipped, 0);
	Stop(id);
}

bool Cinematics::IsPlaying(CinematicId id) const {
	const Cinematic *cinematic = Find(id);
	return cinematic && cinematic->frame;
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
		if (!cinematic.started) {
			if (host.UnitLoaded(id.unit))
				++i;
			else
				loaded.erase(loaded.begin() + i);
			continue;
		}
		const bool first = !cinematic.frame;
		if (!first)
			cinematic.seconds += seconds;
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
