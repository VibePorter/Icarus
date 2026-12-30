#pragma once
#include <cstdint>
#include <memory>
#include <vector>
#include "cdcScript/cdcScript.h"

namespace cdc {

class Function;
class ScriptObject;
class NativeSequence;
class ScriptSequence;
struct Prototype;

// Runs script functions. Functions without a call type run from start to end. Others are
// sequences: they can sleep, wait and start further sequences, see ScriptSequence.
//
// Not supported yet: changing state, threads (TSSTART, TPSTART, TEND), dynamic arrays
// as arguments or inside of others, maps, structs, and creating objects. Native values need an implementation of their
// type, see NativeValues.h, and native functions one of their own. A script that needs something
// else stops with an error on stderr, together with the scripts that called it. What it did
// before stays done.
//
// Behavior that is not obvious from an instruction follows the retail interpreter (0x5dde00).
class ScriptExec {
	friend class ScriptSequence;
public:
	struct Frame;

	// Returns false if the function could not run to its end. `result` can be null.
	// A string result has to start as null or a script string, see ScriptStorage.h. Native
	// values are passed by their address, and a native result has to be initialized.
	// A sequence runs until it has to wait. The object continues it later, without a result.
	static bool Call(ScriptObject *object, Function *function, int32_t numArgs, DataValue *args, void *result);

	// Adds the sequence for the state of the object to it, if there is one
	static bool StartState(ScriptObject *object);

	// Marks what the active calls on this object refer to
	static void MarkFrames(ScriptObject *object);

private:
	enum class Result { FAILED, DONE, WAITING };
	static Result Run(Frame& frame, ScriptSequence *sequence); // no sequence for functions without a call type
	static bool Call(Frame& caller, ScriptObject *object, Function *function);
	static bool StartEvent(ScriptObject *object, Function *function, DataValue *args);
	static bool StartChild(Frame& caller, ScriptSequence& parent, ScriptObject *object, Function *function);
	static bool StartNative(ScriptSequence& parent, ScriptObject *object, void *self, Function *function, DataValue *args);
	static std::shared_ptr<ScriptSequence> CreateSequence(ScriptObject *object, Function *function, DataValue *args);
	static bool CallNative(void *self, Function *function, int32_t numArgs, DataValue *args, void *result);
	static bool TakeArguments(Frame& caller, Prototype& prototype, DataValue *&args, void *&result);
};

// What a native function with call type 2 waits for, for example the end of a sound. It has to be on
// the heap. The function gets a std::unique_ptr<NativeSequence>* as its result and can leave that empty
// if there is nothing to wait for. It must not keep the address of the native value it was called on.
class NativeSequence {
public:
	virtual ~NativeSequence() = default;
	virtual bool IsActive() = 0; // asked once per frame. The script goes on when it is false.
	virtual void Process(float seconds) {} // comes first
};

// A script function that can wait, or a native one. It belongs to its object, or to the sequence
// that started it and then waits for it. An error also stops the sequences that wait. (Retail: also called ScriptExec)
class ScriptSequence {
	friend class ScriptExec;

	std::unique_ptr<ScriptExec::Frame> frame; // this
	std::unique_ptr<NativeSequence> native; // or this
	ScriptObject *const object; // null for native values
	std::vector<std::shared_ptr<ScriptSequence>> children; // oldest first
	float time = 0.0f; // left to wait
	bool running = false;
	bool ended = false;
	bool failed = false;

	static std::vector<ScriptSequence*> all;

public:
	ScriptSequence(ScriptObject *object, Function *function);
	ScriptSequence(ScriptObject *object, std::unique_ptr<NativeSequence> native);
	ScriptSequence(ScriptSequence const&) = delete;
	~ScriptSequence();

	bool IsActive() const { return !ended; }
	void Process(float seconds); // whoever calls this has to keep the sequence alive
	void End(); // with everything it started. If it is running now, it does not get further than its current call.
	void Mark(); // for the garbage collector

	static void EndAll(ScriptObject *object); // those that run on the object
	static void RemoveEnded(std::vector<std::shared_ptr<ScriptSequence>>& list);
};

}
