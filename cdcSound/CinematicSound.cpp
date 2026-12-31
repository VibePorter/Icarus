#include "CinematicSound.h"
#include "MultiplexStream.h"
#include "SoundStreamHandler.h"
#include "Voice.h"

namespace cdc {

CinematicSound::CinematicSound(MultiplexStreamImpl *stream) : stream(stream) {}

CinematicSound::~CinematicSound() { stream->Stop(); } // the voices use the samples

template<class Use> void CinematicSound::ForVoices(Use use) {
	SoundStreamHandler *handler = stream->GetSoundStreamHandler();
	for (int i = 0; handler && i < handler->ChannelCount(); i++)
		if (auto *voice = static_cast<VoiceImpl*>(handler->GetVoice(i)))
			use(*voice);
}

std::unique_ptr<CinematicSound> CinematicSound::Open(const char *name) {
	auto *stream = static_cast<MultiplexStreamImpl*>(MultiplexStream::CreateCinematicStream(name));
	if (!stream)
		return nullptr;
	std::unique_ptr<CinematicSound> sound(new CinematicSound(stream));
	return stream->GetSoundStreamHandler()->ChannelCount() ? std::move(sound) : nullptr;
}

void CinematicSound::Play() { stream->Play(); }

void CinematicSound::Hold(bool held) {
	ForVoices([&](VoiceImpl& voice) { voice.Hold(held); });
}

bool CinematicSound::IsPlaying() {
	bool plays = false;
	ForVoices([&](VoiceImpl& voice) { plays |= !voice.m_bStoppedFMOD; });
	return plays;
}

bool CinematicSound::GetTime(float& seconds) {
	bool known = false;
	ForVoices([&](VoiceImpl& voice) {
		uint32_t position, length;
		if (!known && !voice.m_bStoppedFMOD && voice.m_channel->GetTime(position, length)) {
			seconds = position / 1000.f;
			known = true;
		}
	});
	return known;
}

}
