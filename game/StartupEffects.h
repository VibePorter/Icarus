#pragma once
#include <cstddef>
#include <cstdint>

// Retail 0x605820 dispatches event 1 on instance creation. Its type 0x32
// command starts the referenced effect (0x5808C0).
template<class Start>
void VisitStartupEffects(const uint16_t *events, size_t bytes, Start start) {
	for (size_t left = bytes / 2; events && left >= 4;) {
		const uint16_t bits = events[0];
		if (bits == 0xFFFF)
			return;
		const size_t words = bits >> 12;
		const size_t size = 4 + words * 2;
		if (size > left)
			return;
		if ((bits & 0x3F7) == 1 && (events[2] & 0xFF) == 1 &&
		    words >= 2 && events[4] == 0x32) {
			const uint32_t effect = events[6] | uint32_t(events[7]) << 16;
			if (effect)
				start(effect);
		}
		events += size;
		left -= size;
	}
}
