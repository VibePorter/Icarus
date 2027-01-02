#include <cstdio>
#include "ScriptType.h"
#include "NativeScriptType.h"
#include "ScriptStorage.h"

namespace cdc {

static const char* nameof(ScriptType *ty) {
	if (!ty)
		return "(null)";
	else if (ty->blob->m_nativeScriptName)
		return ty->blob->m_nativeScriptName;
	else
		return "Unknown";
}

ScriptType::~ScriptType() {
	if (nativeScriptType && nativeScriptType->type == this)
		nativeScriptType->type = nullptr;
#ifdef ICARUS_NATIVE_RESOURCES
	delete[] payload;
#else
	delete[] (char*)blob;
#endif
}

const ScriptStorage& ScriptType::GetStorage() {
	if (!storage)
		storage = std::make_shared<ScriptStorage>(this);
	return *storage;
}

ScriptObject *ScriptType::CreateObject() {
	ScriptType *realNativeTy = getClosestNativeAncestor();
	if (!nativeScriptType) {
		printf("Native script type for '%s' not registered, can't instantiate script %x!\n", nameof(realNativeTy), sectionId);
		return nullptr;
	}
	if (realNativeTy != nativeScriptType->type) {
		printf("Native script type for '%s' not registered, instantiating '%s' instead.\n",
			nameof(realNativeTy),
			nameof(nativeScriptType->type));
	}
	ScriptObject *obj = nativeScriptType->CreateObject(this);
	// obj->OnConstruct();
	return obj;
}

ScriptType *ScriptType::getClosestNativeAncestor() {
	for (ScriptType *t = this; t; t = t->blob->m_superScriptType)
		if (t->blob->m_nativeScriptName)
			return t;

	return nullptr;
}

}
