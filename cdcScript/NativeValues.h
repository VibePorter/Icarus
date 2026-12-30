#pragma once
#include <cstdint>
#include <vector>
#include "cdcScript/cdcScript.h"

namespace cdc {

class Function;
class ScriptManager;
class ScriptType;

// Native types whose values are a few words without resources of their own. One word is as wide
// as a pointer and 4 bytes in the scripts. Layouts, defaults and records are those of the 32-bit
// DXHRDC.exe. Words that only unimplemented methods use are left out or stay at their default,
// for example the owner of an instanceref, which is for events.
struct NativeValueLayout {
	static constexpr uint32_t maxWords = 6;
	struct Load { uint8_t bytes, offset, word; }; // from the record of an initial value

	const char *package;
	const char *name;
	uint32_t size; // as in the scripts: 1, 2 or a multiple of 4
	uint32_t defaults[maxWords];
	uint32_t recordBytes; // zero if it is not read
	Load loads[3];
	enum : uint8_t {
		COPIES = 0,
		ID_ONLY = 1, // copying takes the first word only
		COPY_IGNORED = 2, // copying does nothing in retail
		KEEPS_RECORD = 4 // the first word is the address of the record
	};
	uint8_t flags;
};

const NativeValueLayout *FindNativeValue(const char *name); // null if it has no such layout

// An uberobjectevent for scripts
struct UberObjectEventValue {
	uint64_t words[4] {}; // enough for both pointer widths
	UberObjectEventValue(uint32_t objectId, uint32_t actor, uint32_t reaction, ScriptType *owner);
};

// The function of a native base type of `type`, null if it has no such type or function. It is
// virtual, so an object can have its own.
ScriptType *FindNativeBase(ScriptType *type, const char *base);
Function *FindNativeFunction(ScriptType *type, const char *base, uint32_t index, int32_t numArgs);

// The function that scripts of uber objects have for reactions of their object, null for others.
// It is virtual and takes an uberobjectevent.
Function *FindUberObjectReaction(ScriptType *type);
// The same for whether the player may use the object, which returns a bool, and for when the player does
Function *FindUberObjectCanUse(ScriptType *type);
Function *FindUberObjectUsed(ScriptType *type);

// The index in an uberobjectquery and an uberobjectcommand. They are only meant for scripts of the
// type that contains them. False for others, after a warning, and for an empty one.
bool GetUberObjectQuery(const void *value, ScriptType *type, uint32_t& query);
bool GetUberObjectCommand(const void *value, ScriptType *type, uint32_t& handler);

struct NativeMethod {
	const char *type;
	int32_t index;
	CallbackCallFunction *function; // `this` is the address of the value
};

// Registers all of them. Methods that need the game are given here, the others are built in.
// Scripts stop at a method that has no function.
void RegisterNativeValues(ScriptManager& manager, std::vector<NativeMethod> gameMethods = {});

}
