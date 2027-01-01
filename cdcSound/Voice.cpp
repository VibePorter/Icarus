#include "cdcMath/Math.h"
#include "Microphone.h"
#include "snd.h"
#include "SoundGroups.h"
#include "Voice.h"

namespace cdc {

void VoiceImpl::OnEnd() { // line 192
	m_bStoppedFMOD = true;
}

void VoiceImpl::OnVirtual(bool nowVirtual) { // line 233
	if (nowVirtual && m_bPreventVol0Virtual) {
		// gets the channel's position in samples and then nothing
	}
}

void VoiceImpl::SetControls(
	const SoundTypes::Controls *controls,
	SoundTypes::Controls3d *controls3d)
{
	m_controls = controls;
	m_controls3d = controls3d;
	// TODO
}

void VoiceImpl::setVolumeLeftRight(float left, float right) {
	m_channel->SetPositional(false);
	float center = 0.f, back = 0.f;
	float lfe = 0.f; // TODO: globalSoundInfo->defaults30->lfe68
	if (left == right) center = right;
	// if () back =.0.5f;
	m_channel->SetSpeakerMix(
		left, right,
		center, lfe,
		left*back, right*back,
		0.f, 0.f);
}

void VoiceImpl::StartAt(uint64_t mixClock) {
	Update(); // the volume is right from the start
	m_channel->StartAt(mixClock);
	m_channel->SetPaused(false);
}

void VoiceImpl::Hold(bool held) {
	m_held = held;
	if (held && !m_bStoppedFMOD)
		m_channel->SetPaused(true); // VoiceCollection::Update starts it again
}

Voice::UpdateCode VoiceImpl::Update() { // 498
	if (m_bStoppedFMOD)
		return kNormal;
	float directOcclusion, reverbOcclusion;
	float volume3d = m_volume3d = Update3D(directOcclusion, reverbOcclusion);
	// 0x5F29F0 for these and those of the group, then 0x5F9830
	dtp::SoundGroup::Controls controls = gSoundGroups.Total(gSoundGroups.Resolve(group, bus));
	if (m_controls) {
		controls.volume *= m_controls->volume;
		controls.pitch += m_controls->pitch;
		controls.reverb *= m_controls->reverb;
		controls.flags |= m_controls->flags;
	}
	if (!gSoundGroups.IsLoaded()) // otherwise the options are part of the groups
		controls.volume *= AudioBusGain(bus);
	m_channel->SetVolume(audioMuted ? 0.f : volume3d * controls.volume);
	m_channel->SetPitch(PitchRatio(controls.pitch));
	m_channel->SetOcclusion(directOcclusion, reverbOcclusion);
	m_channel->SetReverb(controls.reverb >= 0.2f);
	const bool stands = m_held || controls.flags & 1;
	bool isVirtual = m_channel->IsVirtual();
	bool isPaused = m_channel->IsPaused();
	if (stands && !isPaused)
		m_channel->SetPaused(true); // VoiceCollection::Update starts it again
	if (isPaused && !stands) {
		if (isVirtual)
			return kSyncStalled;
		else
			return kSyncReady;
	}

	return kNormal;
}

// should be read from globalsoundinfo.drm
static uint8_t volumeCurve[] = {0xFF, 0xD2, 0xA5, 0x7F, 0x64, 0x4F, 0x40, 0x34, 0x2B, 0x24, 0x1D, 0x16, 0x10, 0x0B, 0x05, 0x00};
static uint8_t directCurve[] = {0x00, 0x11, 0x22, 0x32, 0x43, 0x54, 0x65, 0x76, 0x87, 0x97, 0xA8, 0xB9, 0xCA, 0xDB, 0xEC, 0xFC};
static uint8_t reverbCurve[] = {0xAF, 0x9B, 0x86, 0x71, 0x5F, 0x51, 0x47, 0x40, 0x3A, 0x35, 0x31, 0x2D, 0x29, 0x26, 0x22, 0x1E};

static float samplePiecewiseLinear(uint8_t *curve, uint32_t steps, float t) {
	float u = t * (steps-1);
	uint32_t i = u;
	uint32_t j = i < steps-1 ? i + 1 : steps-1;
	float f = u - i;
	return (float(curve[i]) + (float(curve[j])-float(curve[i])) * f) / 255.0;
}

static float distanceCurve(float distance, float maxDistance, uint8_t *curve, uint32_t steps) {
	float t = distance / maxDistance;
	if (distance >= maxDistance) t = 1.0f;
	float value = samplePiecewiseLinear(curve, steps, t);
	if (value > 1.0)
		return 1.0;
	if (value < 0.0)
		return 0.0;
	return value;
}

float VoiceImpl::Update3D(float& directOcclusion, float& reverbOcclusion) {
	directOcclusion = 0.0f;
	reverbOcclusion = 0.0f;
	if (!m_controls3d)
		return 1.0f;

	// TODO

	uint32_t playbackType = m_controls3d->playbackType & 0xFF;
	switch (playbackType) {
	case 1:
		if (m_controls3d->playbackType & 0x100) {
			m_channel->SetPositional(true);
			Vector4 direction;
			float distance;
			g_microphone.GetRelativePositionVector(m_controls3d, &direction, &distance);
			float volume = distanceCurve(distance, 4000.f, volumeCurve, 16);
			directOcclusion = distanceCurve(distance, 4000.f, directCurve, 16);
			reverbOcclusion = distanceCurve(distance, 4000.f, reverbCurve, 16);
			// printf("distance %f -> volume %f direct %f reverb %f\n", distance, volume, directOcclusion, reverbOcclusion);

			m_channel->SetPosition(direction.x, direction.y, direction.z);
			return volume;
		}
		return 1.0f;

	default:
		m_channel->SetPositional(false);
		return 1.0f;
	}
}

VoiceImpl::~VoiceImpl() {
	// this is called through "delete voice;" in
	//   SoundPlexWave::Update
	//   SoundPlexWave::End
	//   SoundPlexWave::~SoundPlexWave
	//   SoundPlexStitching::Update
	//   SoundPlexStitching::End
	//   SoundPlexStitching::~SoundPlexStitching
	//   ...

	// In Deus Ex
	//   cdc::SoundPlexWave::Update (and others)
	//    -> VoiceImpl::~VoiceImpl
	//        -> Sample::RemoveRef
	//        -> VoiceCollection::Remove
	//        -> FMOD::Channel::stop

	// In Tomb Raider
	//   cdc::SoundPlexWave::Update (and others)
	//    -> cdc::Voice::Release
	//        -> VoiceCollection::Destroy
	//            -> Sample::RemoveRef
	//            -> VoiceCollection::Remove
	//            -> VoiceImpl::~VoiceImpl
	//                -> FMOD::Channel::stop

	m_sample->RemoveRef();
	Voice::s_voiceCollection.Remove(this);
	m_channel.reset(); // this is FMOD::Channel::stop
	Voice::s_voiceCollection.byte4 = 1;
}

void VoiceCollection::Add(VoiceImpl *voice) { // line 1239

	m_nVoices++;

	if (m_voices.empty()) {

		// head    [BEFORE]
		//   | `---.
		//   v      \
		// link1 -> voice1
		//  ...

		m_voices.push_front(voice);
		voice->it = m_voices.begin();

		// head    [BETWEEN]
		//   | `----------.
		//   v      \      \
		// link2 -> voice2  )
		//   |             /
		//   v            /
		// link1 -> voice1
		//  ...

		auto it = m_voices.begin(); ++it;
		it->it = it;

		// head     [AFTER]
		//   | `---.
		//   v      \
		// link2 -> voice2
		//   | `---.
		//   v      \
		// link1 -> voice1
		//  ...

	} else {

		// head    [BEFORE]
		//   |
		//   v
		// nullptr

		m_voices.push_front(voice);
		voice->it = m_voices.begin();

		// head     [AFTER]
		//   | `---.
		//   v      \
		// link1 -> voice1
		//   |
		//   v
		// nullptr
	}
}

void VoiceCollection::Remove(VoiceImpl *voice) { // line 1260
	m_nVoices--;

	auto nextIt = voice->it; ++nextIt;

	if (nextIt == m_voices.end()) {

		// iterator
		//   | `---.
		//   v      \
		// link1 -> voice1
		//   |
		//   v
		// nullptr

		m_voices.erase(voice->it);

		// iterator
		//   |
		//   v     (voice1)
		// nullptr

	} else {

		// iterator
		//   | `---.
		//   v      \
		// link1 -> voice1
		//   | `---.
		//   v      \
		// link0 -> voice0
		//  ...

		VoiceImpl *voice0 = *nextIt;
		m_voices.erase(voice->it);

		// iterator <- (voice1)
		//   |
		//   v
		// link0 -> voice0
		//  ...

		voice0->it = voice->it;

		// iterator <- (voice1)
		//   | `---.
		//   v      \
		// link0 -> voice0
		//  ...

	}
}

void VoiceCollection::Update(float seconds) { // line 1283
	uint32_t numPending = 0;
	bool noneStalled = true;

	for (auto *voice : m_voices) {
		switch (voice->Update()) {
		case Voice::kNormal: break;
		case Voice::kSyncReady:
			m_arrayChannelsToSyncStart[numPending++] = voice->m_channel.get();
			break;
		case Voice::kSyncStalled:
			noneStalled = false;
			break;
		}
	}

	if (noneStalled && numPending > 0) {
		uint64_t nextClock = SND_GetNextDSPClock();
		while (numPending) {
			auto *channel = m_arrayChannelsToSyncStart[--numPending];
			channel->StartAt(nextClock);
			channel->SetPaused(false);
		}
	}

	// TODO
}

Voice *VoiceCollection::Create(Sample *sample) { // line 1348

	if (m_nVoices >= 0x200) {
		// ++
		return nullptr;
	}

	auto channel = gAudioDevice->Play(sample->m_sound.get());
	if (!channel) {
		byte4 = 0;
		return nullptr;
	}

	channel->SetSpeakerMix(1.0, 1.0, 1.0, 0.0, 1.0, 1.0, 1.0, 1.0);
	byte4 = 1;
	auto *voice = new VoiceImpl;
	voice->m_channel = std::move(channel);
	voice->m_sample = sample;
	voice->m_channel->SetEvents(voice);

	Add(voice);

	// TODO
	return voice;
}

VoiceCollection Voice::s_voiceCollection;

}
