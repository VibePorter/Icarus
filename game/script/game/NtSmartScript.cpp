#include <cstdio>
#include <cstring>
#include "cdcResource/DTPTypes.h"
#include "cdcResource/ScriptSection.h"
#include "cdcScript/NativeInit.h"
#include "cdcScript/NativeScriptType.h"
#include "cdcScript/NativeValues.h"
#include "cdcScript/ScriptObject.h"
#include "cdcScript/ScriptManager.h"
#include "cdcScript/ScriptStorage.h"
#include "NtSmartScript.h"

using namespace cdc;

namespace {

// A smartscript mostly refers to a variable that scripts share. It is a resource of its own with
// a type and an initial value. Like in retail the current value is inside that resource, so it
// lasts until all levels that use it are gone. A smartscript can also have a value of its own.
//
// Bools, ints, floats and object-backed functions are implemented. Other expressions and values remain missing.

struct SmartValue { // two 4-byte slots each here with 8-byte pointers, 16 bytes in the scripts
	uint8_t *variable; // null if it has a value of its own
	uint32_t type; // NativeSmartInit::Type
	uint32_t value; // the initial one if there is a variable
	bool readOnly;
	bool hasParameters;
};
static_assert(sizeof(SmartValue) <= 16 * slotScale);

SmartValue& get(void *value) { return *static_cast<SmartValue*>(value); }

GameVariables restored; // not used yet since then
std::map<uint32_t, uint8_t*> used; // the resources by id, some of which can be gone

bool isLoaded(uint32_t id, const uint8_t *variable) { return DTPDataSection::getPointer(id) == variable; }

// The first use since the resource was loaded
void begin(SmartValue& smart) {
	uint8_t *variable = smart.variable;
	variable[4] = uint8_t(smart.type);
	memcpy(variable + 8, &smart.value, 4);
	for (uint32_t id = 0; id < 0x18000; id++) {
		if (!isLoaded(id, variable))
			continue;
		used[id] = variable;
		if (const auto it = restored.find(id); it != restored.end()) {
			variable[4] = it->second.type;
			memcpy(variable + 8, &it->second.value, 4);
			restored.erase(it);
		}
		return;
	}
}

// The current value in the resource. The first byte is its type, zero before it is used.
struct Current {
	uint8_t *type, *value;
	explicit Current(SmartValue& smart) :
		type(smart.variable ? smart.variable + 4 : nullptr), value(smart.variable ? smart.variable + 8 : nullptr)
	{
		if (type && !*type)
			begin(smart);
	}
};

bool isPlain(uint32_t type) {
	return type == NativeSmartInit::EMPTY || type == NativeSmartInit::BOOL || type == NativeSmartInit::INT || type == NativeSmartInit::FLOAT;
}

void read(SmartValue& smart, uint32_t& type, uint32_t& value) {
	type = smart.type;
	value = smart.value;
	if (const Current current(smart); current.type) {
		type = *current.type;
		memcpy(&value, current.value, 4);
	}
	if (!isPlain(type) && type != NativeSmartInit::OBJECT) {
		static bool known = false;
		if (!known)
			fprintf(stderr, "Script: a smartscript of type %u is not implemented. It has no value and cannot change, also in other scripts\n", type);
		known = true;
	}
}

template<uint32_t wanted> void write(void *self, uint32_t number) {
	SmartValue& smart = get(self);
	uint32_t type, value;
	read(smart, type, value);
	if (smart.readOnly || !isPlain(type))
		return;
	if (const Current current(smart); current.type) { // it can change to the other type
		*current.type = wanted;
		memcpy(current.value, &number, 4);
	} else {
		smart.type = wanted;
		smart.value = number;
	}
}

bool run(SmartValue& smart) {
	uint32_t type, value;
	read(smart, type, value);
	if (type != NativeSmartInit::OBJECT || !value)
		return false; // plain values have no action
	if (smart.hasParameters) { // TODO: 0x83D400 gives them to the members. None of the e-mails has any
		static bool known = false;
		if (!known)
			fprintf(stderr, "SmartScript: object script %x has parameters, which is not implemented and skipped, also in others\n", value);
		known = true;
		return false;
	}
	auto *scripts = static_cast<ScriptSection*>(g_resolveSections[8]);
	ScriptType *scriptType = scripts ? scripts->FindScript(value) : nullptr;
	if (!scriptType || !scriptType->blob) {
		fprintf(stderr, "SmartScript: object script %x is not loaded\n", value);
		return false;
	}
	Function *base = FindNativeFunction(scriptType, "smartfunction", 0, 0);
	GCPtr<ScriptObject> object = scriptType->CreateObject();
	if (!object)
		return false;
	object->Start();
	Function *function = base ? object->GetFunction(object->GetState(), base->prototype->vtIndex) : nullptr;
	if (!function) {
		fprintf(stderr, "SmartScript: object script %x has no execute function\n", value);
		return false;
	}
	const bool done = object->CallFunction(function, 0, nullptr, nullptr);
	if (object->HasSequences()) { // TODO: retail keeps the object in the variable, here it is gone after the call
		fprintf(stderr, "SmartScript: object script %x has to wait, which is not implemented. The rest is skipped\n", value);
		object->Stop();
	}
	return done;
}

void execute(void *self, int32_t, DataValue*, void*) { // 0x7D4FD0
	run(get(self));
}

void setBool(void *self, int32_t, DataValue *args, void*) { // 0x7D5070
	write<NativeSmartInit::BOOL>(self, args[0].int8Value != 0);
}

void setInt(void *self, int32_t, DataValue *args, void*) { // 0x7D52F0
	write<NativeSmartInit::INT>(self, args[0].int32Value);
}

void setFloat(void *self, int32_t, DataValue *args, void*) { // 0x7D5220
	write<NativeSmartInit::FLOAT>(self, args[0].int32Value);
}

void hasValue(void *self, int32_t, DataValue*, void *result) { // a variable counts as well. 0x83F670
	const SmartValue& smart = get(self);
	*static_cast<uint8_t*>(result) = smart.variable || smart.type != NativeSmartInit::EMPTY;
}

// There is no conversion: false or zero if it has another type

void getBool(void *self, int32_t, DataValue*, void *result) { // 0x7D2E00
	uint32_t type, value;
	read(get(self), type, value);
	*static_cast<uint8_t*>(result) = type == NativeSmartInit::BOOL && value;
}

template<uint32_t wanted> void getNumber(void *self, int32_t, DataValue*, void *result) {
	uint32_t type, value;
	read(get(self), type, value);
	if (type != wanted)
		value = 0;
	memcpy(result, &value, 4);
}

class NtSmartScript_ScriptType final : public NativeScriptType {
public:
	NtSmartScript_ScriptType() : NativeScriptType("game/script/game/game", "smartscript") { size = 16; align = 4; }

	bool InitType(ScriptType *scriptType) override {
		NativeScriptType::InitType(scriptType);
		InitFunction(1, execute);
		InitFunction(2, setBool);
		InitFunction(4, setFloat);
		InitFunction(5, setInt);
		InitFunction(8, hasValue);
		InitFunction(16, getBool);
		InitFunction(18, getNumber<NativeSmartInit::FLOAT>); // 0x7D3220
		InitFunction(19, getNumber<NativeSmartInit::INT>); // 0x7D3440
		return true;
	}

	void InitValue(void *value, const void *record) override { // 0x7D4620
		SmartValue& smart = get(value);
		smart = {};
		if (!record)
			return;
#ifdef ICARUS_NATIVE_RESOURCES
		const NativeSmartInit init = *static_cast<const NativeSmartInit*>(record);
#else
		const NativeSmartInit init = ReadSmartInit(static_cast<const uint8_t*>(record));
#endif
		smart.variable = init.variable;
		smart.type = init.type;
		smart.value = init.value;
		smart.readOnly = init.readOnly;
		smart.hasParameters = init.hasParameters;
	}

	void CopyValue(void *value, const void *from) override { get(value) = *static_cast<const SmartValue*>(from); }
};

class NtSmartFunction_ScriptType final : public NativeScriptType {
public:
	NtSmartFunction_ScriptType() : NativeScriptType("game/script/game/game", "smartfunction") {}
	ScriptObject *CreateObject(ScriptType *type) override { return new ScriptObject(type); }
};

}

void SMART_ReturnFloat(void*, int32_t, DataValue *args, void *result) { // 0x836AD0
	get(result) = {nullptr, NativeSmartInit::FLOAT, args[0].int32Value, false, false};
}

std::function<float()> SMART_Follow(const void *smartscript) {
	if (!smartscript)
		return nullptr;
	SmartValue smart = *static_cast<const SmartValue*>(smartscript);
	uint32_t type, value, id = 0;
	read(smart, type, value);
	if (type == NativeSmartInit::EMPTY || !isPlain(type))
		return nullptr;
	if (smart.variable)
		while (id < 0x18000 && !isLoaded(id, smart.variable))
			id++;
	return [smart, id]() mutable {
		if (smart.variable && (id >= 0x18000 || !isLoaded(id, smart.variable)))
			return 0.f;
		uint32_t type, value;
		read(smart, type, value);
		float number = 0.f;
		if (type == NativeSmartInit::FLOAT)
			memcpy(&number, &value, 4);
		else if (type == NativeSmartInit::INT)
			number = float(int32_t(value));
		else if (type == NativeSmartInit::BOOL)
			number = value ? 1.f : 0.f;
		return number;
	};
}

static SmartValue gameVariable(uint32_t id) { // 0x7D07F0
	NativeSmartInit init {};
#ifdef ICARUS_NATIVE_RESOURCES
	if (const auto *found = getDtp<NativeSmartInit>(id))
		init = *found;
#else
	void *variable = id >= 0x18000 ? reinterpret_cast<void*>(id) : DTPDataSection::getSize(id) >= 0x28 ? DTPDataSection::getPointer(id) : nullptr;
	if (variable) {
		uint8_t record[0x14] {};
		memcpy(record, &variable, 4);
		init = ReadSmartInit(record);
	}
#endif
	return {init.variable, init.type, init.value, init.readOnly || !init.variable, init.hasParameters};
}

bool GetGameBool(uint32_t id) {
	SmartValue value = gameVariable(id);
	uint8_t result;
	getBool(&value, 0, nullptr, &result);
	return result;
}

int32_t GetGameInt(uint32_t id) {
	SmartValue value = gameVariable(id);
	int32_t result;
	getNumber<NativeSmartInit::INT>(&value, 0, nullptr, &result);
	return result;
}

void SetGameBool(uint32_t id, bool number) {
	SmartValue value = gameVariable(id);
	write<NativeSmartInit::BOOL>(&value, number);
}

void SetGameInt(uint32_t id, int32_t number) {
	SmartValue value = gameVariable(id);
	write<NativeSmartInit::INT>(&value, uint32_t(number));
}

bool ExecuteGameSmartScript(uint32_t id) {
	if (!id || id >= 0x18000 || DTPDataSection::getSize(id) < 0x28) {
		fprintf(stderr, "SmartScript: reaction %x is not loaded\n", id);
		return false;
	}
	SmartValue value = gameVariable(id);
	return run(value);
}

GameVariables SaveGameVariables() {
	GameVariables values = restored;
	for (const auto& [id, variable] : used)
		if (isLoaded(id, variable) && variable[4]) {
			GameVariable& to = values[id];
			to.type = variable[4];
			memcpy(&to.value, variable + 8, 4);
		}
	return values;
}

void RestoreGameVariables(const GameVariables& values) {
	for (const auto& [id, variable] : used)
		if (isLoaded(id, variable))
			variable[4] = 0;
	used.clear();
	restored = values;
}

void RegisterSmartScripts(ScriptManager& manager) {
	static NtSmartScript_ScriptType smartScript;
	static NtSmartFunction_ScriptType smartFunction;
	manager.RegisterNativeScriptType(&smartScript);
	manager.RegisterNativeScriptType(&smartFunction);
}
