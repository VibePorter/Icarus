#pragma once
#include <cstddef>
#include <vector>
#include "MultiplexStream.h"

namespace cdc {

// The parts of a .mul file
struct StreamSegments {
	static constexpr uint32_t maxChannels = 12;
	STRHEADER header {};
	std::vector<std::vector<char>> channels; // encoded audio
	std::vector<char> face; // a FaceFX archive with the movement of a speaking face, empty without

	// False if there is no header. A file that ends too early gives what is there.
	bool Read(const char *data, size_t size);
};

}
