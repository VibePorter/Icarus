#pragma once
#include <cstring>
#include "SectionRecord.h"

namespace cdc {

// Checked access to a serialized structure, up to the end of its section. Used by native converters.
struct SectionBlock {
	std::optional<SectionRecord::Location> at;
	const char *start = nullptr;

	bool find(const SectionRecord& record, uintptr_t address, uint32_t count, uint32_t stride, uint32_t alignment = 4) {
		at = record.locate(address);
		start = reinterpret_cast<const char*>(address);
		return at && address % alignment == 0 && count <= at->remaining / stride;
	}
	uint32_t raw(uint32_t offset) const { return drm::word(start + offset); }
	const SectionRecord::Slot *slot(uint32_t offset) const {
		const auto *entry = at->record->get(at->section);
		return entry->find(at->offset + offset);
	}
	uintptr_t address(uint32_t offset) const { return at->pointerField(offset).value_or(0); }
	template<class T> T *opaque(uint32_t offset) const { return reinterpret_cast<T*>(address(offset)); }

	// False if the word claims to be a pointer, but nothing relocates it
	bool pointer(uint32_t offset, uintptr_t& value) const {
		value = address(offset);
		return value || slot(offset) || !raw(offset);
	}
	// A word that is no pointer, or of unknown meaning. Zero if it turns out to be a pointer.
	uint32_t word(uint32_t offset) const {
		const auto *s = slot(offset);
		return !s ? raw(offset) : s->resolved && s->kind == 2 ? static_cast<uint32_t>(s->value) : 0;
	}
	// Null, or a word that stays in the payload
	bool wordAt(const SectionRecord& record, uint32_t offset, const uint32_t *&result) const {
		uintptr_t address;
		if (!pointer(offset, address))
			return false;
		result = reinterpret_cast<const uint32_t*>(address);
		SectionBlock word;
		return !address || word.find(record, address, 1, 4);
	}
	// Null, or text that ends within its section
	bool string(const SectionRecord& record, uint32_t offset, const char *&result) const {
		uintptr_t address;
		if (!pointer(offset, address))
			return false;
		result = reinterpret_cast<const char*>(address);
		SectionBlock text;
		return !address || (text.find(record, address, 1, 1, 1) && std::memchr(text.start, 0, text.at->remaining));
	}
};

// Reads data that is never converted. Without a record its pointers are patched in place, and nothing can be checked
struct SectionReader : SectionBlock {
	const SectionRecord *record;
	explicit SectionReader(const SectionRecord *record) : record(record) {}
	bool open(uintptr_t address, uint32_t count, uint32_t stride) {
		start = reinterpret_cast<const char*>(address);
		return address && (!record || find(*record, address, count, stride));
	}
	uintptr_t follow(uint32_t offset) const { return record ? address(offset) : raw(offset); }
	float real(uint32_t offset) const {
		float value;
		std::memcpy(&value, start + offset, 4);
		return value;
	}
};

// Also of another resource on x86, whose pointers have been patched and whose size is not known
struct SharedBlock : SectionBlock {
	bool open(const SectionRecord& record, uintptr_t address, uint32_t count, uint32_t stride, uint32_t alignment = 4) {
		return address && (find(record, address, count, stride, alignment) || (!at && !record.nativeStorage()));
	}
	bool follow(uint32_t offset, uintptr_t& value) const {
		if (at)
			return pointer(offset, value);
		value = raw(offset);
		return true;
	}
};

}
