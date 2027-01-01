#include <algorithm>
#include <cstdio>
#include <vector>
#include "Sample.h"
#include "SoundStreamHandler.h"
#include "SoundOwner.h"
#include "SoundPlexStream.h"
#include "Speech.h"
#include "Voice.h"
#include "cdcLocale/localstr.h"
#include "cdcMath/Math.h"
#include "game/Subtitles.h"

namespace cdc {
namespace {

// A stream plays on after its plex is gone, until its voices end
class StreamSpeech : public Speech, SoundTypes {
	const std::unique_ptr<MultiplexStreamImpl> stream;
	const Controls controls; // those of the start, as the plex that owns them goes away
	Controls3d controls3d {{.playbackType=0}};

	template<class Use> void forVoices(Use use) {
		SoundStreamHandler *handler = stream->GetSoundStreamHandler();
		for (int i = 0; handler && i < handler->ChannelCount(); i++)
			if (auto *voice = static_cast<VoiceImpl*>(handler->GetVoice(i)))
				use(*voice);
	}
public:
	StreamSpeech(MultiplexStream *stream, const Controls& controls) : stream(static_cast<MultiplexStreamImpl*>(stream)), controls(controls) {
		this->stream->GetSoundStreamHandler()->controls = &this->controls;
		face = std::move(this->stream->GetSoundStreamHandler()->face);
	}
	~StreamSpeech() override { stream->Stop(); } // the voices use the samples

	void Play() { stream->Play(); }
	void Hold(bool held) override { forVoices([&](VoiceImpl& voice) { voice.Hold(held); }); }
	void Stop() override { stream->Stop(); }
	bool IsPlaying() override {
		bool plays = false;
		forVoices([&](VoiceImpl& voice) { plays |= !voice.m_bStoppedFMOD; });
		return plays;
	}
	bool GetTime(float& seconds) override {
		bool known = false;
		forVoices([&](VoiceImpl& voice) {
			uint32_t position, length;
			if (!known && !voice.m_bStoppedFMOD && voice.m_channel->GetTime(position, length)) {
				seconds = position / 1000.f;
				known = true;
			}
		});
		return known;
	}
	float GetVolume() override {
		float volume = 0.f;
		forVoices([&](VoiceImpl& voice) { volume = std::max(volume, voice.m_volume3d); });
		return volume;
	}
	void SetPosition(const Vector& position) override {
		controls3d.playbackType = 0x101; // 3D
		controls3d.position[0] = position.x;
		controls3d.position[1] = position.y;
		controls3d.position[2] = position.z;
		controls3d.position[3] = 1.f;
		forVoices([&](VoiceImpl& voice) { voice.SetControls(&controls, &controls3d); });
	}
};

// Not destroyed at the end of the game, when the audio is already gone
auto& playing = *new std::vector<std::shared_ptr<StreamSpeech>>;

}

SoundPlexStream::SoundPlexStream(
	void *data,
	Controls *controls,
	Controls3d *controls3d,
	SoundOwner *owner)
:
	SoundPlexSingleChild(controls, controls3d, owner)
{
	dtpStream = (dtp::SoundPlex::Stream *)data;
	m_state &= ~15;
	m_state |=   1;
	// TODO
}

uint32_t SoundPlexStream::Init() {
	printf("SoundPlexStream::Init this=%p, dtpStream=%p, name=%s\n", this, dtpStream, dtpStream ? dtpStream->m_streamName : nullptr);
	// TODO
	multiplexStream = MultiplexStreamImpl::CreateSoundStream(
		dtpStream->m_streamName,
		dtpStream->m_priorityStream
		// TODO
	);

	if(!multiplexStream)return false;
	static_cast<MultiplexStreamImpl*>(multiplexStream)->GetSoundStreamHandler()->group=m_controls3d?m_controls3d->group:0;
	if(dtpStream->stringIndex12)static_cast<MultiplexStreamImpl*>(multiplexStream)->GetSoundStreamHandler()->bus=AudioBus::Dialog;

	// HACK
	playing.erase(std::remove_if(playing.begin(), playing.end(), [](auto& speech) { return !speech->IsPlaying(); }), playing.end());
	auto& speech = playing.emplace_back(std::make_shared<StreamSpeech>(multiplexStream, *m_controls));
	speech->Play();
	// TODO: with 2 in the low byte of dword8 a conversation shows the text in retail (0x5F7400)
	if (dtpStream->stringIndex12 && dtpStream->byte6)
		Subtitles::Get().Show(dtpStream->stringIndex12, localstr_get(dtpStream->stringIndex12), dtpStream->dwordC, speech);
	if (m_owner && m_owner->speaker)
		m_owner->speaker->Speaks(speech);

	m_state &= ~0xD;
	m_state |= 0x12;

	return true;
}

SoundPlex *SoundPlexStream::Update(float) {
	// TODO

	if ((m_state & 0xF) == 1) {
		// TODO
		Init();
	}

	delete this; // the stream plays on by itself
	return nullptr;
}

void SoundPlexStream::End(EndType) {
	// TODO
}

}
