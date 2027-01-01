#pragma once
#include <cstdint>
#include "cdcNative/game/NsGameBase.h"

class Instance;
class NsInstance;
namespace cdc { class ScriptManager; }

// What steers a person or the player, as scripts see it. Retail has the AI and the input of the player in here
// (NsController, 0xAB5D24 and others). Here those are systems of their own, which this asks. See docs/SCRIPTS.md
class NsController final : public NsGameBase {
public:
	cdc::GCObject *actor = nullptr; // an NsInstance, 84
	bool enabled = true; // 90, 1 in retail if not

	explicit NsController(cdc::ScriptType *type) : NsGameBase(type) {}
	void MarkChildren() override;
	void Start() override { // when it is known whom it steers, which is after it was created
		if (actor)
			ScriptObject::Start();
	}
	void OnSequences() override { cdc::ScriptManager::s_instance->AddActiveObject(this); }
	Instance *GetInstance() const; // null once it is gone
};

// controller, playercontroller, aicontroller and globalscriptbase
void RegisterControllers(cdc::ScriptManager& manager);

// That of an actor, which its script creates when it is first asked for. Null if that has none. 0x784830
NsController *CONTROLLER_Of(NsInstance& actor);
// A new one that is known by a name, from the script of "globalscripting". 0x77E030
cdc::ScriptObject *CONTROLLER_Create(const char *name);
