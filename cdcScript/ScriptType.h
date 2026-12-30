#pragma once
#include <memory>
#include <string>
#include "cdcScript/cdcScript.h" // for DataValue
#include "cdcScript/DataType.h"
#include "cdcScript/ScriptName.h"
#include "cdcSys/RCObject.h"
#include "cdcSys/SArray.h"

namespace cdc {

class NativeScriptType;
class ScriptObject;
class ScriptType;
struct NativeScripts; // ScriptConvert.h
struct ScriptStorage; // ScriptStorage.h

// The structures up to ScriptTypeStreamData are serialized with 4-byte pointers. The x86
// engine uses them in place. With 8-byte pointers ScriptConvert.h has to build them.

struct DataMember { // line 219
	DataType m_type; // 0
	uint16_t m_offset; // C
	uint16_t m_name; // E
	uintptr_t m_init; // 10, value or pointer
};

struct Prototype { // 377
	ScriptType *scriptType;
	uint8_t flags4;
	uint8_t callType; // 5
	uint16_t vtIndex; // 6
	uint16_t id8;
	uint16_t idA;
	SArray<DataMember> args;
	DataType returnType;

	uint32_t GetNumArgs() {
		return args ? args.size() : 0;
	}
};

class Function { // 477
public:
	enum Flags {
		NATIVE = 1
	};

	Prototype *prototype;
	uint8_t  flags; // 4
	uint8_t  field5;
	uint16_t m_localSize; // 6, bytes of arguments and locals
	uint16_t field8;
	uint16_t m_stackSize; // A, values
	SArray<DataMember> m_locals;
	uint32_t padding10;
	CallbackCallFunction *nativeFunc; // 14
	SArray<uintptr_t> m_scriptFunc; // operands can be pointers
};

static_assert(sizeof(void*) != 4 || sizeof(Function) == 0x1C);

struct VTable { // 594
	uint16_t size;
	Function *funcs[];
};

struct VTableArray { // 624
	uint16_t size;
	uint8_t numStateFunctions; // 2
	uint8_t field_3;
	Function **stateFunctions; // 4, by state. Null for a state without one
	VTable **table; // 8

	// The sequence that runs while an object is in this state
	Function *FindStateFunction(uint8_t state) const {
		return state < numStateFunctions ? stateFunctions[state] : nullptr;
	}

	// Null if there is no such function. States without their own one share the first.
	Function *Find(int32_t state, int32_t vtIndex) const {
		if (vtIndex < 0 || vtIndex >= size || !table[vtIndex])
			return nullptr;
		const VTable& functions = *table[vtIndex];
		return functions.funcs[state >= 0 && state < functions.size ? state : 0];
	}
};

struct ScriptTypeStreamData { // 692
	uint32_t    m_version;
	uint16_t    field_4;
	uint16_t    field_6;
	ScriptName  m_name; // 08
	char       *m_nativeScriptPackageName; // 0C
	char       *m_nativeScriptName; // 10
	ScriptType *m_scriptType; // 14
	ScriptType *m_superScriptType; // 18
	uint16_t    m_instanceSize; // 1C, bytes of all members
	// TODO
	uint8_t     padding[0x2C-0x1E];
	// TODO
	SArray<DataMember>  m_members; // 2C
	uint32_t            padding30;
	Prototype          *m_prototypes; // 34
	SArray<Function>    m_functions; // 38
	VTableArray         m_vtables; // 3C
	SArray<ScriptType*> scriptTypeImports; // 48
	uint16_t m_depth; // 4C
	uint16_t m_packageName; // 4E
};

static_assert(sizeof(void*) != 4 || sizeof(ScriptTypeStreamData) == 0x50);

class ScriptType : public RCObject { // 749
public:
	ScriptTypeStreamData* blob;
	uint32_t size; // of the serialized data
#ifdef ICARUS_NATIVE_RESOURCES
	char *payload; // serialized data, kept for strings and initial values
	std::shared_ptr<NativeScripts> native; // owns the blob
#endif
	uint32_t loads = 0; // references held by section records
	NativeScriptType* nativeScriptType = nullptr;

	uint32_t sectionId = 0; // HACK, set by ScriptSection to obtain derivedName
	std::string derivedName; // HACK
private:
	std::shared_ptr<const ScriptStorage> storage;
public:
	const ScriptStorage& GetStorage(); // built for the first object
	ScriptObject *CreateObject();

#ifdef ICARUS_NATIVE_RESOURCES
	ScriptType(uint32_t size) : blob(nullptr), size(size), payload(new char[size]()) {} // blob follows after conversion
#else
	ScriptType(uint32_t size) : size(size) {
		blob = (ScriptTypeStreamData*) new char[size];
	}
#endif
	Function *GetVFunction(int32_t state, int32_t vtIndex) {
		return blob->m_vtables.Find(state, vtIndex);
	}
	virtual ~ScriptType();
	virtual void finalize() { /*TODO*/ }

	ScriptType *getParentType() { return blob->m_superScriptType; }

	ScriptType *getClosestNativeAncestor(); // HACK
};

}
