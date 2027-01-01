#include <cstring>
#include <iterator>
#include <random>
#include "cdcSound/SoundVariables.h"
#include "NativeFunctions.h"
#include "NativeScriptType.h"
#include "ScriptManager.h"

namespace cdc {

namespace {

// They follow the 32-bit DXHRDC.exe. A bool is one byte.

void nothing(void*, int32_t, DataValue*, void*) {} // debug output, which is empty in retail

template<bool value> void constant(void*, int32_t, DataValue*, void *result) {
	*static_cast<uint8_t*>(result) = value;
}

void returnInt(void *result, uint32_t value) { memcpy(result, &value, 4); }
void returnFloat(void *result, float value) { memcpy(result, &value, 4); }

uint32_t random31() { // retail has another generator, so the numbers differ
	static std::mt19937 generator;
	return generator() >> 1;
}

void randomInt(void*, int32_t, DataValue *args, void *result) { // both limits are included
	const uint32_t first = args[0].int32Value, count = args[1].int32Value - first + 1;
	returnInt(result, first + (count ? random31() % count : random31())); // retail divides by zero
}

void randomFloat(void*, int32_t, DataValue *args, void *result) {
	const double first = args[0].floatValue;
	returnFloat(result, float(first + random31() / 2147483648.0 * (args[1].floatValue - first)));
}

void isOdd(void*, int32_t, DataValue *args, void *result) {
	*static_cast<uint8_t*>(result) = args[0].int32Value & 1;
}

uint8_t *soundVariable(const DataValue& index) { // retail does not check the index
	if (index.int32Value < std::size(g_soundVariables))
		return &g_soundVariables[index.int32Value];
	fprintf(stderr, "Script: sound variable %d does not exist\n", index.intValue);
	return nullptr;
}

void getSoundVariable(void*, int32_t, DataValue *args, void *result) {
	const uint8_t *variable = soundVariable(args[0]);
	returnInt(result, variable ? *variable : 0);
}

void setSoundVariable(void*, int32_t, DataValue *args, void*) {
	if (uint8_t *variable = soundVariable(args[0]))
		*variable = uint8_t(args[1].int32Value);
}

template<int sign> void changeSoundVariable(void*, int32_t, DataValue *args, void*) {
	if (uint8_t *variable = soundVariable(args[0]))
		*variable = uint8_t(*variable + sign * int(args[1].int8Value));
}

void increment(void*, int32_t, DataValue *args, void *result) { returnInt(result, args[0].int32Value + 1); }

template<bool larger> void choose(void*, int32_t, DataValue *args, void *result) {
	const int32_t a = args[0].intValue, b = args[1].intValue;
	returnInt(result, (a > b) == larger ? a : b);
}

constexpr double unitsPerMeter = 316.0500183105469;
void toMeters(void*, int32_t, DataValue *args, void *result) {
	returnFloat(result, float(args[0].floatValue * 0.003164056222885847));
}
void fromMeters(void*, int32_t, DataValue *args, void *result) {
	returnFloat(result, float(args[0].floatValue * unitsPerMeter));
}

struct Entry { int32_t index; CallbackCallFunction *function; };

const Entry coreFunctions[] = {
	{0, nothing}, {1, nothing}, {2, nothing}, {3, nothing}, {4, nothing}, {5, nothing}, {6, nothing}, {7, nothing},
	{8, randomInt}, {9, randomFloat}, {13, isOdd},
	{15, constant<false>}, {16, constant<false>}, {17, constant<true>}, {19, constant<true>}, {20, constant<true>},
};

const Entry gameFunctions[] = {
	{2, nothing},
	{7, getSoundVariable}, {8, setSoundVariable}, {9, changeSoundVariable<1>}, {10, changeSoundVariable<-1>},
	{23, increment}, {24, choose<false>}, {25, choose<true>}, {28, toMeters}, {29, fromMeters},
	{41, constant<false>}, // whether the game is being saved or loaded. There are no saved games yet
};

// Whether an add-on is installed. The Director's Cut has 1, 2 and 4 (0x633BB0), and 0 stands for none. 0x6ABC50
void isInstalled(void*, int32_t, DataValue *args, void *result) {
	const uint32_t number = args[0].int32Value;
	*static_cast<uint8_t*>(result) = !number || (0b1011u >> ((number - 1) & 31) & 1);
}

const Entry addOnFunctions[] = {{0, isInstalled}};

// Has functions, but creates no objects. Derived native types do that.
template<size_t count> class BaseType final : public NativeScriptType {
	const Entry (&entries)[count];
	std::vector<NativeMethod> others; // of the game
public:
	BaseType(const char *package, const char *name, const Entry (&entries)[count], std::vector<NativeMethod> others = {}) :
		NativeScriptType(package, name), entries(entries), others(std::move(others)) {}
	bool InitType(ScriptType *scriptType) override {
		NativeScriptType::InitType(scriptType);
		for (auto& entry : entries)
			InitFunction(entry.index, entry.function);
		for (auto& entry : others)
			InitFunction(entry.index, entry.function);
		return true;
	}
};

}

void RegisterNativeFunctions(ScriptManager& manager, std::vector<NativeMethod> gameMethods) {
	static BaseType core("game/script/core/core", "corebase", coreFunctions);
	static BaseType game("game/script/game/game", "gamebase", gameFunctions, std::move(gameMethods));
	static BaseType addOns("game/script/game/game", "dlcsystem", addOnFunctions);
	manager.RegisterNativeScriptType(&core);
	manager.RegisterNativeScriptType(&addOns);
	manager.RegisterNativeScriptType(&game);
}

}
