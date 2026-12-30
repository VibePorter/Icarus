#include <algorithm>
#include <memory>
#include <vector>
#include "NtSound.h"
#include "GameValues.h"
#include "cdc/dtp/script/scriptsound.h"
#include "cdcScript/NativeScriptType.h"
#include "cdcScript/ScriptExec.h"
#include "cdcScript/ScriptManager.h"
#include "cdcSound/SoundPlex.h"

// Sounds are members of scripts with a record that says what to play. Copies of a value, for example
// as an argument, share its state. When the member goes its sound ends in the way the record says.
//
// Missing: cues (methods 7 and 9), which no shipped script uses, and telling the script that a
// sound ended, for which one shipped script has a function.

using namespace cdc;

namespace {

struct SoundState {
	uint32_t references = 1;
	dtp::ScriptSound *sound = nullptr; // null if there is none, and when the original value is gone
	const void *original = nullptr; // address of the value with the record
	SoundHandle handle;
	std::unique_ptr<Anchor> anchor; // where it plays

	static std::vector<SoundState*> all; // with an anchor

	bool isPlaying() const { return handle.isSet() && *handle; }

	void follow(const Anchor *position) {
		all.erase(std::remove(all.begin(), all.end(), this), all.end());
		anchor.reset(position ? new Anchor(*position) : nullptr);
		if (position)
			all.push_back(this);
	}

	void end(SoundTypes::EndType type) {
		if (isPlaying())
			handle->End(type);
	}

	~SoundState() { follow(nullptr); }
};

std::vector<SoundState*> SoundState::all;

SoundState& stateOf(const void *value) { return **static_cast<SoundState* const*>(value); }

void setState(void *value, SoundState *state) { *static_cast<SoundState**>(value) = state; }

void start(SoundState& state, const Anchor *anchor) { // 0x4DEEC0
	if (!state.isPlaying()) {
		if (!state.sound)
			return;
		state.handle = SOUND_StartPaused(&state.sound->m_plex, 0.0f); // TODO: it starts at once
		if (!state.isPlaying()) // absent or not playable
			return;
		state.follow(nullptr);
	}
	if (anchor) {
		state.follow(anchor);
		state.handle->SetPosition(anchor->GetPosition());
		state.handle->controls3d.playbackType = 0x101; // 3D
	}
}

// Until the sound that plays now is over. A stream leaves its owner when it starts, see
// SoundPlexStream, so that is not noticed yet: the script goes on too early.
class WaitForSound final : public NativeSequence {
	SoundHandle handle;
public:
	explicit WaitForSound(const SoundState& state) { handle = state.handle; }
	bool IsActive() override { return handle.isSet() && *handle; }
};

void wait(const void *value, void *result) {
	if (stateOf(value).isPlaying())
		static_cast<std::unique_ptr<NativeSequence>*>(result)->reset(new WaitForSound(stateOf(value)));
}

void equal(void *value, int32_t, DataValue *args, void *result) {
	if (const void *other = args[0].nativeValue)
		*static_cast<uint8_t*>(result) = &stateOf(value) == &stateOf(other);
}

void playAt(void *value, int32_t, DataValue *args, void*) {
	auto *position = static_cast<const AnchorValue*>(args[0].nativeValue);
	if (position && position->anchor)
		start(stateOf(value), position->anchor);
}

void play(void *value, int32_t, DataValue*, void*) { start(stateOf(value), nullptr); }

void playAtAndWait(void *value, int32_t numArgs, DataValue *args, void *result) {
	playAt(value, numArgs, args, nullptr);
	wait(value, result);
}

void playAndWait(void *value, int32_t, DataValue*, void *result) {
	start(stateOf(value), nullptr);
	wait(value, result);
}

void onlyWait(void *value, int32_t, DataValue*, void *result) { wait(value, result); }

void end(void *value, int32_t, DataValue *args, void*) {
	if (const void *type = args[0].nativeValue)
		stateOf(value).end(SoundTypes::EndType(*static_cast<const uint32_t*>(type)));
}

void isPlaying(void *value, int32_t, DataValue*, void *result) {
	*static_cast<uint8_t*>(result) = stateOf(value).isPlaying();
}

void stop(void *value, int32_t, DataValue*, void*) {
	SoundState& state = stateOf(value);
	state.end(SoundTypes::k6);
	state.handle = SoundHandle();
	state.follow(nullptr);
}

class NtSound_ScriptType final : public NativeScriptType {
public:
	NtSound_ScriptType() : NativeScriptType("game/script/game/game", "sound") { size = align = 4; }

	bool InitType(ScriptType *scriptType) override {
		NativeScriptType::InitType(scriptType);
		InitFunction(0, equal);
		InitFunction(1, playAtAndWait);
		InitFunction(2, playAndWait);
		InitFunction(3, playAt);
		InitFunction(4, play);
		InitFunction(5, end);
		InitFunction(6, onlyWait);
		InitFunction(8, isPlaying);
		InitFunction(10, stop);
		return true;
	}

	void InitValue(void *value, const void *record) override {
		auto *state = new SoundState;
		if (record) {
			// The record belongs to the script and counts its users, also in retail
			state->sound = const_cast<dtp::ScriptSound*>(static_cast<const dtp::ScriptSound*>(record));
			state->sound->m_refCount++;
			state->original = value;
		}
		setState(value, state);
	}

	void DestroyValue(void *value) override { // 0x4DF680
		SoundState& state = stateOf(value);
		if (state.original == value) {
			// Afterwards the script can go, and what its sounds consist of
			if (--state.sound->m_refCount == 0)
				SOUND_StopAll(&state.sound->m_plex);
			else
				state.end(SoundTypes::EndType(state.sound->m_endType));
			state.sound = nullptr;
			state.original = nullptr;
		}
		if (--state.references == 0)
			delete &state;
		setState(value, nullptr);
	}

	void CopyValue(void *value, const void *from) override {
		SoundState *state = &stateOf(from);
		if (state == &stateOf(value))
			return;
		state->references++;
		DestroyValue(value);
		setState(value, state);
	}
};

}

void RegisterScriptSounds(ScriptManager& manager) {
	static NtSound_ScriptType type;
	manager.RegisterNativeScriptType(&type);
}

void UpdateScriptSounds() { // see 0x4DFA80
	const auto states = SoundState::all;
	for (SoundState *state : states) {
		if (state->isPlaying())
			state->handle->SetPosition(state->anchor->GetPosition());
		else
			state->follow(nullptr);
	}
}
