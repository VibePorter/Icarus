#pragma once
#include <cstdint>
#include <vector>

namespace cdc {

struct DataMember;
class NativeScriptType;
class ScriptObject;
class ScriptType;

// Script code addresses members and locals by byte offsets that were compiled for 4-byte
// pointers. With 8-byte pointers every offset, stride and size from a script is doubled, so
// each 4-byte slot has room for a pointer. Native code that gets the address of script data
// has to expect the same: an int array has an element every 4 * slotScale bytes.
//
// Slots are zeroed first. An int or float only uses the low 32 bits, the rest stays zero.
constexpr uint32_t slotScale = sizeof(void*) / 4;

// A member, argument or local. Arrays are described by their elements.
struct ScriptField {
	uint32_t offset; // scaled
	uint32_t stride; // scaled. For dynamic arrays that of an element
	uint8_t type; // DataType::BaseType
	uint8_t count;
	uint8_t element; // type of the elements of a dynamic array
	uintptr_t init;
	NativeScriptType *native; // for native values, also as elements of a dynamic array

	// Returns null, or why the type cannot be stored yet. `size` is the unscaled size of the storage.
	const char *Set(DataMember& member, uint32_t size);
	void Init(uint8_t *storage) const; // expects zeroes
	void Attach(uint8_t *storage, ScriptObject *owner) const; // follows Init, not Copy
	void Copy(uint8_t *storage, const void *value) const; // instead of Init, for arguments. Not for arrays
	void Destroy(uint8_t *storage) const;
	void Mark(uint8_t *storage) const; // for the garbage collector
};

// Members of an object, including those of the parent types
struct ScriptStorage {
	uint32_t size; // unscaled
	std::vector<ScriptField> fields;

	// Members that cannot be stored yet are reported here and stay zero.
	explicit ScriptStorage(ScriptType *type);
};

// The implementation for values of a script type. Null if there is none, also if the type only
// inherits one from its parent, because then its values have another layout.
NativeScriptType *GetNativeValueType(ScriptType *type);

// Script strings are copies owned by their slot. They are made and freed with these.
void AssignScriptString(char *&slot, const char *value);
inline void FreeScriptString(char *&slot) { AssignScriptString(slot, nullptr); }

}
