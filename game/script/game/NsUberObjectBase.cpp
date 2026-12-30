#include "NsUberObjectBase.h"
#include "cdcNative/game/NsInstance.h"
#include "cdcObjects/UberObject.h"
#include "cdcScript/NativeScriptType.h"
#include "cdcScript/NativeValues.h"
#include "cdcScript/ScriptManager.h"

using namespace cdc;

static std::shared_ptr<UberObjectState> stateOf(NsInstance *script) {
	auto *composite = UberObjectComposite::Get(script->m_instance);
	return composite ? composite->GetState() : nullptr;
}

// Whether a query of the object holds, for example that a door is open. 0x4D70E0
static void testQuery(void *self, int32_t, DataValue *args, void *result) {
	auto *script = static_cast<NsInstance*>(static_cast<ScriptObject*>(self));
	const void *value = args[0].nativeValue;
	if (!value)
		return; // like in retail
	uint32_t query;
	auto state = stateOf(script);
	*static_cast<uint8_t*>(result) = state && GetUberObjectQuery(value, script->GetType(), query) && state->Test(query);
}

// Sends an event to the object, for example to open a door. 0x4D71D0
static void sendCommand(void *self, int32_t, DataValue *args, void*) {
	auto *script = static_cast<NsInstance*>(static_cast<ScriptObject*>(self));
	const void *value = args[0].nativeValue;
	uint32_t handler;
	auto state = stateOf(script);
	if (value && state && GetUberObjectCommand(value, script->GetType(), handler))
		state->Event(handler);
}

namespace {

class NsUberObjectBase_ScriptType final : public NativeScriptType {
public:
	NsUberObjectBase_ScriptType() : NativeScriptType("game/script/game/game", "uberobjectbase") {}
	bool InitType(ScriptType *scriptType) override {
		NativeScriptType::InitType(scriptType);
		InitFunction(0, testQuery);
		InitFunction(1, sendCommand);
		return true;
	}
	ScriptObject *CreateObject(ScriptType *scriptType) override { return new NsInstance(scriptType); }
};

}

void RegisterUberObjectBase(ScriptManager& manager) {
	static NsUberObjectBase_ScriptType type;
	manager.RegisterNativeScriptType(&type);
}
