#pragma once
#include <memory>
#include <vector>

namespace cdc {

class Vector;

// The voice of somebody, from the moment its stream plays
class Speech {
public:
	virtual ~Speech() = default;
	virtual bool IsPlaying() = 0;
	virtual bool GetTime(float& seconds) = 0; // since its start. False if the audio device does not know
	virtual float GetVolume() = 0; // by its distance, without the volumes of the options
	virtual void SetPosition(const Vector& position) = 0; // from now on it comes from there
	virtual void Hold(bool held) = 0; // while the game is paused
	virtual void Stop() = 0;
	std::vector<char> face; // see StreamSegments
};

// Who gets the voices of a sound. Retail has the instance here (SoundOwner+0xA4). Without one, as for
// sounds that scripts play, no face moves.
class Speaker {
public:
	virtual ~Speaker() = default;
	virtual void Speaks(std::shared_ptr<Speech> speech) = 0;
};

}
