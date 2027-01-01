#include <algorithm>
#include <cstring>
#include <vector>
#include "NtClock.h"
#include "GameValues.h"
#include "cdcScript/NativeScriptType.h"
#include "cdcScript/NativeValues.h"
#include "cdcScript/ScriptManager.h"
#include "cdcScript/ScriptObject.h"

// Clocks are members of scripts and tell them when their time is up. Copies of a value share its state.

using namespace cdc;

namespace {

struct Clock { // 0x4D4680
	enum State { STOPPED, PAUSED, RUNNING };

	uint32_t references = 1;
	State state = STOPPED;
	float time = 0.0f;
	float limit = 0.0f;
	bool done = false; // has told its script
	bool repeats = false;
	const void *original; // address of the first value
	ScriptObject *owner = nullptr; // contains the original value, null when that is gone

	static std::vector<Clock*> all;

	explicit Clock(const void *value) : original(value) { all.push_back(this); }
	~Clock() { all.erase(std::remove(all.begin(), all.end(), this), all.end()); }

	void release() {
		if (--references == 0)
			delete this;
	}

	void update(float seconds);
};

std::vector<Clock*> Clock::all;

Clock& clockOf(const void *value) { return **static_cast<Clock* const*>(value); }

void Clock::update(float seconds) { // 0x4D47A0
	if (state != RUNNING)
		return;
	time += seconds; // also goes on afterwards
	if (done || time < limit)
		return;
	if (repeats)
		time -= limit;
	else
		done = true;
	Function *function = owner ? FindNativeFunction(owner->GetType(), "corebase", 28, 1) : nullptr;
	if (!function)
		return;
	GCPtr<ScriptObject> keep(owner);
	Clock *self = this;
	DataValue argument {};
	argument.nativeValue = &self;
	keep->CallFunction(keep->GetFunction(keep->GetState(), function->prototype->vtIndex), 1, &argument, nullptr);
}

void start(void *value, int32_t, DataValue*, void*) { // 0x4D45E0, from zero unless it runs
	Clock& clock = clockOf(value);
	if (clock.state == Clock::RUNNING)
		return;
	clock.done = false;
	clock.time = 0.0f;
	clock.state = Clock::RUNNING;
}

void stop(void *value, int32_t, DataValue*, void*) { clockOf(value).state = Clock::STOPPED; } // 0x4D4600

template<Clock::State from, Clock::State to> void change(void *value, int32_t, DataValue*, void*) { // 0x4D4610, 0x4D4620
	if (clockOf(value).state == from)
		clockOf(value).state = to;
}

void isRunning(void *value, int32_t, DataValue*, void *result) { // 0x4D4630
	*static_cast<uint8_t*>(result) = clockOf(value).state == Clock::RUNNING;
}

void getTime(void *value, int32_t, DataValue*, void *result) { memcpy(result, &clockOf(value).time, 4); } // 0x4D4640
void getLimit(void *value, int32_t, DataValue*, void *result) { memcpy(result, &clockOf(value).limit, 4); } // 0x4D4650

void setLimit(void *value, int32_t, DataValue *args, void*) { // 0x4D4660
	clockOf(value).limit = args[0].floatValue;
	clockOf(value).done = false;
}

void equal(void *value, int32_t, DataValue *args, void *result) { // 0x7C95A0
	if (args[0].nativeValue)
		*static_cast<uint8_t*>(result) = &clockOf(value) == &clockOf(args[0].nativeValue);
}

class NtClock_ScriptType final : public NativeScriptType {
public:
	NtClock_ScriptType() : NativeScriptType("game/script/core/core", "clock") { size = align = 4; }

	bool InitType(ScriptType *scriptType) override {
		NativeScriptType::InitType(scriptType);
		InitFunction(0, start);
		InitFunction(1, stop);
		InitFunction(2, change<Clock::RUNNING, Clock::PAUSED>);
		InitFunction(3, change<Clock::PAUSED, Clock::RUNNING>);
		InitFunction(4, isRunning);
		InitFunction(5, getTime);
		InitFunction(6, getLimit);
		InitFunction(7, setLimit);
		InitFunction(8, equal);
		return true;
	}

	void InitValue(void *value, const void *record) override { // 0x4D4880, 0x4D4900
		auto *clock = new Clock(value);
		if (auto *init = static_cast<const ClockInit*>(record)) {
			clock->state = init->running ? Clock::RUNNING : Clock::STOPPED;
			clock->limit = init->limit;
			clock->repeats = init->repeats;
		}
		*static_cast<Clock**>(value) = clock;
	}

	void AttachValue(void *value, ScriptObject *owner) override { // 0x4D45C0
		if (clockOf(value).original == value)
			clockOf(value).owner = owner;
	}

	// Retail only forgets the owner when that is gone. Here a clock also does when its first value is
	void DestroyValue(void *value) override {
		Clock& clock = clockOf(value);
		if (clock.original == value) {
			clock.original = nullptr;
			clock.owner = nullptr;
		}
		clock.release();
		*static_cast<Clock**>(value) = nullptr;
	}

	void CopyValue(void *value, const void *from) override {
		Clock *clock = &clockOf(from);
		if (clock == &clockOf(value))
			return;
		clock->references++;
		DestroyValue(value);
		*static_cast<Clock**>(value) = clock;
	}
};

}

void RegisterScriptClocks(ScriptManager& manager) {
	static NtClock_ScriptType type;
	manager.RegisterNativeScriptType(&type);
}

void UpdateScriptClocks(float seconds) {
	if (seconds <= 0.0f)
		return;
	const auto clocks = Clock::all;
	for (Clock *clock : clocks)
		clock->references++; // scripts can drop them
	for (Clock *clock : clocks) {
		clock->update(seconds);
		clock->release();
	}
}
