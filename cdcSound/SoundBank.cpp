#include <algorithm>
#include <cstring>
#include "SoundBank.h"

// Layout and flags follow the FSB4 documentation in vgmstream (src/meta/fsb.c).
// How they are interpreted was compared with the bundled FMOD Ex, see tests/audio.cpp.

namespace cdc {
namespace {

enum : uint32_t {
	kHeaderSize = 0x30,
	kSoundHeaderSize = 0x50,
	// flags of the bank
	kEncrypted = 0x04,
	kBigEndianPcm = 0x08,
	kMpegPadded2 = 0x20,
	kMpegPadded4 = 0x40,
	// mode of a sound
	kLoopNormal = 0x02,
	kLoopBidi = 0x04,
	k8Bits = 0x08,
	kMpegData = 0x200,
	kImaData = 0x400000,
	kOtherData = 0x0BA00000, // 32 bit, VAG, XMA, GameCube ADPCM and CELT
	// Xbox IMA ADPCM, per channel
	kImaBlock = 36,
	kImaFrames = 64,
};

uint32_t Read(const uint8_t *p, uint32_t bytes) {
	uint32_t value = 0;
	for (uint32_t i = 0; i < bytes; i++)
		value |= uint32_t(p[i]) << (8 * i);
	return value;
}

const int16_t imaSteps[89] = {
	7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
	107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
	876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871,
	5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623,
	27086, 29794, 32767};
const int8_t imaIndex[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

// One channel of one block. Channels alternate every four bytes.
void DecodeImaBlock(const uint8_t *block, uint32_t channel, uint32_t channels, int16_t *out) {
	const uint8_t *header = block + 4 * channel;
	int value = int16_t(Read(header, 2));
	int index = std::min<int>(header[2], 88);
	// The header holds the first frame, so the last nibble is unused
	out[channel] = int16_t(value);
	for (uint32_t i = 0; i + 1 < kImaFrames; i++) {
		const uint32_t byte = i / 2;
		const uint8_t *group = block + 4 * channels + byte / 4 * 4 * channels + 4 * channel;
		const int code = group[byte % 4] >> (i % 2 * 4) & 15;
		const int step = imaSteps[index];
		int delta = step >> 3;
		if (code & 1) delta += step >> 2;
		if (code & 2) delta += step >> 1;
		if (code & 4) delta += step;
		value = std::clamp(code & 8 ? value - delta : value + delta, -32768, 32767);
		index = std::clamp(index + imaIndex[code & 7], 0, 88);
		out[(i + 1) * channels + channel] = int16_t(value);
	}
}

// Size of the MPEG 1, 2 or 2.5 layer 2 or 3 frame that starts here, or 0
uint32_t MpegFrameSize(const uint8_t *p, bool& layer3) {
	static const uint16_t bitrates[3][16] = {
		{0, 32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384}, // 1, layer 2
		{0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320}, // 1, layer 3
		{0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160}}; // 2 and 2.5
	static const uint16_t rates[3] = {44100, 48000, 32000};

	const uint32_t version = p[1] >> 3 & 3, layer = p[1] >> 1 & 3; // 3 is version 1, 1 is layer 3
	if (p[0] != 0xFF || p[1] >> 5 != 7 || version == 1 || (layer != 1 && layer != 2) || (p[2] >> 2 & 3) == 3)
		return 0;
	layer3 = layer == 1;
	const uint32_t rate = rates[p[2] >> 2 & 3] >> (version == 3 ? 0 : version == 2 ? 1 : 2);
	const uint32_t bitrate = bitrates[version != 3 ? 2 : layer3][p[2] >> 4] * 1000;
	const uint32_t bytesPerBit = version != 3 && layer3 ? 72 : 144;
	return bitrate ? bytesPerBit * bitrate / rate + (p[2] >> 1 & 1) : 0;
}

}

const char *ReadSoundBank(const void *bank, uint32_t bytes, SoundBank& sound) {
	auto *p = static_cast<const uint8_t*>(bank);
	if (!p || bytes < kHeaderSize || memcmp(p, "FSB4", 4))
		return "not an FSB4 sound bank";
	if (!Read(p + 4, 4))
		return "the sound bank is empty";
	const uint32_t headers = Read(p + 8, 4), flags = Read(p + 0x14, 4);
	if (flags & kEncrypted)
		return "the sound bank is encrypted";
	if (headers > bytes - kHeaderSize || headers < kSoundHeaderSize)
		return "the headers of the sound bank are out of bounds";
	const uint8_t *header = p + kHeaderSize;
	const uint32_t headerSize = Read(header, 2);
	if (headerSize < kSoundHeaderSize || headerSize > headers)
		return "the first sound header is out of bounds";

	sound.frames = Read(header + 0x20, 4);
	sound.size = Read(header + 0x24, 4);
	const uint32_t loopStart = Read(header + 0x28, 4), loopLast = Read(header + 0x2C, 4);
	const uint32_t mode = Read(header + 0x30, 4);
	sound.sampleRate = Read(header + 0x34, 4);
	sound.channels = Read(header + 0x3E, 2);
	sound.data = header + headers;
	if (sound.size > bytes - kHeaderSize - headers)
		return "the sound data is out of bounds";
	if (sound.channels < 1 || sound.channels > 2)
		return "unsupported number of channels";
	if (!sound.sampleRate || sound.sampleRate > 768000)
		return "invalid sample rate";

	sound.mpegPadding = 0;
	uint64_t available = sound.frames;
	if (mode & kMpegData) {
		sound.codec = SoundBank::kMpeg;
		sound.mpegPadding = flags & kMpegPadded4 ? 4 : flags & kMpegPadded2 ? 2 : 0;
		// The smallest frame has 24 bytes and at most 1152 samples per channel. Keeps wrong lengths from using much memory.
		available = uint64_t(sound.size) * 1152 / 24;
	} else if (mode & kImaData) {
		sound.codec = SoundBank::kImaAdpcm;
		available = uint64_t(sound.size) / (kImaBlock * sound.channels) * kImaFrames;
	} else if (mode & kOtherData) {
		return "unsupported codec";
	} else if (mode & k8Bits) {
		sound.codec = SoundBank::kPcm8;
		available = sound.size / sound.channels;
	} else {
		sound.codec = flags & kBigEndianPcm ? SoundBank::kPcm16BigEndian : SoundBank::kPcm16;
		available = sound.size / (2 * sound.channels);
	}
	sound.frames = uint32_t(std::min<uint64_t>(sound.frames, available));
	if (!sound.frames)
		return "the sound is empty";

	sound.loop = mode & kLoopNormal ? SoundBank::kForward : mode & kLoopBidi ? SoundBank::kPingPong : SoundBank::kNone;
	sound.loopStart = 0;
	sound.loopEnd = sound.frames;
	if (loopLast > loopStart && loopStart < sound.frames) {
		sound.loopStart = loopStart;
		sound.loopEnd = std::min(loopLast, sound.frames - 1) + 1;
	}
	return nullptr;
}

std::vector<int16_t> DecodeSoundBank(const SoundBank& sound) {
	const uint32_t channels = sound.channels;
	const size_t count = size_t(sound.frames) * channels;
	std::vector<int16_t> pcm(count);
	const uint8_t *data = sound.data;
	switch (sound.codec) {
	case SoundBank::kPcm8: // FMOD takes it as unsigned, whatever the flags say
		for (size_t i = 0; i < count; i++)
			pcm[i] = int16_t((data[i] - 128) * 256);
		break;
	case SoundBank::kPcm16:
		for (size_t i = 0; i < count; i++)
			pcm[i] = int16_t(data[2 * i] | data[2 * i + 1] << 8);
		break;
	case SoundBank::kPcm16BigEndian:
		for (size_t i = 0; i < count; i++)
			pcm[i] = int16_t(data[2 * i + 1] | data[2 * i] << 8);
		break;
	case SoundBank::kImaAdpcm:
		pcm.resize((sound.frames + kImaFrames - 1) / kImaFrames * size_t(kImaFrames) * channels);
		for (size_t frame = 0; frame < sound.frames; frame += kImaFrames)
			for (uint32_t channel = 0; channel < channels; channel++)
				DecodeImaBlock(data + frame / kImaFrames * kImaBlock * channels, channel, channels, &pcm[frame * channels]);
		pcm.resize(count);
		break;
	case SoundBank::kMpeg:
		return {};
	}
	return pcm;
}

std::vector<uint8_t> UnpadMpeg(const SoundBank& sound) {
	std::vector<uint8_t> frames;
	frames.reserve(sound.size);
	size_t offset = 0;
	while (sound.size >= 4 && offset <= sound.size - 4) {
		bool layer3 = false;
		const uint8_t *frame = sound.data + offset;
		const uint32_t size = MpegFrameSize(frame, layer3);
		if (!size || size > sound.size - offset)
			break;
		frames.insert(frames.end(), frame, frame + size);
		offset += size;
		if (layer3 && sound.mpegPadding)
			offset += (sound.mpegPadding - size % sound.mpegPadding) % sound.mpegPadding;
	}
	return frames;
}

}
