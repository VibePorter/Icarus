#pragma once
#include <vector>
#include "MediaStream.h"
#include "AudioMix.h"
#include "cdcSound.h"
#include "MultiplexStream.h"

namespace cdc {

class Voice;

class SoundStreamHandler : public MediaStreamHandler {
protected:
	SoundStreamHandler(MediaStream*);
public:
	AudioBus bus=AudioBus::Effects;
	uint32_t group = 0; // see SoundGroups::Resolve
	const SoundTypes::Controls *controls = nullptr; // of all voices, must outlive them
	static SoundStreamHandler *Create(MediaStream*);
	static void Destroy(SoundStreamHandler*);
	int ChannelCount() const;
	Voice *GetVoice(int channelIndex);

	void hackLoad(STRHEADER*, const char *path);
	std::vector<char> face; // of what was loaded, see StreamSegments

	void Start() override;
	bool OnStreamStop() override;
};

}
