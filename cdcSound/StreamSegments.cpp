#include <algorithm>
#include <cstring>
#include "StreamSegments.h"

namespace cdc {

static uint32_t wordAt(const std::vector<char>& data, size_t at) {
	uint32_t word;
	std::memcpy(&word, data.data() + at, 4);
	return word;
}

bool StreamSegments::Read(const char *data, size_t size) {
	*this = {};
	constexpr size_t firstSegment = 0x800;
	if (!data || size < sizeof(STRHEADER))
		return false;
	std::memcpy(&header, data, sizeof(STRHEADER));
	if (header.channelCount > maxChannels)
		return false;

	std::vector<char> audio, faces;
	for (size_t at = firstSegment; at < size && size - at >= 16;) {
		uint32_t type, bytes;
		std::memcpy(&type, data + at, 4);
		std::memcpy(&bytes, data + at + 4, 4);
		at += 16;
		const size_t there = std::min<size_t>(bytes, size - at);
		if (type == 0)
			audio.insert(audio.end(), data + at, data + at + there);
		else if (type == 2)
			faces.insert(faces.end(), data + at, data + at + there);
		// 1 is cinematics. Nothing uses them yet
		at += std::min<size_t>((size_t(bytes) + 15) & ~size_t(15), size - at);
	}

	channels.resize(header.channelCount);
	for (size_t at = 0; audio.size() - at >= 16;) {
		const uint32_t bytes = wordAt(audio, at), channel = wordAt(audio, at + 4);
		at += 16;
		const size_t there = std::min<size_t>(bytes, audio.size() - at);
		if (channel < channels.size())
			channels[channel].insert(channels[channel].end(), audio.begin() + at, audio.begin() + at + there);
		at += there;
	}

	// A number of sets, always one, and then each with its size
	if (faces.size() >= 8 && wordAt(faces, 0)) {
		const uint32_t bytes = wordAt(faces, 4);
		if (bytes <= faces.size() - 8)
			face.assign(faces.begin() + 8, faces.begin() + 8 + bytes);
	}
	return true;
}

}
