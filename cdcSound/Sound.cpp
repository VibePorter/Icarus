#include "snd.h"
#include "Sound.h"
#include "SoundGroups.h"
#include "SoundPlex.h"
#include "SoundRooms.h"
#include "Voice.h"

namespace cdc {

void SOUND_Update(float seconds) { // 222
	// TODO
	gSoundGroups.Update(seconds);
	for (AudioBus bus : {AudioBus::Effects, AudioBus::Music, AudioBus::Dialog})
		gSoundGroups.SetOption(bus, AudioBusGain(bus));
	gSoundRooms.Update(seconds);
	gSoundPlexCollection.Update(seconds);
	Voice::s_voiceCollection.Update(seconds);
	// TODO
	SND_SystemTimer(seconds);
}

void SOUND_SetReverb(const AudioReverb& reverb) {
	if (gAudioDevice)
		gAudioDevice->SetReverb(reverb);
}

void SOUND_Init() { // 312
	SND_Init();
}

}
