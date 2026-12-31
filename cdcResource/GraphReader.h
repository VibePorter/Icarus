#pragma once
#include "SectionBlock.h"

namespace cdc {

// Common parts of the readers of graphs, which lie in a section of their own. See SequencerData.h
struct GraphReader {
	const SectionRecord& record;
	const uintptr_t start;
	const uint32_t size;

	static constexpr uint32_t maxItems = 0x4000;

	bool open(SharedBlock& block, uintptr_t address, uint32_t count, uint32_t stride, uint32_t alignment = 4) const {
		return count <= maxItems && address >= start && address - start <= size &&
			count <= (size - (address - start)) / stride && block.open(record, address, count, stride, alignment);
	}
	// The id of another resource. A pointer to one has its id in the file, which stays there except on x86
	static uint32_t id(const SharedBlock& block, uint32_t offset) {
		const auto *slot = block.at ? block.slot(offset) : nullptr;
		return slot && slot->kind == 2 ? slot->resolved && slot->value < UINT32_MAX ? uint32_t(slot->value) : 0 : block.raw(offset);
	}
	// Calls read(block, offset) for each element of the list at `offset`
	template<class Read> bool list(const SharedBlock& owner, uint32_t offset, uint32_t count, uint32_t stride, Read read) const {
		uintptr_t address;
		SharedBlock block;
		if (!count)
			return true;
		if (!owner.follow(offset, address) || !open(block, address, count, stride))
			return false;
		for (uint32_t i = 0; i < count; i++)
			if (!read(block, i * stride))
				return false;
		return true;
	}
	bool symbol(uintptr_t address, uint32_t& value) const {
		SharedBlock block;
		uint16_t number;
		if (!open(block, address, 1, 2, 2))
			return false;
		std::memcpy(&number, block.start, 2);
		value = number;
		return true;
	}
};

}
