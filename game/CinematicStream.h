#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>
#include "cdcMath/Math.h"

// What a cinematic file has for each frame, like the 32-bit DXHRDC.exe (description 0x480370, frames 0x481180).
//
// The file consists of segments with sound, faces, or the positions of everything in the cinematic. The
// first segment of the last kind begins with a description of who has which channels. Each has one frame,
// where a channel is a number that is stored only when it changes.
//
// Only the camera is evaluated so far. People and objects are described, but their channels aren't used.

class CinematicSource {
public:
	virtual ~CinematicSource() = default;
	virtual bool Read(uint32_t offset, char *data, uint32_t size) = 0;
};

// Where the level has the object that a cinematic is placed at
struct CinematicPlace {
	float rotation[3]; // Euler angles
	float position[3];
};

struct CinematicView {
	cdc::Matrix matrix; // from the world to right, up and forward
	cdc::Vector position;
	float fov = 0.f; // horizontal, radians
	float VerticalFov(float aspect) const;
};

class CinematicStream {
public:
	// `unit` and `object` are indices into the list of ids of the cinematic, see CinematicIds
	struct Anchor { int32_t unit, object; uint32_t channel; };
	struct Actor { int32_t object; uint32_t bones, channel; };
	struct Camera { uint32_t channel; };

	std::vector<Anchor> anchors;
	std::vector<Actor> actors;
	std::vector<Camera> cameras;
	uint32_t frames = 0; // with the last one, which only says that it is over

	// The source must outlive this
	bool Open(CinematicSource& source, uint32_t size);

	// Goes on until `frame`, from 1, is the current one and the next one is known. Never goes back.
	// False if the file is malformed or can't be read. Then the last good frame remains.
	bool Advance(uint32_t frame);

	// Places everything relative to an object of the level. Remains until the next call.
	void Place(const Anchor& anchor, const CinematicPlace& place);

	// `fraction` is how much of the way to the next frame is done. False without a camera or frame.
	bool View(float fraction, CinematicView& view) const;

private:
	struct Channel {
		float previous = 0.f, current = 0.f;
		uint32_t repeat = 0; // for how many more frames
		bool changes = false; // in each of them
	};
	struct Segment { uint32_t offset = 0, size = 0; };

	CinematicSource *source = nullptr;
	uint32_t size = 0, position = 0; // of the file, and of its next segment
	std::vector<char> window; // the part of the file that was read last
	uint32_t windowStart = 0;
	std::vector<Channel> channels;
	uint32_t decoded = 0; // how many frames were read
	bool failed = false;
	cdc::Matrix world = cdc::identity4x4;

	const char *Bytes(uint32_t offset, uint32_t count);
	bool Next(Segment& segment);
	bool Describe(const char *data, uint32_t size, uint32_t& end);
	bool Decode(const char *data, uint32_t size);
};

// The root of the resource of a cinematic: another id, the size of the list with this word, then the ids
bool CinematicIds(const std::vector<uint32_t>& root, std::vector<uint32_t>& ids);
