#pragma once
#include <cstdint>
#include <memory>
#include "GCObject.h"
#include "ScriptStorage.h"

namespace cdc {

union DataValue;

// A dynamic array of a script. Its member or local refers to it from the start and never to another
// one, because assigning copies the elements. Growing moves them, so their addresses do not last.
//
// Not the ScriptDynArray that native functions of movies take. Scripts cannot pass theirs yet.
class ScriptList final : public GCObject { // retail: ScriptDynArrayImpl
	const ScriptField element; // at offset 0
	uint32_t size = 0, capacity = 0;
	std::unique_ptr<uint64_t[]> data;

	uint8_t *at(uint32_t index) const { return reinterpret_cast<uint8_t*>(data.get()) + size_t(index) * element.stride; }
	void copy(uint32_t index, uint8_t *from) const; // to an element that is all zero
	void destroy(uint32_t first, uint32_t end); // leaves zeroes
	std::unique_ptr<uint64_t[]> allocate(uint32_t count) const;
	void grow(uint32_t minimum, const DataValue *added);

public:
	// In the numbers that scripts use for them
	enum Method : uint32_t { SIZE, CLEAR, RESIZE, REMOVE, PUSH, POP, NUM_METHODS };
	static constexpr uint32_t maxSize = 1 << 20;

	explicit ScriptList(const ScriptField& list);
	~ScriptList() override;
	void MarkChildren() override;
	const char *GetGCName() override { return "ScriptDynArrayImpl"; }

	uint32_t GetSize() const { return size; }
	uint8_t *GetData() const { return at(0); }
	void Assign(const ScriptList& other); // ignored if the elements have another type

	static uint32_t NumArgs(uint32_t method) { return method >= RESIZE && method <= PUSH; }
	bool Call(uint32_t method, const DataValue *args, void *result); // false for a size that is not possible
};

}
