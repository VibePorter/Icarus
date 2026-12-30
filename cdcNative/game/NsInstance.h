#pragma once
#include "cdcNative/game/NsGameBase.h"
#include "cdcScript/ScriptManager.h"

class Instance;

class NsInstance : public NsGameBase {
public:
	Instance *m_instance = nullptr; // 20

	NsInstance(cdc::ScriptType *ty) : NsGameBase(ty) {}
	void OnSequences() override { cdc::ScriptManager::s_instance->AddActiveObject(this); }
};
