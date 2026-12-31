#pragma once
#include <algorithm>
#include <cmath>
namespace cdc {
enum class AudioBus { Effects, Music, Dialog };
// Owned and read by the game thread. Channels receive the result through their backend API.
inline float audioBusGains[3]={1,1,1};
inline void SetAudioBusGain(AudioBus bus,float gain){if(std::isfinite(gain))audioBusGains[unsigned(bus)]=std::clamp(gain,0.f,1.f);}
// Sounds go on but are not heard. The sound of videos is not part of this
inline bool audioMuted=false;
inline void SetAudioMuted(bool muted){audioMuted=muted;}
inline float AudioBusGain(AudioBus bus){return audioBusGains[unsigned(bus)];}
}
