#pragma once
#include "cdcNative/game/NsGameBase.h"
#include "cdcScript/ScriptManager.h"

class Instance;

class NsInstance : public NsGameBase {
public:
	Instance *m_instance = nullptr; // 20
	bool visible = true; // 24, as scripts set it. Off means for a trigger volume that nothing triggers
	// Of an actor, 44. An NsController, see CONTROLLER_Of
	cdc::ScriptObject *m_controller = nullptr;
	bool m_askedForController = false;
	bool m_flag10C = false; // of an actor, set and asked by scripts. TODO: message 0x65 tells others
	static inline cdc::ScriptType *s_actorType = nullptr; // declares the function that creates one

	NsInstance(cdc::ScriptType *ty) : NsGameBase(ty) {}
	void MarkChildren() override { ScriptObject::MarkChildren(); cdc::GCMark(m_controller); }
	void OnSequences() override { cdc::ScriptManager::s_instance->AddActiveObject(this); }
};
