#pragma once
#include <cstdint>
#include <optional>
#include "cdcResource/SectionRecord.h"
#include "VertexDeclaration.h"

// Checked access to serialized render resources. Used by the native converters.

namespace cdc::payload {

constexpr uint32_t declBytes = 16;
static_assert(sizeof(VertexDecl) == declBytes && sizeof(VertexElem) == 8);

// A serialized structure up to the end of its section. Offsets are relative to its start.
struct Block {
	const char *start;
	uint32_t size;

	uint32_t word(uint32_t at) const { return drm::word(start + at); }
	uint32_t half(uint32_t at) const { return uint8_t(start[at]) | uint8_t(start[at + 1]) << 8; }
	bool fits(uint32_t offset, uint32_t count, uint32_t stride, uint32_t alignment = 4) const {
		return offset % alignment == 0 && offset <= size &&
			(stride == 0 || count <= (size - offset) / stride);
	}
	// Vertex declaration with its attributes
	bool fitsDecl(uint32_t offset) const {
		return fits(offset, 1, declBytes) && fits(offset + declBytes, half(offset + 8), sizeof(VertexElem));
	}
	uintptr_t address(uint32_t offset) const { return reinterpret_cast<uintptr_t>(start) + offset; }
};

// Entry of a table that starts with one extra word
inline bool tableEntry(const std::optional<SectionRecord::Location>& table, uint32_t index, uintptr_t& value) {
	if (!table || index >= table->remaining / 4 - 1)
		return false;
	value = table->pointerField((index + 1) * 4).value_or(0);
	return true;
}

inline std::optional<SectionRecord::Location> findTable(const SectionRecord& record, uintptr_t address) {
	auto at = address ? record.locate(address) : std::nullopt;
	return at && at->remaining >= 4 ? at : std::nullopt;
}

// Table whose extra word is its length
struct CountedTable {
	std::optional<SectionRecord::Location> table;
	uint32_t length;

	CountedTable(const SectionRecord& record, uintptr_t address) :
		table(findTable(record, address)),
		length(table ? drm::word(reinterpret_cast<const char*>(address)) : 0)
	{}
	bool entry(uint32_t index, uintptr_t& value) const {
		return index < length && tableEntry(table, index, value);
	}
};

}
