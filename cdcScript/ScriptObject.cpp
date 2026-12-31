#include <cstdio>
#include "ScriptExec.h"
#include "ScriptManager.h"
#include "ScriptObject.h"
#include "ScriptStorage.h"
#include "ScriptType.h"

namespace cdc {

ScriptObject::ScriptObject(ScriptType *scriptType) :
	GCObject(),
	scriptType(scriptType),
	m_instance(nullptr)
{
	ConstructInstance(); // HACK
}

void ScriptObject::ConstructInstance() {
	const ScriptStorage& storage = scriptType->GetStorage();
	m_instance = new uint8_t[storage.size * slotScale + 1](); // the first byte is the state
	for (auto& field : storage.fields)
		field.Init(m_instance);
	for (auto& field : storage.fields)
		field.Attach(m_instance, this);
}

void ScriptObject::DestructInstance() {
	if (!m_instance)
		return;
	for (auto& field : scriptType->GetStorage().fields)
		field.Destroy(m_instance);
	delete[] m_instance;
	m_instance = nullptr;
}

Function *ScriptObject::GetFunction(int32_t state, int32_t vtIndex) {
	return scriptType->GetVFunction(state, vtIndex);
}

Function *ScriptObject::FindFunction(uint16_t name) {
	for (ScriptType *type = scriptType; type; type = type->getParentType())
		if (auto& functions = type->blob->m_functions)
			for (auto& function : functions)
				if (function.prototype && function.prototype->id8 == name)
					return GetFunction(GetState(), function.prototype->vtIndex);
	return nullptr;
}

bool ScriptObject::CallFunction(Function *func, int32_t numArgs, DataValue *args, void *retVal) {
	if (!func || !m_instance)
		return false;
	return ScriptExec::Call(this, func, numArgs, args, retVal);
}

void ScriptObject::Start() {
	m_stopped = false;
	if (!m_instance)
		return;
	ScriptExec::StartState(this);
	Process(0.0f);
}

void ScriptObject::Stop() {
	m_stopped = true;
	ScriptSequence::EndAll(this);
	for (auto& sequence : m_sequences) // they can be on other objects
		sequence->End();
	m_sequences.clear();
	if (ScriptManager::s_instance)
		ScriptManager::s_instance->RemoveActiveObject(this);
}

void ScriptObject::Process(float seconds) {
	const auto sequences = m_sequences; // they can add and end others
	for (size_t i = sequences.size(); i--;)
		sequences[i]->Process(seconds);
	ScriptSequence::RemoveEnded(m_sequences);
}

void ScriptObject::AddSequence(std::shared_ptr<ScriptSequence> sequence) {
	const bool first = m_sequences.empty();
	m_sequences.push_back(std::move(sequence));
	if (first)
		OnSequences();
}

ScriptObject::~ScriptObject() {
	DestructInstance();
}

void ScriptObject::MarkChildren() {
	if (m_instance)
		for (auto& field : scriptType->GetStorage().fields)
			field.Mark(m_instance);
	for (auto& sequence : m_sequences)
		sequence->Mark();
	ScriptExec::MarkFrames(this);
}

void ScriptObject::Finalize() {
	// TODO
}

const char* ScriptObject::GetGCName() {
	static char scriptobject_string_buffer[32];
	sprintf(scriptobject_string_buffer, "Script: %d", (int)scriptType->blob->m_name.nocaseStr.m_id);
	return scriptobject_string_buffer;
}

}
