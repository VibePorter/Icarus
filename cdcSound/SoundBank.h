#pragma once
#include <cstdint>
#include <vector>

namespace cdc {

// The first sound of an FMOD sound bank (FSB4), the only one the engine plays.
// Layout: header 0x30, one header of at least 0x50 bytes per sound, then the data. Little endian.
struct SoundBank {
	enum Codec { kPcm8, kPcm16, kPcm16BigEndian, kImaAdpcm, kMpeg };
	enum Loop { kNone, kForward, kPingPong };

	Codec codec;
	uint32_t channels; // 1 or 2
	uint32_t sampleRate;
	uint32_t frames; // samples per channel. As stated for kMpeg, otherwise backed by data.
	Loop loop;
	uint32_t loopStart, loopEnd; // in frames, the end is exclusive. The whole sound if the bank has no usable range.
	uint32_t mpegPadding; // layer 3 frames are filled up to a multiple of this, if not zero
	const uint8_t *data; // borrowed from the bank
	uint32_t size;
};

// Null, or what is wrong with the bank. Encrypted banks, other codecs and more than two channels are not supported.
const char *ReadSoundBank(const void *bank, uint32_t bytes, SoundBank& sound);

// Interleaved. For all codecs except kMpeg.
std::vector<int16_t> DecodeSoundBank(const SoundBank& sound);

// The frames without the padding between them, for any MPEG decoder. Stops at the first thing that is not a frame.
std::vector<uint8_t> UnpadMpeg(const SoundBank& sound);

}
