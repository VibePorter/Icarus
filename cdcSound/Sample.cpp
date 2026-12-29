#include "Sample.h"

namespace cdc {

Sample *Sample::Create(
	uint32_t zeroOneTwo,
	uint32_t length,
	uint32_t loopStart,
	uint32_t loopEnd,
	uint32_t sampleRate)
{
	// if (option_nosound.isActive)
	//.	return nullptr;
	// if (!format)
	// 	format = fmod_get_default_sound_format();
	auto *sound = new Sample;
	sound->zeroOneTwo28 = zeroOneTwo;
	sound->m_lengthInBytes = length;
	sound->m_sampleRate = sampleRate;
	sound->m_referenceCount = 0;
	sound->dword24 = 0;
	sound->dword20 = 0;
	sound->byte1C = 0;
	sound->m_loopStartInSamples = loopStart;
	sound->m_loopEndInSamples = loopEnd;
	return sound;
}

uint32_t Sample::Upload(
	uint32_t offset,
	void *src,
	uint32_t bytes)
{
	(void) offset;
	(void) bytes;

	m_sound = gAudioDevice->CreateSound({src, m_lengthInBytes, m_sampleRate, m_loopStartInSamples, m_loopEndInSamples});
	return m_sound ? m_lengthInBytes : 0;
}

bool Sample::canReleaseImmediately() const {
	return !m_sound || m_sound->CanRelease();
}

void Sample::Release() {
	// this bypasses the references counter, and is used by WaveSection, how upsetting
	delete this;
}


// HACK
void Sample::Play() {
	gAudioDevice->PlayOnce(m_sound.get());
}

}
