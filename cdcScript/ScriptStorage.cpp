#include <cstdio>
#include <cstring>
#include <string>
#include "GCObject.h"
#include "NativeScriptType.h"
#include "ScriptDataCursor.h"
#include "ScriptList.h"
#include "ScriptStorage.h"
#include "ScriptType.h"

namespace cdc {

void AssignScriptString(char *&slot, const char *value) {
	char *copy = nullptr;
	if (value) {
		const size_t bytes = strlen(value) + 1;
		copy = new char[bytes];
		memcpy(copy, value, bytes);
	}
	delete[] slot; // last, because value can be the same string
	slot = copy;
}

NativeScriptType *GetNativeValueType(ScriptType *type) {
	NativeScriptType *native = type && type->blob ? type->nativeScriptType : nullptr;
	if (!native || !native->size)
		return nullptr;
	const char *package = type->blob->m_nativeScriptPackageName, *name = type->blob->m_nativeScriptName;
	return package && name && !strcmp(name, native->name) && !strcmp(package, native->package) ? native : nullptr;
}

// Unscaled, zero if the type cannot be stored yet
static uint32_t sizeOf(uint8_t type, const NativeScriptType *native) {
	switch (type) {
	case DataType::NATIVE:
		return native ? native->size : 0;
	case DataType::BOOL: case DataType::STATE:
		return 1;
	case DataType::INT: case DataType::FLOAT: case DataType::STRING:
	case DataType::SCRIPT: case DataType::ENUM: case DataType::NTENUM:
		return 4;
	}
	return 0;
}

const char *ScriptField::Set(DataMember& member, uint32_t size) {
	DataType *element = &member.m_type;
	type = element->type & 15;
	count = 1;
	this->element = DataType::DTVOID;
	native = nullptr;
	init = member.m_init;
	const bool list = type == DataType::DYNARRAY;
	if (type == DataType::ARRAY || list) {
		if ((member.m_type.type & 0x80) || !member.m_type.m_subType)
			return "compound array";
		if (init)
			return "array with initial values";
		element = member.m_type.m_subType;
		type = element->type & 15;
		if (!list)
			count = member.m_type.count;
	}
	if (type == DataType::NATIVE && ((element->type & 0x80) == 0 || element->m_compound))
		native = GetNativeValueType(element->GetScriptType());
	const uint32_t bytes = sizeOf(type, native);
	if (element != &member.m_type && !bytes)
		return "array of unsupported elements";
	switch (type) {
	case DataType::MAP: return "map";
	case DataType::NATIVE:
		if (!native)
			return "native value of a type that is not implemented";
		break;
	case DataType::STRUCT: return "struct";
	case DataType::STRUCT_REF: return "struct reference";
	case DataType::SCRIPT:
		if (init)
			return "object with an initial value";
	}
	if (!bytes)
		return "unknown type";
	if (member.m_offset + (list ? 4 : bytes * count) > size)
		return "outside the storage";
	offset = member.m_offset * slotScale;
	stride = bytes * slotScale;
	if (list) {
		this->element = type;
		type = DataType::DYNARRAY;
	}
	return nullptr;
}

void ScriptField::Init(uint8_t *storage) const {
	if (type == DataType::NATIVE) {
		// The initial value is the address of the address of a record
		const void *record = init ? *reinterpret_cast<const void* const*>(init) : nullptr;
		for (uint32_t i = 0; i < count; i++)
			native->InitValue(storage + offset + i * stride, record);
	} else if (type == DataType::DYNARRAY) {
		GCAssign(*reinterpret_cast<GCObject**>(storage + offset), static_cast<GCObject*>(new ScriptList(*this)));
	} else if (init) { // a value or the address of a string, never set for arrays
		Copy(storage, &init);
	}
}

void ScriptField::Attach(uint8_t *storage, ScriptObject *owner) const {
	if (type == DataType::NATIVE)
		for (uint32_t i = 0; i < count; i++)
			native->AttachValue(storage + offset + i * stride, owner);
}

void ScriptField::Copy(uint8_t *storage, const void *value) const {
	uint8_t *slot = storage + offset;
	switch (type) {
	case DataType::BOOL: case DataType::STATE:
		*slot = *static_cast<const uint8_t*>(value);
		break;
	case DataType::STRING:
		AssignScriptString(*reinterpret_cast<char**>(slot), *static_cast<const char* const*>(value));
		break;
	case DataType::SCRIPT:
		GCAssign(*reinterpret_cast<GCObject**>(slot), *static_cast<GCObject* const*>(value));
		break;
	case DataType::NATIVE: // given by its address
		native->InitValue(slot, nullptr);
		if (const void *from = *static_cast<const void* const*>(value))
			native->CopyValue(slot, from);
		break;
	default:
		memcpy(slot, value, 4);
	}
}

void ScriptField::Destroy(uint8_t *storage) const {
	if (type == DataType::STRING)
		for (uint32_t i = 0; i < count; i++)
			FreeScriptString(*reinterpret_cast<char**>(storage + offset + i * stride));
	else if (type == DataType::NATIVE)
		for (uint32_t i = 0; i < count; i++)
			native->DestroyValue(storage + offset + i * stride);
}

void ScriptField::Mark(uint8_t *storage) const {
	if (type == DataType::SCRIPT || type == DataType::DYNARRAY)
		for (uint32_t i = 0; i < count; i++)
			GCMark(*reinterpret_cast<GCObject**>(storage + offset + i * stride));
}

ScriptStorage::ScriptStorage(ScriptType *type) : size(type->blob->m_instanceSize) {
	uint32_t skipped = 0;
	const char *first = nullptr;
	std::string names; // of native types
	for (ScriptUniqueDataCursor cursor(type); !cursor.done(); cursor.advance()) {
		ScriptField field;
		if (const char *problem = field.Set(*cursor, size)) {
			if (!skipped++)
				first = problem;
			const ScriptType *of = (cursor->m_type.type & 15) == DataType::NATIVE ? cursor->m_type.GetScriptType() : nullptr;
			if (of && of->blob && of->blob->m_nativeScriptName)
				names += std::string(" ") + of->blob->m_nativeScriptName;
		} else {
			fields.push_back(field);
		}
	}
	if (skipped)
		fprintf(stderr, "Script %x: %u members cannot be stored yet and stay zero, the first is: %s%s\n",
			type->sectionId, skipped, first, names.c_str());
}

}
