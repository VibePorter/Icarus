#include <algorithm>
#include "ScriptManager.h"
#include "ScriptObject.h"
#include "cdcScript/NativeScriptType.h"

namespace cdc {

ScriptManager *ScriptManager::s_instance = nullptr;

void ScriptManager::RegisterNativeScriptType(NativeScriptType *nt) {
	scriptTypeMap[nt->package][nt->name] = nt;
}

NativeScriptType *ScriptManager::GetNativeScriptType(const char *packageName, const char *nativeName) {
	if (packageName == nullptr || nativeName == nullptr)
		return nullptr;
	return scriptTypeMap[packageName][nativeName];
}

void ScriptManager::AddActiveObject(ScriptObject *object) {
	for (auto& active : activeObjects)
		if (active == object)
			return;
	activeObjects.push_back(object);
}

void ScriptManager::RemoveActiveObject(ScriptObject *object) {
	auto& list = activeObjects;
	list.erase(std::remove_if(list.begin(), list.end(), [=](auto& active) { return active == object; }), list.end());
}

void ScriptManager::Process(float seconds) { // 0x5daa60
	if (!(seconds > 0.0f))
		return;
	const auto objects = activeObjects; // scripts can add and remove some
	for (auto& object : objects)
		object->Process(seconds);
	auto& list = activeObjects;
	list.erase(std::remove_if(list.begin(), list.end(), [](auto& active) { return !active->HasSequences(); }), list.end());
}

}
