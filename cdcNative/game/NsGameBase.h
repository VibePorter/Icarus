#pragma once
#include "cdcNative/core/NsCoreBase.h"
#include "cdcScript/ScriptManager.h"

class NsGameBase : public NsCoreBase {
public:
	NsGameBase(cdc::ScriptType *ty) : NsCoreBase(ty) {}
};

// For scripts that extend gamebase or quest, which have no objects otherwise
class NsGameObject final : public NsGameBase {
public:
	explicit NsGameObject(cdc::ScriptType *ty) : NsGameBase(ty) {}
	void OnSequences() override { cdc::ScriptManager::s_instance->AddActiveObject(this); }
};
