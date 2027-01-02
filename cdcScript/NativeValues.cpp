#include <algorithm>
#include <cstdio>
#include <cstring>
#include <set>
#include <vector>
#include "NativeScriptType.h"
#include "NativeValues.h"
#include "ScriptManager.h"
#include "ScriptObject.h"
#include "ScriptStorage.h"

namespace cdc {

namespace {

constexpr char core[] = "game/script/core/core", game[] = "game/script/game/game";
constexpr uint32_t none = 0xFFFFFFFF;
using Layout = NativeValueLayout;

constexpr Layout layouts[] = {
	{core, "symbol", 2, {0}, 2, {{2, 0, 0}}},
	{core, "vector", 16, {0, 0, 0, 0}, 12, {{4, 0, 0}, {4, 4, 1}, {4, 8, 2}}},
	{core, "rotation", 16, {0, 0, 0, 0}, 12, {{4, 0, 0}, {4, 4, 1}, {4, 8, 2}}},

	{game, "instanceref", 8, {0, 0}, 4, {{4, 0, 0}}, Layout::ID_ONLY},
	{game, "unitref", 12, {0, 0, 0}, 2, {{2, 0, 0}}, Layout::ID_ONLY},
	{game, "scenarioref", 4, {0}, 4, {{4, 0, 0}}}, // retail leaves it uninitialized by default
	{game, "objectref", 4, {0}, 2, {{2, 0, 0}}},
	{game, "damagetype", 4, {0}, 4, {{4, 0, 0}}},
	{game, "soundendtype", 4, {0}, 2, {{2, 0, 0}}},
	{game, "aistate", 4, {0}, 4, {{4, 0, 0}}},
	{game, "tvshow", 4, {0}, 4, {{4, 0, 0}}},
	{game, "trophy", 4, {0}, 4, {{4, 0, 0}}},
	{game, "stance", 4, {1}, 1, {{1, 0, 0}}},
	{game, "occupation", 4, {none}, 4, {{4, 0, 0}}},
	{game, "animgraphrtvalue", 4, {0x86}, 4, {{4, 0, 0}}},
	{game, "upgradedescriptor", 4, {0x41}, 4, {{4, 0, 0}}},
	{game, "hudgroup", 4, {0}, 4, {{4, 0, 0}}},
	{game, "pickup", 4, {none}, 4, {{4, 0, 0}}},
	{game, "accesscode", 4, {none}, 4, {{4, 0, 0}}},
	{game, "goal", 4, {none}, 4, {{4, 0, 0}}},
	{game, "barkevent", 4, {none}, 4, {{4, 0, 0}}},
	{game, "lookat", 4, {none}, 4, {{4, 0, 0}}},

	{game, "aifaction", 4, {0}, 4, {{4, 0, 0}}},
	{game, "npcinteraction", 8, {0, none}, 8, {{4, 0, 0}, {4, 4, 1}}},
	{game, "inventoryitem", 16, {0, 0, 0, 0}, 8, {{4, 0, 1}, {2, 4, 2}}}, // the count is an int16
	{game, "augmentationupgrade", 12, {none, none, none}, 8, {{4, 0, 0}, {4, 4, 1}}}, // the last is the player
	{game, "sequencergraph", 8, {0, 0}, 4, {{4, 0, 1}}}, // retail keeps the address of the record
	{game, "action", 12, {0, 0, 0}, 8, {}, Layout::KEEPS_RECORD},
	{game, "conversation", 8, {0, 0}, 8, {}, Layout::KEEPS_RECORD}, // a NativeConversationInit
	{game, "inputmap", 8, {0, 0}, 4, {{4, 0, 1}}}, // id of a dtp::InputMap. Retail keeps the address of the record
	{game, "tutorialdata", 4, {0}, 4, {{4, 0, 0}}}, // DTP id, see NtTutorial.cpp
	// The record names the objective, the group of its locators and the one in it
	{game, "objectivescriptablelocator", 16, {0, 0, 0, 0}, 12, {{4, 0, 3}, {4, 4, 1}, {4, 8, 2}}},

	{game, "soundgroup", 4, {0}, 4, {{4, 0, 0}}}, // the index of the group, 0x7CBF60
	{game, "reverb", 4, {0}, 0x3C, {}, Layout::KEEPS_RECORD}, // see ReadReverb
	{game, "reverbpreset", 4, {0}, 4, {{4, 0, 0}}}, // retail keeps the address of the index

	// Both are a unit and an index in its post-processing data. Retail keeps the addresses of what is there
	{game, "deferredobjanimation", 8, {0, none}, 8, {{2, 0, 0}, {4, 4, 1}}},
	{game, "deferredobjgroup", 8, {0, none}, 8, {{2, 0, 0}, {4, 4, 1}}},
	{game, "deferredlight", 24, {0, 0, 0, 0, 0, 0}, 0x34, {}, Layout::KEEPS_RECORD}, // the id of an instance and its LightAnimations

	// Scripts can have these, but what uses them is missing. So their initial values are not read.
	{game, "instancestatus", 4, {0}, 0, {}},
	{game, "scaleformmovie", 8, {0, 0}, 0, {}}, // the movie and, once it is loaded, its instance. 0x7CFFA0
	{game, "health", 4, {0}, 0, {}},
	{game, "marker", 4, {0}, 0, {}},
	{game, "defendpoint", 8, {0, 0}, 0, {}},
	{game, "animgraphtransition", 8, {0, 0}, 0, {}},
	{game, "globalparams", 8, {0, 0}, 0, {}},
	{game, "light", 12, {0, 0, 0}, 0, {}},
	{game, "globalsref", 1, {0}, 0, {}}, // empty in retail
	{game, "globaleffect", 1, {0}, 0, {}},
	{game, "aimanager", 1, {0}, 0, {}},
	{game, "radarmanager", 1, {0}, 0, {}},

	{game, "playerref", 4, {0}, 0, {}},

	{game, "objective", 8, {0, 0}, 4, {{4, 0, 1}}, Layout::COPY_IGNORED},
	{game, "mission", 8, {0, 0}, 4, {{4, 0, 1}}, Layout::COPY_IGNORED},
	{game, "briefing", 8, {0, 0}, 8, {{4, 4, 1}}, Layout::COPY_IGNORED},

	{game, "uberobjectevent", 16, {0, none, none, 0}, 8, {{2, 0, 0}, {4, 4, 2}}},
	{game, "uberobjectquery", 12, {0, none, 0}, 8, {{2, 0, 0}, {4, 4, 1}}},
	{game, "uberobjectsectionid", 4, {none}, 8, {{4, 4, 0}}},
	{game, "uberobjectcommand", 8, {0, 0}, 8, {}, Layout::KEEPS_RECORD},
	{game, "waypointset", 8, {0, none}, 4, {{4, 0, 1}}}, // unit and in the upper half the set. Retail has its record before that
	{game, "waypointnode", 16, {none, none, none, 0}, 8, {{2, 0, 0}, {2, 2, 1}, {4, 4, 2}}},
};

// Values can start at any 4-byte slot of a script, which is a pointer-wide one here
uint8_t *wordAt(void *value, uint32_t i) { return static_cast<uint8_t*>(value) + i * 4 * slotScale; }

uint32_t load(const void *value, uint32_t i = 0) {
	uint32_t word;
	memcpy(&word, wordAt(const_cast<void*>(value), i), 4);
	return word;
}

void returnBool(void *result, bool value) { *static_cast<uint8_t*>(result) = value; }

// Methods. A comparison with nothing leaves the result as it is, like in retail.

template<uint32_t words> void equal(void *value, int32_t, DataValue *args, void *result) {
	if (const void *other = args[0].nativeValue) {
		bool same = true;
		for (uint32_t i = 0; i < words; i++)
			same = same && load(value, i) == load(other, i);
		returnBool(result, same);
	}
}

void equalSymbol(void *value, int32_t, DataValue *args, void *result) {
	if (const void *other = args[0].nativeValue)
		returnBool(result, !memcmp(value, other, 2));
}

void equalID(void *value, int32_t, DataValue *args, void *result) { // zero refers to nothing
	if (const void *other = args[0].nativeValue)
		returnBool(result, load(value) && load(value) == load(other));
}

void equalLocator(void *value, int32_t, DataValue *args, void *result) { // 0x7CEE90
	if (const void *other = args[0].nativeValue)
		returnBool(result, load(value, 3) && load(value, 1) == load(other, 1) &&
			load(value, 2) == load(other, 2) && load(value, 3) == load(other, 3));
}

void equalSet(void *value, int32_t, DataValue *args, void *result) { // the second word. 0x7D8BE0, which also takes all that are not loaded as equal
	if (const void *other = args[0].nativeValue)
		returnBool(result, load(value, 1) == load(other, 1));
}

void isValid(void *value, int32_t, DataValue*, void *result) {
	returnBool(result, int32_t(load(value)) >= 0);
}

void equalValid(void *value, int32_t, DataValue *args, void *result) {
	if (const void *other = args[0].nativeValue)
		returnBool(result, int32_t(load(value)) >= 0 && load(value) == load(other));
}

template<uint32_t word> void getWord(void *value, int32_t, DataValue*, void *result) {
	const uint32_t number = load(value, word);
	memcpy(result, &number, 4);
}

// Values of uber objects know the type of the script they are in. Retail refers to the type itself. This refers
// to a list of names that stays, because an event can be copied and outlive a script.
using Ancestry = std::vector<uint32_t>; // names and packages, the type itself first
constexpr uint32_t eventOwner = 3, queryOwner = 2, commandOwner = 1;

const Ancestry *ancestryOf(ScriptType *type) {
	static std::set<Ancestry> known;
	Ancestry list;
	for (; type; type = type->getParentType())
		list.push_back(type->blob->m_name.nocaseStr.m_id | uint32_t(type->blob->m_packageName) << 16);
	return &*known.insert(std::move(list)).first;
}

const Ancestry *ownerOf(const void *value, uint32_t ownerWord) {
	const Ancestry *owner;
	memcpy(&owner, wordAt(const_cast<void*>(value), ownerWord), sizeof(owner));
	return owner;
}

void setOwner(void *value, uint32_t ownerWord, ScriptType *type) {
	const Ancestry *owner = ancestryOf(type);
	memcpy(wordAt(value, ownerWord), &owner, sizeof(owner));
}

bool isA(const Ancestry& type, const Ancestry& base) {
	return std::find(type.begin(), type.end(), base.front()) != type.end();
}

bool isMeantFor(const void *value, uint32_t ownerWord, ScriptType *type) {
	const Ancestry *owner = ownerOf(value, ownerWord);
	if (!owner)
		return false;
	if (isA(*ancestryOf(type), *owner))
		return true;
	fprintf(stderr, "Script: a query or command for an uber object is used with another kind of object\n");
	return false;
}

void equalEvent(void *value, int32_t, DataValue *args, void *result) {
	const void *other = args[0].nativeValue;
	if (!other)
		return;
	const Ancestry *a = ownerOf(value, eventOwner), *b = ownerOf(other, eventOwner);
	returnBool(result, a && b && (isA(*a, *b) || isA(*b, *a)) && load(value, 2) == load(other, 2));
}

std::vector<NativeMethod> methods; // of the game

const NativeMethod plainMethods[] = {
	{"symbol", 0, equalSymbol},
	{"instanceref", 0, equalID},
	{"unitref", 0, equalID},
	{"scenarioref", 0, equal<1>},
	{"objectref", 0, equal<1>},
	{"damagetype", 0, equal<1>},
	{"soundendtype", 0, equal<1>},
	{"aistate", 0, equal<1>},
	{"stance", 0, equal<1>},
	{"occupation", 0, equal<1>},
	{"upgradedescriptor", 0, equal<1>},
	{"hudgroup", 0, equal<1>},
	{"inputmap", 0, equalSet}, // 0x83D0C0
	{"pickup", 0, equal<1>},
	{"augmentationupgrade", 0, equal<2>},
	{"objectivescriptablelocator", 0, equalLocator},
	{"goal", 0, isValid},
	{"goal", 1, equalValid},
	{"uberobjectevent", 0, equalEvent},
	{"uberobjectevent", 1, getWord<1>},
	{"waypointset", 0, equalSet},
	{"waypointnode", 0, equal<3>},
	{"waypointnode", 1, getWord<0>},
	{"waypointnode", 2, getWord<1>},
	{"waypointnode", 3, getWord<2>},
};

class NativeValueType final : public NativeScriptType {
	const NativeValueLayout& layout;
	uint32_t ownerWord = 0;

public:
	explicit NativeValueType(const NativeValueLayout& layout) :
		NativeScriptType(layout.package, layout.name), layout(layout)
	{
		if (!strcmp(name, "uberobjectevent")) ownerWord = eventOwner;
		if (!strcmp(name, "uberobjectquery")) ownerWord = queryOwner;
		if (!strcmp(name, "uberobjectcommand")) ownerWord = commandOwner;
		size = layout.size;
		align = layout.size < 4 ? 2 : 4;
	}

	bool InitType(ScriptType *scriptType) override {
		NativeScriptType::InitType(scriptType);
		for (auto& method : plainMethods)
			if (!strcmp(method.type, name))
				InitFunction(method.index, method.function);
		for (auto& method : methods)
			if (!strcmp(method.type, name))
				InitFunction(method.index, method.function);
		return true;
	}

	void InitValue(void *value, const void *record) override {
		for (uint32_t i = 0; i * 4 < size; i++)
			memcpy(wordAt(value, i), &layout.defaults[i], std::min(size, 4u));
		if (!record)
			return;
		if (layout.flags & Layout::KEEPS_RECORD)
			memcpy(value, &record, sizeof(record));
		for (auto& from : layout.loads) {
			uint32_t word = 0; // little endian
			memcpy(&word, static_cast<const uint8_t*>(record) + from.offset, from.bytes);
			if (from.bytes)
				memcpy(wordAt(value, from.word), &word, std::min(size, 4u));
		}
	}

	void CopyValue(void *value, const void *from) override {
		if (layout.flags & Layout::COPY_IGNORED)
			return;
		memmove(value, from, (layout.flags & Layout::ID_ONLY ? 4 : size) * slotScale);
	}

	void AttachValue(void *value, ScriptObject *owner) override {
		if (ownerWord)
			setOwner(value, ownerWord, owner->GetType());
	}
};

}

UberObjectEventValue::UberObjectEventValue(uint32_t objectId, uint32_t actor, uint32_t reaction, ScriptType *owner) {
	static_assert(sizeof(words) >= 16 * slotScale);
	const uint32_t values[] = {objectId, actor, reaction};
	for (uint32_t i = 0; i < 3; i++)
		memcpy(wordAt(words, i), &values[i], 4);
	setOwner(words, eventOwner, owner);
}

ScriptType *FindNativeBase(ScriptType *type, const char *base) {
	while (type && (!type->blob->m_nativeScriptName || strcmp(type->blob->m_nativeScriptName, base)))
		type = type->getParentType();
	return type;
}

Function *FindNativeFunction(ScriptType *type, const char *base, uint32_t index, int32_t numArgs) {
	type = FindNativeBase(type, base);
	if (!type || !type->blob->m_functions || type->blob->m_functions.size() <= index)
		return nullptr;
	Function& function = type->blob->m_functions[index];
	if (!function.prototype || int32_t(function.prototype->GetNumArgs()) != numArgs)
		return nullptr;
	return &function;
}

Function *FindUberObjectReaction(ScriptType *type) { return FindNativeFunction(type, "uberobjectbase", 6, 1); }
Function *FindUberObjectUsed(ScriptType *type) { return FindNativeFunction(type, "uberobjectbase", 18, 0); }
Function *FindUberObjectCanUse(ScriptType *type) { return FindNativeFunction(type, "uberobjectbase", 19, 0); }

bool GetUberObjectQuery(const void *value, ScriptType *type, uint32_t& query) {
	query = load(value, 1);
	return uint16_t(load(value)) && int32_t(query) >= 0 && isMeantFor(value, queryOwner, type);
}

bool GetUberObjectCommand(const void *value, ScriptType *type, uint32_t& handler) {
	const uint8_t *record;
	memcpy(&record, value, sizeof(record));
	if (!record || !isMeantFor(value, commandOwner, type))
		return false;
	memcpy(&handler, record + 4, 4);
	return true;
}

const NativeValueLayout *FindNativeValue(const char *name) {
	for (auto& layout : layouts)
		if (!strcmp(layout.name, name))
			return &layout;
	return nullptr;
}

void RegisterNativeValues(ScriptManager& manager, std::vector<NativeMethod> gameMethods) {
	methods = std::move(gameMethods);
	static std::vector<NativeValueType> types(std::begin(layouts), std::end(layouts));
	for (auto& type : types)
		manager.RegisterNativeScriptType(&type);
}

}
