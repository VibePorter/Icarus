#pragma once
#include <memory>

namespace cdc {

class MultiplexStreamImpl;

// The sound of a cinematic, from the same file as its picture. It has no place in the world, like in
// retail, whose slots give their voices no 3D controls (0x604290).
class CinematicSound {
	const std::unique_ptr<MultiplexStreamImpl> stream;
	template<class Use> void ForVoices(Use use);
	explicit CinematicSound(MultiplexStreamImpl *stream);
public:
	// Reads and decodes all of it. Null without usable sound
	static std::unique_ptr<CinematicSound> Open(const char *name);
	~CinematicSound();
	void Play();
	void Hold(bool held); // while the game is paused
	bool IsPlaying();
	bool GetTime(float& seconds); // false before the start, after the end, or if the device doesn't know
};

}
