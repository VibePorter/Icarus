#include <cstdio>
#include <cstring>
#include <map>
#include "cdcNative/game/NsInstance.h"
#include "cdcNative/game/NsUnit.h"
#include "cdcScript/NativeScriptType.h"
#include "cdcScript/ScriptManager.h"
#include "cdcScript/ScriptStorage.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/StreamUnit.h"
#include "NtSticky.h"

using namespace cdc;

namespace {

// Variables that outlive the script object they are in. They are kept by a name and by what the
// object belongs to: an instance, a level unit, or for others the script type. So they are still
// there when a level is loaded again.
//
// Retail also calls virtual functions 16 to 18 of gamebase when a value is set. They are empty and no
// shipped script has its own, so this is left out.

struct Key {
	enum Kind : uint8_t { INSTANCE = 0, UNIT = 1, TYPE = 2 };
	uint32_t owner;
	uint16_t name;
	Kind kind;
	bool operator<(const Key& other) const {
		if (owner != other.owner) return owner < other.owner;
		if (name != other.name) return name < other.name;
		return kind < other.kind;
	}
};

struct Sticky { // 24 bytes in the scripts
	ScriptObject *object; // that it is a member of. Only used until the key is known
	Key key;
	bool known;
};
static_assert(sizeof(Sticky) <= 24 * slotScale);

Sticky& get(void *value) { return *static_cast<Sticky*>(value); }

template<class T> std::map<Key, T> values; // zero if absent

// Retail finds the owner when the value is attached. Here objects get their instance or unit later.
bool resolve(Sticky& sticky) { // 0x8562C0
	if (sticky.known)
		return true;
	if (!sticky.object)
		return false;
	Key& key = sticky.key;
	if (auto *script = dynamic_cast<NsInstance*>(sticky.object)) {
		if (!script->m_instance)
			return false;
		key.owner = script->m_instance->introUniqueID;
		key.kind = Key::INSTANCE;
	} else if (auto *script = dynamic_cast<NsUnit*>(sticky.object)) {
		if (!script->m_unit)
			return false;
		key.owner = script->m_unit->StreamUnitID;
		key.kind = Key::UNIT;
	} else {
		const auto *blob = sticky.object->GetType()->blob;
		key.owner = blob->m_name.nocaseStr.m_id | uint32_t(blob->m_packageName) << 16;
		key.kind = Key::TYPE;
	}
	return sticky.known = true;
}

template<class T> void set(void *self, int32_t, DataValue *args, void*) { // 0x856620, 0x8566F0, 0x856680
	Sticky& sticky = get(self);
	if (!resolve(sticky)) {
		fprintf(stderr, "Script: sticky value %x has no owner and is not kept\n", sticky.key.name);
		return;
	}
	if constexpr (std::is_same_v<T, bool>)
		values<T>[sticky.key] = args[0].int8Value != 0;
	else
		memcpy(&values<T>[sticky.key], &args[0], sizeof(T));
}

template<class T> void read(void *self, int32_t, DataValue*, void *result) { // 0x4D9710, 0x4D9640, 0x4D96A0
	T value {};
	if (resolve(get(self)))
		if (const auto it = values<T>.find(get(self).key); it != values<T>.end())
			value = it->second;
	memcpy(result, &value, sizeof(T));
}

void equal(void *self, int32_t, DataValue *args, void *result) { // 0x84CB90, the same variable
	if (!args[0].nativeValue)
		return;
	Sticky& a = get(self), &b = get(args[0].nativeValue);
	*static_cast<uint8_t*>(result) = resolve(a) && resolve(b) && !(a.key < b.key) && !(b.key < a.key);
}

template<class T> class NtSticky_ScriptType final : public NativeScriptType {
public:
	explicit NtSticky_ScriptType(const char *name) : NativeScriptType("game/script/game/game", name) { size = 24; align = 4; }

	bool InitType(ScriptType *scriptType) override {
		NativeScriptType::InitType(scriptType);
		InitFunction(0, set<T>);
		InitFunction(1, read<T>);
		InitFunction(2, read<T>);
		InitFunction(3, equal);
		return true;
	}

	void InitValue(void *value, const void *record) override {
		get(value) = {};
		if (record)
			memcpy(&get(value).key.name, record, 2);
	}

	void AttachValue(void *value, ScriptObject *owner) override { get(value).object = owner; }

	void CopyValue(void *value, const void *from) override { // 0x84D8E0, refers to the same variable then
		Sticky& other = get(const_cast<void*>(from));
		resolve(other);
		Sticky copy = other;
		copy.object = nullptr; // it can end before the copy
		get(value) = copy;
	}
};

}

void RegisterStickyValues(ScriptManager& manager) {
	static NtSticky_ScriptType<bool> stickyBool("stickybool");
	static NtSticky_ScriptType<int32_t> stickyInt("stickyint");
	static NtSticky_ScriptType<float> stickyFloat("stickyfloat");
	manager.RegisterNativeScriptType(&stickyBool);
	manager.RegisterNativeScriptType(&stickyInt);
	manager.RegisterNativeScriptType(&stickyFloat);
}

void ResetStickyValues() { // 0x4E2C10
	values<bool>.clear();
	values<int32_t>.clear();
	values<float>.clear();
}

std::function<void()> SaveStickyValues() {
	return [bools = values<bool>, ints = values<int32_t>, floats = values<float>] {
		values<bool> = bools;
		values<int32_t> = ints;
		values<float> = floats;
	};
}
