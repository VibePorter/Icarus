#include <algorithm>
#include <cstring>
#include "NativeScriptType.h"
#include "ScriptList.h"

namespace cdc {

ScriptList::ScriptList(const ScriptField& list) : // 0x5d99c0
	element{0, list.stride, list.element, 1, DataType::DTVOID, 0, list.native}
{}

ScriptList::~ScriptList() {
	destroy(0, size);
}

void ScriptList::MarkChildren() { // 0x5d9970
	if (element.type == DataType::SCRIPT)
		for (uint32_t i = 0; i < size; i++)
			element.Mark(at(i));
}

void ScriptList::copy(uint32_t index, uint8_t *from) const {
	element.Copy(at(index), element.type == DataType::NATIVE ? static_cast<const void*>(&from) : from);
}

void ScriptList::destroy(uint32_t first, uint32_t end) { // 0x5d9530
	for (uint32_t i = first; i < end; i++)
		element.Destroy(at(i));
	if (first < end)
		memset(at(first), 0, size_t(end - first) * element.stride);
}

std::unique_ptr<uint64_t[]> ScriptList::allocate(uint32_t count) const {
	return std::unique_ptr<uint64_t[]>(new uint64_t[(size_t(count) * element.stride + 7) / 8]());
}

// `added` can be inside of this list, so it is copied before the old elements are gone
void ScriptList::grow(uint32_t minimum, const DataValue *added) { // 0x5d95b0
	const uint32_t oldCapacity = capacity;
	capacity = std::max(minimum, capacity == 0 ? 1 : capacity > 128 ? capacity + 128 : capacity * 2);
	auto old = allocate(capacity);
	old.swap(data);
	if (added)
		element.Copy(at(size), added);
	for (uint32_t i = 0; i < size; i++)
		copy(i, reinterpret_cast<uint8_t*>(old.get()) + size_t(i) * element.stride);
	if (oldCapacity) {
		old.swap(data);
		destroy(0, size);
		old.swap(data);
	}
}

void ScriptList::Assign(const ScriptList& other) { // 0x5d9b00
	if (this == &other || element.type != other.element.type || element.native != other.element.native)
		return;
	destroy(0, size);
	capacity = size = other.size;
	data = allocate(size);
	for (uint32_t i = 0; i < size; i++)
		copy(i, other.at(i));
}

bool ScriptList::Call(uint32_t method, const DataValue *args, void *result) {
	switch (method) {
	case SIZE: // 0x5d94d0
		memcpy(result, &size, 4);
		return true;
	case CLEAR: // 0x5d9740
		destroy(0, size);
		size = 0;
		return true;
	case RESIZE: { // 0x5d9620. Retail does not check the size
		const uint32_t count = args[0].int32Value;
		if (count > maxSize)
			return false;
		if (count > capacity)
			grow(count, nullptr);
		destroy(count, size);
		for (; size < count; size++)
			element.Init(at(size));
		size = count;
		return true;
	}
	case REMOVE: { // 0x5d9720, an index outside is ignored
		const uint32_t index = args[0].int32Value;
		if (index >= size)
			return true;
		for (uint32_t i = index; i + 1 < size; i++) {
			destroy(i, i + 1);
			copy(i, at(i + 1));
		}
		size--;
		destroy(size, size + 1);
		return true;
	}
	case PUSH: // 0x5d9800
		if (size == maxSize)
			return false;
		if (size == capacity)
			grow(size + 1, &args[0]);
		else
			element.Copy(at(size), &args[0]);
		size++;
		return true;
	case POP: // 0x5d9870
		if (size) {
			size--;
			destroy(size, size + 1);
		}
		return true;
	}
	return false;
}

}
