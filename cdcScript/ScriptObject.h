#pragma once
#include <memory>
#include <vector>
#include "cdcScript/GCObject.h"
#include "cdcScript/ScriptType.h" // so RCPtr knows ScriptType is derived from RCObject
#include "cdcSys/RCObject.h"
#include "cdcSys/SList.h"

namespace cdc {

class ScriptExec;
class ScriptSequence;
class ScriptType;
class Function;
union DataValue;

class ScriptObject : public GCObject {
	friend class ScriptExec;
	RCPtr<ScriptType> scriptType;
	uint8_t *m_instance; // C, state and members, see ScriptStorage.h
	std::vector<std::shared_ptr<ScriptSequence>> m_sequences; // 10, oldest first
	bool m_stopped = false;

public:
	ScriptObject(ScriptType*);

	void ConstructInstance();
	void DestructInstance();

	Function* GetFunction(int32_t state, int32_t vtIndex);
	Function *FindFunction(uint16_t name); // by its symbol, in the current state, or null
	// Returns false after an error or if there is nothing to call, see ScriptExec.h
	// Sequences run until they have to wait, Process continues them.
	bool CallFunction(Function *func, int32_t numArgs, DataValue *args, void *retVal);

	virtual void Start(); // starts the sequence for the current state
	void Stop(); // ends all sequences and does not allow new ones
	void Process(float seconds);
	bool IsStopped() const { return m_stopped; }
	bool HasSequences() const { return !m_sequences.empty(); }
	void AddSequence(std::shared_ptr<ScriptSequence> sequence);

	// The object got its first sequence, somebody has to call Process
	virtual void OnSequences() {}

	// virtual methods for GCObject
	~ScriptObject() override;
	void MarkChildren() override;
	void Finalize() override;
	const char* GetGCName() override;

	ScriptType *GetType() { return scriptType.Get(); }

	uint8_t GetState() {
		return m_instance ? m_instance[0] : 0;
	}
};

}
