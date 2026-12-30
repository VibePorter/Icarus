#pragma once
#include <cstddef>
#include "SectionBlock.h"

// Helpers for converters that copy most members of a structure as they are
namespace cdc {

// Copy the members first..last, serialized at [begin, end). They must not be pointers.
#define COPY_WORDS(T, first, last, begin, end) do { \
	static_assert(offsetof(T, last) + sizeof(T::last) - offsetof(T, first) == (end) - (begin)); \
	copyWords(block, begin, end, reinterpret_cast<char*>(&out) + offsetof(T, first)); \
} while (0)

inline void copyWords(const SectionBlock& block, uint32_t begin, uint32_t end, char *out) {
	for (uint32_t at = begin; at < end; at += 4) {
		const uint32_t bytes = std::min(end - at, 4u);
		if (bytes < 4 && !block.slot(at)) {
			std::memcpy(out + at - begin, block.start + at, bytes);
		} else {
			const uint32_t value = block.word(at);
			std::memcpy(out + at - begin, &value, bytes);
		}
	}
}

// Calls convert(block, i) for each element of the array that the pointer at `offset` refers to
template<class Convert>
bool forEach(const SectionRecord& record, const SectionBlock& owner, uint32_t offset, uint32_t count, uint32_t stride, Convert convert) {
	uintptr_t address;
	if (!owner.pointer(offset, address))
		return false;
	SectionBlock block;
	if (count && !block.find(record, address, count, stride))
		return false;
	for (uint32_t i = 0; i < count; i++)
		if (!block.find(record, address + i * stride, 1, stride) || !convert(block, i))
			return false;
	return true;
}

}
