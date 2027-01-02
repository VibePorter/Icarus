#pragma once
#include <string>
#include <unordered_map>
#include <vector>
#include "cdcScript/GCObject.h"
#include "cdcSys/RCObject.h"

namespace cdc {

class NativeScriptType;
class ScriptObject;

class ScriptManager : public RCObject {
public:
	static ScriptManager *s_instance;

	// using NativeScriptTypes = HashMap<ScriptSymbol, ArrayMap<ScriptSymbol, RCPtr<NativeScriptType> > >; // 175
	using NativeScriptTypes = std::unordered_map<std::string, std::unordered_map<std::string, NativeScriptType* > >; // 175

	NativeScriptTypes scriptTypeMap; // 18
	// NativeScriptType *defaultNativeScript; // 2C	
	// NativeScriptType *defaultNativeType;   // 30
	// ...

	ScriptManager() {
		// TODO
	}

	void RegisterNativeScriptType(NativeScriptType *nt);
	NativeScriptType *GetNativeScriptType(const char *packageName, const char *nativeName);

	// For units and instances without a script type of their own
	uint32_t defaultUnitType = 0;
	uint32_t defaultInstanceType = 0;
	uint32_t globalsType = 0; // of the object with the variables of the game
	uint32_t scriptingType = 0; // of the one that creates controllers

	// Objects whose sequences continue with every call of Process. An object leaves when it has
	// no more sequences.
	void AddActiveObject(ScriptObject *object);
	void RemoveActiveObject(ScriptObject *object);
	void Process(float seconds); // since the last call. Nothing happens for zero.

private:
	std::vector<GCPtr<ScriptObject>> activeObjects; // 34, a hash set in retail
};

}
