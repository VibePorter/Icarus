#include <cstdint>
#include <new>
#include <string>
#include "NtMusic.h"
#include "cdcScript/NativeInit.h"
#include "cdcScript/NativeScriptType.h"
#include "cdcScript/ScriptManager.h"
#include "cdcScript/ScriptStorage.h"
#include "cdcSound/srmusic.h"

using namespace cdc;

namespace {

// Retail points to the name in the script, which a copy can outlive.
struct Music {
	std::string *name; // null if there is none
	int32_t slot;
};
static_assert(sizeof(Music) <= 8 * slotScale);

class NtMusic_ScriptType final : public NativeScriptType {
	static Music& get(void *value) { return *static_cast<Music*>(value); }
	static int32_t frames(const DataValue& seconds) { return int32_t(seconds.floatValue * 30.0); }

	static void equal(void *value, int32_t, DataValue *args, void *result) { // 0x4DE130
		if (void *address = args[0].nativeValue) {
			const Music& a = get(value), & b = get(address);
			*static_cast<uint8_t*>(result) = a.slot == b.slot && (a.name && b.name ? *a.name == *b.name : a.name == b.name);
		}
	}

	static void play(void *value, int32_t, DataValue *args, void*) { // 0x4DE180, fades the previous song out and this one in
		const Music& music = get(value);
		if (music.slot < 0)
			return;
		if (!music.name || music.name->empty()) // the same in retail
			SRMUSIC_StopMusic(music.slot, frames(args[0]));
		else
			SRMUSIC_PlayMusic(music.slot, music.name->c_str(), frames(args[0]), frames(args[1]));
	}

	static void stop(void *value, int32_t, DataValue *args, void*) { // 0x4DE1C0, whatever plays in the slot
		if (get(value).slot >= 0)
			SRMUSIC_StopMusic(get(value).slot, frames(args[0]));
	}

public:
	NtMusic_ScriptType() : NativeScriptType("game/script/game/game", "music") { size = 8; align = 4; }

	bool InitType(ScriptType *scriptType) override {
		NativeScriptType::InitType(scriptType);
		InitFunction(0, equal);
		// TODO: 1 loads a song that starts later. No shipped script calls it
		InitFunction(2, play);
		InitFunction(3, stop);
		return true;
	}

	void InitValue(void *value, const void *record) override {
		auto *init = static_cast<const NativeMusicInit*>(record);
		new (value) Music {init && init->name ? new std::string(init->name) : nullptr, init ? int32_t(init->slotIndex) : -1};
	}

	void DestroyValue(void *value) override {
		delete get(value).name;
		get(value).name = nullptr;
	}

	void CopyValue(void *value, const void *from) override {
		const auto& other = *static_cast<const Music*>(from);
		std::string *name = other.name ? new std::string(*other.name) : nullptr;
		delete get(value).name;
		get(value) = {name, other.slot};
	}
};

}

void RegisterScriptMusic(ScriptManager& manager) {
	static NtMusic_ScriptType type;
	manager.RegisterNativeScriptType(&type);
}
