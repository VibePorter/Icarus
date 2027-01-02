#include "NsDeadBody.h"
#include "cdc/dtp/objecttypes/deadbodyintro.h"
#include "cdcNative/game/NsInstance.h"
#include "cdcScript/NativeScriptType.h"
#include "cdcScript/ScriptManager.h"
#include "cdcWorld/Instance.h"

// The bodies that lie in a level. Nobody can search them yet.

using namespace cdc;

namespace {

void isSearched(void*, int32_t, DataValue*, void *result) { // 0x7B14C0, D of its items
	*static_cast<uint8_t*>(result) = false; // TODO
}

// 0x7B14E0. Only what the level gave it, as nobody can take it yet
void hasItems(void *self, int32_t, DataValue*, void *result) {
	const Instance *body = static_cast<NsInstance*>(static_cast<ScriptObject*>(self))->m_instance;
	const auto *intro = body && body->objectFamilyId == dtp::IntroDataDeadBody::family ? static_cast<const dtp::IntroDataDeadBody*>(body->introData) : nullptr;
	*static_cast<uint8_t*>(result) = intro && intro->type == dtp::IntroDataDeadBody::kType && intro->numItems;
}

class NsDeadBodyBase_ScriptType final : public NativeScriptType {
public:
	NsDeadBodyBase_ScriptType() : NativeScriptType("game/script/game/game", "deadbodybase") {}
	bool InitType(ScriptType *scriptType) override {
		NativeScriptType::InitType(scriptType);
		InitFunction(0, isSearched);
		InitFunction(1, hasItems);
		return true;
	}
	ScriptObject *CreateObject(ScriptType *scriptType) override { return new NsInstance(scriptType); }
};

}

void RegisterDeadBodies(ScriptManager& manager) {
	static NsDeadBodyBase_ScriptType type;
	manager.RegisterNativeScriptType(&type);
}
