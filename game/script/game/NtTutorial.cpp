#include <cstring>
#include "NtTutorial.h"
#include "cdcScript/NativeScriptType.h"
#include "cdcScript/ScriptManager.h"
#include "cdcScript/ScriptStorage.h"

// Volumes of the opening level offer the player a tutorial while they are inside. The main loop shows it.

using namespace cdc;

namespace {

const void *shownBy = nullptr; // address of the value
uint32_t shown = 0;

uint32_t dataOf(const void *value) {
	uint32_t id;
	memcpy(&id, value, 4);
	return id;
}

void hide(void *value, int32_t, DataValue*, void*) { // 0x7D87F0
	if (shownBy == value) {
		shownBy = nullptr;
		shown = 0;
	}
}

void show(void *value, int32_t, DataValue*, void*) { // 0x7D88B0, replaces the one it has
	if (const uint32_t id = dataOf(value)) {
		shownBy = value;
		shown = id;
	}
}

void setData(void *value, int32_t, DataValue *args, void*) { // 0x6A21D0
	const auto *data = static_cast<const uint8_t*>(args[0].nativeValue); // a tutorialdata
	if (!data)
		return;
	const uint32_t keyboard = dataOf(data + 4 * slotScale); // if it differs from that for gamepads
	const uint32_t id = keyboard ? keyboard : dataOf(data);
	memcpy(value, &id, 4);
}

class NtTutorial_ScriptType final : public NativeScriptType {
public:
	NtTutorial_ScriptType() : NativeScriptType("game/script/game/game", "tutorial") { size = 0x14; align = 4; }

	bool InitType(ScriptType *scriptType) override {
		NativeScriptType::InitType(scriptType);
		InitFunction(0, show);
		InitFunction(1, hide);
		InitFunction(2, setData);
		return true;
	}

	// The record names the movie, which is the same everywhere
	void InitValue(void *value, const void*) override { memset(value, 0, 4); }
	void DestroyValue(void *value) override { hide(value, 0, nullptr, nullptr); }
	void CopyValue(void *value, const void *from) override { memmove(value, from, 4); }
};

}

void RegisterTutorials(ScriptManager& manager) {
	static NtTutorial_ScriptType type;
	manager.RegisterNativeScriptType(&type);
}

uint32_t TUTORIAL_Get() { return shown; }

void TUTORIAL_Done() {
	shownBy = nullptr;
	shown = 0;
}
