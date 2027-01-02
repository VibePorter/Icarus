#pragma once
#include <cstdint>
#include <cstring>

namespace cdc {

// The start of the data of an action. It has the serialized layout on x86, where it is used in place
struct NativeAction {
	const char *name;
	uint8_t unknown4;
	uint8_t kind; // 5, one of numbers that scripts know, what it stands for. It can have more of them
	uint32_t numKinds; // 8
	const uint8_t *kinds; // C
};
static_assert(sizeof(void*) != 4 || sizeof(NativeAction) == 0x10);
struct NativeActionInit {
	using Action = NativeAction;
	Action *actionDtp;
#ifdef ICARUS_NATIVE_RESOURCES
	uint32_t id; // if actionDtp is null, because the action belongs to a file that the script does not name
#endif
};

// These two have the serialized layout on x86, where they are used in place
struct NativeMarkerInit {
	uint16_t type; // 0
	uint16_t pad; // 2
	uint32_t word4;
	enum : uint32_t { HOSTED = 1, ADDED = 2 };
	uint32_t kind; // 8
	const void *data; // C, the id of a hosted marker as uint32_t, or a NativeMarkerPlace
};

struct NativeMarkerPlace {
	int16_t segment; // 0, -1 for a place in the world
	uint16_t pad2;
	uint16_t id; // 4
	uint16_t pad6;
	float position[3]; // 8
	float rotation[3]; // 14, in degrees
};
static_assert(sizeof(NativeMarkerPlace) == 0x20);

// The initial value of a smartscript: a shared variable or a value of its own
struct NativeSmartInit {
	enum Type : uint8_t { EMPTY = 0, OBJECT = 2, BOOL = 5, FLOAT = 6, INT = 7 };
	uint8_t *variable; // the resource of the shared variable, which has room for the current value
	uint32_t value; // scalar value, or the script type id of an OBJECT
	uint8_t type;
	bool readOnly;
	bool hasParameters; // of an OBJECT: initial values for its members, whose count follows the script type id
};

#ifndef ICARUS_NATIVE_RESOURCES
// From the serialized record, whose pointers are usable on x86. 0x7D4620
inline NativeSmartInit ReadSmartInit(const uint8_t *record) {
	NativeSmartInit init {};
	const uint8_t *value = record + 4; // of its own
	if (!record[0x10]) {
		memcpy(&init.variable, record, 4);
		if (!init.variable)
			return init;
		value = init.variable + 0x1C;
	}
	init.type = value[3];
	init.readOnly = value[8] & 1;
	const uint8_t *number;
	memcpy(&number, value + 4, 4);
	if (number && init.type == NativeSmartInit::BOOL)
		init.value = *number != 0;
	else if (number && (init.type == NativeSmartInit::INT || init.type == NativeSmartInit::FLOAT))
		memcpy(&init.value, number, 4);
	else if (number && init.type == NativeSmartInit::OBJECT) { // 0x7D4010
		memcpy(&init.value, number, 4);
		uint32_t parameters;
		memcpy(&parameters, number + 4, 4);
		init.hasParameters = parameters != 0;
	}
	return init;
}
#endif

// Which conversation a script means. It has the serialized layout on x86, where it is used in place
struct NativeConversationInit {
	enum : uint32_t { LINE = 0, INSTANCE = 1 };
	uint32_t kind;
	const uint32_t *target; // the id of an instance, which stands for it. For a LINE of a person also its index
};

struct NativeMusicInit {
	const char *name;
	uint32_t slotIndex;
};

}
