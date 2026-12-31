#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

// The timing of cinematics, like the 32-bit DXHRDC.exe (slots 0x604320, one that plays 0x481180).
//
// A level lists the names of its cinematics. Each is a .mul file with sound and, for each frame, where
// people, objects and the camera are. This runs their time and tells what happens. Nothing of them is
// shown or heard yet.

struct CinematicId {
	uint32_t index = 0; // in the list of the level
	uint16_t unit = 0; // id of the level
	bool operator==(const CinematicId& other) const { return index == other.index && unit == other.unit; }
};

// Frames in the file are numbered from 1. One more, the last, only says that it is over.
struct CinematicHeader {
	// From the start of the file until where the number of frames is
	static constexpr size_t bytes = 0x820;
	uint32_t frames = 0; // with the last one
	bool Read(const char *data, size_t size);
};

class CinematicHost {
public:
	virtual ~CinematicHost() = default;
	virtual bool Open(CinematicId id, uint32_t& frames) = 0; // false if there is none
	virtual void Started(CinematicId id) = 0;
	virtual bool UnitLoaded(uint16_t unit) = 0;
	// `event` is a CinematicEvent of a sequencer graph. It must not start or stop any
	virtual void Happened(CinematicId id, uint32_t event, uint32_t frame) = 0;
};

class Cinematics {
public:
	static constexpr size_t maxLoaded = 8;
	static constexpr float framesPerSecond = 30.f;

	explicit Cinematics(CinematicHost& host) : host(host) {}

	bool Load(CinematicId id); // also true if it is loaded already
	bool Start(CinematicId id); // loads it first if necessary
	void Stop(CinematicId id);
	void Skip(CinematicId id); // 0x47CF80
	void Update(float seconds);
	void Reset() { loaded.clear(); }

	bool IsLoaded(CinematicId id) const { return Find(id) != nullptr; }
	bool IsPlaying(CinematicId id) const; // 0x47C820
	float Time(CinematicId id) const; // in frames
	uint32_t Length(CinematicId id) const; // in frames

private:
	struct Cinematic {
		CinematicId id;
		uint32_t frames;
		uint32_t frame = 0; // the one that was announced, 0 before the first
		float seconds = 0.f;
		bool started = false;
	};
	CinematicHost& host;
	std::vector<Cinematic> loaded;

	const Cinematic *Find(CinematicId id) const;
};

// Those of the game, null without one. For scripts
extern Cinematics *g_cinematics;
