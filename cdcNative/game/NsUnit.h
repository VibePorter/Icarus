#pragma once
#include "cdcNative/game/NsGameBase.h"
#include "cdcScript/ScriptManager.h"

struct StreamUnit;

class NsUnit : public NsGameBase {
public:
	StreamUnit *m_unit = nullptr; // 20, null once the unit is removed

	NsUnit(cdc::ScriptType *ty) : NsGameBase(ty) {}
	void OnSequences() override { cdc::ScriptManager::s_instance->AddActiveObject(this); }
};
