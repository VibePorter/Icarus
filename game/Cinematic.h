#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

// The timing of cinematics, like the 32-bit DXHRDC.exe (slots 0x604320, one that plays 0x481180).
//
// A level lists the names of its cinematics. Each is a .mul file with sound and, for each frame, where
// people, objects and the camera are. This runs their time and tells what happens. CinematicStream.h
// reads the files.

struct CinematicId {
	uint32_t index = 0; // in the list of the level
	uint16_t unit = 0; // id of the level
	bool operator==(const CinematicId& other) const { return index == other.index && unit == other.unit; }
};

class CinematicHost {
public:
	virtual ~CinematicHost() = default;
	// False if there is none. Frames are numbered from 1. One more, the last, only says that it is over
	virtual bool Open(CinematicId id, uint32_t& frames) = 0;
	virtual void Started(CinematicId id) = 0;
	virtual bool UnitLoaded(uint16_t unit) = 0;
	// How much of its sound was played. False without sound, or after its end
	virtual bool SoundTime(CinematicId, float& /*seconds*/) { return false; }
	// `event` is a CinematicEvent of a sequencer graph. It must not start or stop any
	virtual void Happened(CinematicId id, uint32_t event, uint32_t frame) = 0;
	// Those who are in it stay where it leaves them, instead of going back to where they were
	virtual void Keep(CinematicId) {}
	// It no longer moves this instance
	virtual void Release(CinematicId, uint32_t /*instance*/) {}
};

class Cinematics {
public:
	static constexpr size_t maxLoaded = 8;
	static constexpr float framesPerSecond = 30.f;

	explicit Cinematics(CinematicHost& host) : host(host) {}

	bool Load(CinematicId id); // also true if it is loaded already
	bool Start(CinematicId id); // loads it first if necessary
	void Stop(CinematicId id);
	// Tells that it is skipped. It ends one update later, so that a graph with steps for both takes those for the skip. 0x47CF80
	void Skip(CinematicId id);
	void Keep(CinematicId id) { if (Find(id)) host.Keep(id); } // 0x4D8160
	void Release(CinematicId id, uint32_t instance) { if (Find(id)) host.Release(id, instance); } // 0x481040
	void Update(float seconds);
	void Reset() { loaded.clear(); }

	bool IsLoaded(CinematicId id) const { return Find(id) != nullptr; }
	bool IsPlaying(CinematicId id) const; // 0x47C820
	bool IsAnyPlaying() const;
	float Time(CinematicId id) const; // in frames
	uint32_t Length(CinematicId id) const; // in frames

private:
	struct Cinematic {
		CinematicId id;
		uint32_t frames;
		uint32_t frame = 0; // the one that was announced, 0 before the first
		float seconds = 0.f;
		bool started = false;
		uint8_t skipped = 0; // 1 after a skip, 2 after the next update
	};
	CinematicHost& host;
	std::vector<Cinematic> loaded;

	const Cinematic *Find(CinematicId id) const;
};

// Those of the game, null without one. For scripts
extern Cinematics *g_cinematics;
