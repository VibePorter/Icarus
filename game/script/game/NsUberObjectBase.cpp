#include <cstring>
#include "NsUberObjectBase.h"
#include "cdcNative/game/NsInstance.h"
#include "cdcObjects/UberObject.h"
#include "cdcScript/NativeScriptType.h"
#include "cdcScript/NativeValues.h"
#include "cdcScript/ScriptManager.h"
#include "cdcScript/Skipped.h"
#include "cdcWorld/Instance.h"
#include "GameValues.h"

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

// An anchor at a marker of a section. 0x4D7070
// Retail finds the section again each time the anchor is used. Here that happens once, as an
// object keeps its sections. Without the section the position is zero, like in retail.
static void sectionAnchor(void *self, int32_t, DataValue *args, void *result) {
	auto *script = static_cast<NsInstance*>(static_cast<ScriptObject*>(self));
	auto *composite = UberObjectComposite::Get(script->m_instance);
	if (!args[0].nativeValue || !composite)
		return;
	uint32_t index;
	memcpy(&index, args[0].nativeValue, 4);
	const Instance *section = composite->GetSection(index);
	const Anchor anchor {section ? uint32_t(section->introUniqueID) : 0x7FFFFFFF, Anchor::MARKER, uint32_t(args[1].int32Value)};
	static_cast<AnchorValue*>(result)->Set(&anchor);
}

// A setting that the level has for each object. Its meaning is not known, only that function 16
// is false without it. Retail crashes if the object has no such data, here it is false. 0x78BBE0
static void testSetting(void *self, int32_t, DataValue*, void *result) {
	auto *script = static_cast<NsInstance*>(static_cast<ScriptObject*>(self));
	auto *extra = script->m_instance ? static_cast<const dtp::IntroDataUberObject*>(script->m_instance->introData) : nullptr;
	*static_cast<uint8_t*>(result) = extra && extra->HasLinks() && extra->byte58;
}

// Neither the object nor one of its sections has a flag from its data. Its meaning is not known. 0x78B9C0
// TODO: retail says yes at once if something has set 7C of the object
static void hasNoFlag(void *self, int32_t, DataValue*, void *result) {
	const auto state = stateOf(static_cast<NsInstance*>(static_cast<ScriptObject*>(self)));
	const dtp::UberObjectProp *prop = state ? &state->GetProp() : nullptr;
	bool found = prop && (prop->Flags() & 1);
	for (uint32_t i = 0; prop && !found && i < prop->numSections; i++)
		found = prop->sectionList[i].pad50[8] & 1;
	*static_cast<uint8_t*>(result) = !found;
}

namespace {

class NsUberObjectBase_ScriptType final : public NativeScriptType {
public:
	NsUberObjectBase_ScriptType() : NativeScriptType("game/script/game/game", "uberobjectbase") {}
	bool InitType(ScriptType *scriptType) override {
		NativeScriptType::InitType(scriptType);
		InitFunction(0, testQuery);
		InitFunction(1, sendCommand);
		InitFunction(2, sectionAnchor);
		InitFunction(7, skipped<"adding a target of an uber object">);
		InitFunction(8, skipped<"removing a target of an uber object">);
		InitFunction(9, hasNoFlag);
		InitFunction(14, skipped<"a number of a section of an uber object">); // 0x78BB90, at 2D0 of the section
		InitFunction(15, testSetting);
		return true;
	}
	ScriptObject *CreateObject(ScriptType *scriptType) override { return new NsInstance(scriptType); }
};

}

void RegisterUberObjectBase(ScriptManager& manager) {
	static NsUberObjectBase_ScriptType type;
	manager.RegisterNativeScriptType(&type);
}
