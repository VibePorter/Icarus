#include <cstdio>
#include <cstdlib> // for getenv
#include <cstring>
#include "config.h" // for ENABLE_FMOD and ENABLE_MINIAUDIO
#include "AudioDevice.h"
#include "snd.h"

namespace cdc {

AudioDevice *gAudioDevice;

int SND_Init() { // line 504
	// ICARUS_AUDIO is fmod, miniaudio or silent, to compare them. By default it is the first in this build.
	const char *choice = getenv("ICARUS_AUDIO");
	auto wanted = [&](const char *name) { return !choice || !*choice || !strcmp(choice, name); };
	std::unique_ptr<AudioDevice> device;
	const char *name = "silent";
#if ENABLE_FMOD
	if (!device && wanted("fmod")) {
		device = CreateFmodAudioDevice();
		name = "fmod";
	}
#endif
#if ENABLE_MINIAUDIO
	if (!device && wanted("miniaudio")) {
		device = CreateMiniaudioDevice();
		if (device)
			name = "miniaudio";
	}
#endif
	(void) wanted;
	if (!device)
		device = CreateSilentAudioDevice();
	printf("Audio device: %s\n", name);
	gAudioDevice = device.release();
	return 1;
}

uint64_t SND_GetNextDSPClock() { // line 776
	return gAudioDevice->GetNextMixClock();
}

void SND_SystemTimer(float seconds) { // line 846
	// if (...) return;
	static float t = 0.0f;
	t += seconds;
	t -= 0.016666668f;

	gAudioDevice->Update();
}

}
