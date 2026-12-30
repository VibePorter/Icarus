#include <cstdio>
#include <cstring>
#include <memory>
#include <set>
#include <utility>
#include "NtCinematic.h"
#include "cdcScript/NativeScriptType.h"
#include "cdcScript/ScriptExec.h"
#include "cdcScript/ScriptManager.h"

// Icarus cannot play cinematics. The functions do what they do in retail when a cinematic does not
// load: it never exists, and a script that waits for it goes on after five seconds. Each attempt
// to load one is reported.
//
// TODO: a player. It has to report whether a cinematic exists, is ready (3) and has ended (12 to
// 15), and handle 6 to 9, which do nothing without one.

using namespace cdc;

namespace {

using Cinematic = std::pair<uint32_t, uint16_t>; // the index in an object and the id of the object

const Cinematic *get(const void *value) { return *static_cast<const Cinematic* const*>(value); }

bool load(const void *value) { // 0x4D8080
	if (const Cinematic *cinematic = get(value))
		fprintf(stderr, "Script: cinematic %u of object %u is skipped, there is no player for it yet\n", cinematic->first, cinematic->second);
	return false;
}

void returnBool(void *result, bool value) { *static_cast<uint8_t*>(result) = value; }

void loadNow(void *value, int32_t, DataValue*, void *result) { returnBool(result, load(value)); }

void start(void *value, int32_t, DataValue *args, void *result) { // 0x4D8480
	const bool loadFirst = args[0].int8Value != 0;
	if (loadFirst)
		load(value);
	returnBool(result, loadFirst && get(value)); // also if it did not load
}

void no(void*, int32_t, DataValue*, void *result) { returnBool(result, false); }

void nothing(void*, int32_t, DataValue*, void*) {}

void equal(void *value, int32_t, DataValue *args, void *result) { // 0x834F40
	if (const void *other = args[0].nativeValue)
		returnBool(result, get(value) == get(other));
}

// Until a moment of the cinematic. Gives up if there is none after a while. 0x4D82F0
class WaitForCinematic final : public NativeSequence {
	float left = 5.0f;
	void Process(float seconds) override { left -= seconds; }
	bool IsActive() override { return left > 0.0f; }
};

void wait(void*, int32_t, DataValue*, void *result) {
	static_cast<std::unique_ptr<NativeSequence>*>(result)->reset(new WaitForCinematic);
}

class NtCinematic_ScriptType final : public NativeScriptType {
public:
	NtCinematic_ScriptType() : NativeScriptType("game/script/game/game", "cinematic") { size = align = 4; }

	bool InitType(ScriptType *scriptType) override {
		NativeScriptType::InitType(scriptType);
		InitFunction(0, loadNow);
		InitFunction(1, start);
		for (int32_t query : {2, 3, 4, 10, 11}) // the last two are always false in retail
			InitFunction(query, no);
		InitFunction(5, equal);
		for (int32_t command : {6, 7, 8, 9})
			InitFunction(command, nothing);
		for (int32_t sequence : {12, 13, 14, 15})
			InitFunction(sequence, wait);
		return true;
	}

	void InitValue(void *value, const void *record) override { // 0x4D8750, values with the same record are equal
		static std::set<Cinematic> known;
		const Cinematic *cinematic = nullptr;
		if (record) {
			Cinematic key;
			memcpy(&key.first, record, 4);
			memcpy(&key.second, static_cast<const uint8_t*>(record) + 4, 2);
			cinematic = &*known.insert(key).first;
		}
		*static_cast<const Cinematic**>(value) = cinematic;
	}
	void CopyValue(void *value, const void *from) override { *static_cast<const Cinematic**>(value) = get(from); }
};

}

void RegisterScriptCinematics(ScriptManager& manager) {
	static NtCinematic_ScriptType type;
	manager.RegisterNativeScriptType(&type);
}
