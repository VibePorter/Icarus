#pragma once
#include <cstdint>
#include <cstdio>
#include "cdcScript/ScriptType.h"
#include "cdcSys/RCObject.h"

namespace cdc {

class ScriptObject;
class ScriptType;

class NativeScriptType : public RCObject {
public:
	const char *package; // 8
	const char *name; // C

	uint32_t size; // 14, bytes of a value as in the scripts. Zero if there are no values or they are not implemented
	uint32_t align; // 18

	ScriptType *type; // 1C
	// uint8_t success; // 20

public:
	NativeScriptType(const char *package, const char *name) :
		package(package), name(name), size(0), align(0), type(nullptr)
	{}

	virtual bool InitType(ScriptType *_type) { // C
		type = _type;
		type->nativeScriptType = this;
		// success = true;
		return true;
	}

	virtual ScriptObject *CreateObject(ScriptType *type) { return nullptr; } // 10

	// Values in members, locals and arguments of scripts. They have size * slotScale bytes, see
	// ScriptStorage.h, that are zero before InitValue. With 8-byte pointers ScriptConvert.cpp has
	// to convert the record of every type with a size.
	virtual void InitValue(void *value, const void *record) {} // 18, the default if there is no record
	virtual void DestroyValue(void *value) {} // 1C
	virtual void CopyValue(void *value, const void *from) {} // 20, to one that is initialized
	virtual void AttachValue(void *value, ScriptObject *owner) {} // 24, after the initialization of a member or local

	void InitFunction(int32_t index, CallbackCallFunction *nativeFunc) {
		auto& functions = type->blob->m_functions;
		if (!functions || index < 0 || size_t(index) >= functions.size()) {
			fprintf(stderr, "Script %s: has no function %d\n", name, index);
			return;
		}
		functions[index].nativeFunc = nativeFunc;
	}
};

}
