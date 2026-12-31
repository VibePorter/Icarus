#include <cstring>
#include <memory>
#include <set>
#include <utility>
#include "NtCinematic.h"
#include "cdcNative/game/NsInstance.h"
#include "cdcScript/NativeScriptType.h"
#include "cdcScript/ScriptExec.h"
#include "cdcScript/ScriptManager.h"
#include "cdcWorld/Instance.h"
#include "game/Cinematic.h"

// Scripts play cinematics through game/Cinematic.h. One that does not
// load never exists, and a script that waits for it goes on after five seconds.

using namespace cdc;

namespace {

using Cinematic = std::pair<uint32_t, uint16_t>; // the index in a level and the id of the level

const Cinematic *get(const void *value) { return *static_cast<const Cinematic* const*>(value); }
CinematicId idOf(const Cinematic *cinematic) { return {cinematic->first, cinematic->second}; }
bool exists(const Cinematic *cinematic) { return cinematic && g_cinematics && g_cinematics->IsLoaded(idOf(cinematic)); }
bool playing(const Cinematic *cinematic) { return cinematic && g_cinematics && g_cinematics->IsPlaying(idOf(cinematic)); }

void returnBool(void *result, bool value) { *static_cast<uint8_t*>(result) = value; }

void load(void *value, int32_t, DataValue*, void *result) { // 0x4D8080
	const Cinematic *cinematic = get(value);
	returnBool(result, cinematic && g_cinematics && g_cinematics->Load(idOf(cinematic)));
}

void start(void *value, int32_t, DataValue *args, void *result) { // 0x4D8480
	const Cinematic *cinematic = get(value);
	const bool can = cinematic && (exists(cinematic) || args[0].int8Value);
	if (can && g_cinematics)
		g_cinematics->Start(idOf(cinematic));
	returnBool(result, can); // also if it did not load
}

void isThere(void *value, int32_t, DataValue*, void *result) { returnBool(result, exists(get(value))); } // 0x4D80D0, 0x4D80F0
void isPlaying(void *value, int32_t, DataValue*, void *result) { returnBool(result, playing(get(value))); } // 0x4D8520

void no(void*, int32_t, DataValue*, void *result) { returnBool(result, false); }

void equal(void *value, int32_t, DataValue *args, void *result) { // 0x834F40
	if (const void *other = args[0].nativeValue)
		returnBool(result, get(value) == get(other));
}

void stopPlaying(void *value, int32_t, DataValue*, void*) { // 0x4D8550
	if (playing(get(value)))
		g_cinematics->Stop(idOf(get(value)));
}

void stop(void *value, int32_t, DataValue*, void*) { // 0x4D8130
	if (exists(get(value)))
		g_cinematics->Stop(idOf(get(value)));
}

void keep(void *value, int32_t, DataValue*, void*) { // 0x4D8160
	if (exists(get(value)))
		g_cinematics->Keep(idOf(get(value)));
}

void release(void *value, int32_t, DataValue *args, void*) { // 0x4D84F0
	const auto *script = static_cast<NsInstance*>(static_cast<ScriptObject*>(args[0].object));
	if (script && script->m_instance && exists(get(value)))
		g_cinematics->Release(idOf(get(value)), uint32_t(script->m_instance->introUniqueID));
}

// Until a moment of the cinematic, or its end. Gives up if it does not begin after a while. 0x4D82F0
class WaitForCinematic final : public NativeSequence {
public:
	enum Moment { Started, After, BeforeEnd, Ended };
	WaitForCinematic(const Cinematic *cinematic, Moment moment, float frames) : cinematic(cinematic), moment(moment), frames(frames) {}

private:
	const Cinematic *cinematic; // these are never deleted
	const Moment moment;
	const float frames;
	float left = 5.0f;
	bool began = false, done = false;

	void Process(float seconds) override {
		const bool plays = playing(cinematic);
		if (!began && !plays) {
			left -= seconds;
			done = left <= 0.0f;
			return;
		}
		began = true;
		if (!plays || moment == Started) {
			done = true;
			return;
		}
		const float time = g_cinematics->Time(idOf(cinematic));
		if (moment == After)
			done = time >= frames;
		else if (moment == BeforeEnd)
			done = frames == 0.0f || time >= float(g_cinematics->Length(idOf(cinematic))) - frames; // no time is the start in retail too
	}
	bool IsActive() override { return !done; }
};

template<WaitForCinematic::Moment moment, bool hasTime>
void wait(void *value, int32_t, DataValue *args, void *result) { // 0x4D7F00, 0x4D8180, 0x4D8200, 0x4D7F50
	const float frames = hasTime ? args[0].floatValue : 0.0f;
	static_cast<std::unique_ptr<NativeSequence>*>(result)->reset(new WaitForCinematic(get(value), moment, frames > 0.0f ? frames : 0.0f));
}

class NtCinematic_ScriptType final : public NativeScriptType {
public:
	NtCinematic_ScriptType() : NativeScriptType("game/script/game/game", "cinematic") { size = align = 4; }

	bool InitType(ScriptType *scriptType) override {
		NativeScriptType::InitType(scriptType);
		InitFunction(0, load);
		InitFunction(1, start);
		InitFunction(2, isThere);
		InitFunction(3, isThere); // whether it is ready, here at once
		InitFunction(4, isPlaying);
		InitFunction(5, equal);
		InitFunction(6, stopPlaying);
		InitFunction(7, stop);
		InitFunction(8, keep);
		InitFunction(9, release);
		InitFunction(10, no); // always false in retail
		InitFunction(11, no);
		InitFunction(12, wait<WaitForCinematic::Started, false>);
		InitFunction(13, wait<WaitForCinematic::After, true>);
		InitFunction(14, wait<WaitForCinematic::BeforeEnd, true>);
		InitFunction(15, wait<WaitForCinematic::Ended, false>);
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
