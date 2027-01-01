#include <algorithm>
#include <cfloat>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include "ByteCodeEnum.h"
#include "NativeScriptType.h"
#include "ScriptExec.h"
#include "ScriptList.h"
#include "ScriptObject.h"
#include "ScriptStorage.h"

namespace cdc {

namespace {

constexpr uint32_t maxDepth = 200; // calls and sequences inside each other
constexpr uint32_t maxSequences = 5000; // that wait at the same time
constexpr uint32_t maxInstructions = 10000000; // for one call from the engine, including all calls inside

uint32_t instructionsLeft;
uint32_t depth;

struct Deeper {
	Deeper() { depth++; }
	~Deeper() { depth--; }
};

// Names the function by its place in the script. Always returns false.
bool fail(Function *function, const char *format, ...) {
	char text[160];
	va_list list;
	va_start(list, format);
	vsnprintf(text, sizeof(text), format, list);
	va_end(list);
	Prototype *prototype = function ? function->prototype : nullptr;
	ScriptType *type = prototype ? prototype->scriptType : nullptr;
	const char *name = type && type->blob && type->blob->m_nativeScriptName ? type->blob->m_nativeScriptName : "";
	int index = -1;
	if (type && type->blob && type->blob->m_functions) {
		auto& functions = type->blob->m_functions;
		for (size_t i = 0; i < functions.size() && index < 0; i++)
			if (&functions[i] == function)
				index = int(i);
	}
	fprintf(stderr, "Script %x %s, function %d: %s\n", type ? type->sectionId : 0, name, index, text);
	return false;
}

// Slots are as wide as a pointer, so this is right for every 32-bit type and for pointers.
uintptr_t loadSlot(const uint8_t *address) {
	uintptr_t value;
	memcpy(&value, address, sizeof(value));
	return value;
}

uintptr_t load(const uint8_t *address, uint32_t bytes) {
	if (bytes == 1)
		return *address;
	if (bytes == 2) {
		uint16_t value;
		memcpy(&value, address, 2);
		return value;
	}
	return loadSlot(address);
}

void set(DataValue& cell, uintptr_t value) { cell.address = reinterpret_cast<uint8_t*>(value); }
void set(DataValue& cell, float value) { set(cell, uintptr_t(0)); cell.floatValue = value; }
uintptr_t get(const DataValue& cell) { return reinterpret_cast<uintptr_t>(cell.address); }

// How many cells an instruction takes and leaves. Calls also take what their prototype says.
struct Effect { uint8_t pops, pushes; };

bool effectOf(uint32_t op, Effect& effect) {
	switch (op) {
	case SCMD_NOP: case SCMD_JMP: case SCMD_RET: case SCMD_START: case SCMD_SLEEP:
	case SCMD_CALL1: case SCMD_CALL2: case SCMD_CALL3:
	case SCMD_SSEQ1: case SCMD_SSEQ2: case SCMD_SSEQ3:
	case SCMD_PSEQ1: case SCMD_PSEQ2: case SCMD_PSEQ3:
		effect = {0, 0};
		return true;
	case SCMD_PUSH: case SCMD_PUSHI: case SCMD_PUSHI8: case SCMD_PUSHC:
	case SCMD_PUSHL8: case SCMD_PUSHL16: case SCMD_PUSHL32: case SCMD_PUSHLA: case SCMD_PUSHLR:
	case SCMD_PUSHS: case SCMD_NEW:
	case SCMD_PUSHS8: case SCMD_PUSHS16: case SCMD_PUSHS32: case SCMD_PUSHSA: case SCMD_PUSHSR:
		effect = {0, 1};
		return true;
	case SCMD_PUSHM8: case SCMD_PUSHM16: case SCMD_PUSHM32: case SCMD_PUSHMA: case SCMD_PUSHMR:
	case SCMD_PUSHT8: case SCMD_PUSHT16: case SCMD_PUSHT32: case SCMD_PUSHTA: case SCMD_PUSHTR:
	case SCMD_NEGI: case SCMD_NEGF: case SCMD_NOTB: case SCMD_INV:
	case SCMD_FTOI: case SCMD_FTOB: case SCMD_ITOF: case SCMD_ITOB: case SCMD_BTOI: case SCMD_BTOF:
	case SCMD_CTOI: case SCMD_CTOF: case SCMD_CTOB: case SCMD_ISTYPE:
		effect = {1, 1};
		return true;
	case SCMD_DREF8: case SCMD_DREF16: case SCMD_DREF32: case SCMD_DREFA: case SCMD_DREFR:
	case SCMD_ADDI: case SCMD_SUBI: case SCMD_MULI: case SCMD_DIVI: case SCMD_MODI:
	case SCMD_LTI: case SCMD_LTEQI: case SCMD_EQI: case SCMD_EQI8:
	case SCMD_ADDF: case SCMD_SUBF: case SCMD_MULF: case SCMD_DIVF:
	case SCMD_LTF: case SCMD_LTEQF: case SCMD_EQF: case SCMD_EQC:
	case SCMD_ANDB: case SCMD_ORB: case SCMD_XORB:
	case SCMD_AND: case SCMD_OR: case SCMD_XOR: case SCMD_SHL: case SCMD_SHR:
		effect = {2, 1};
		return true;
	case SCMD_DREFD:
		effect = {1, 2};
		return true;
	case SCMD_DBOUNDS:
		effect = {3, 2};
		return true;
	case SCMD_BOUNDS:
		effect = {2, 2};
		return true;
	case SCMD_MOVE8: case SCMD_MOVE32: case SCMD_MOVER: case SCMD_MOVEC: case SCMD_MOVEN:
	case SCMD_MOVED: case SCMD_MOVEU: case SCMD_MOVEAU:
		effect = {2, 0};
		return true;
	case SCMD_POP: case SCMD_JMPF: case SCMD_WAIT:
	case SCMD_CALLU: case SCMD_CALL4: case SCMD_CALL5:
	case SCMD_SSEQU: case SCMD_SSEQ4: case SCMD_SSEQ5:
	case SCMD_PSEQU: case SCMD_PSEQ4: case SCMD_PSEQ5:
		effect = {1, 0};
		return true;
	}
	return false;
}

int32_t divide(int32_t a, int32_t b) {
	if (b == 0)
		return a < 0 ? INT32_MIN : a > 0 ? INT32_MAX : 0;
	return b == -1 ? int32_t(0u - uint32_t(a)) : a / b; // INT32_MIN / -1 would trap
}

float divide(float a, float b) {
	if (b == 0.0f)
		return a > 0.0f ? -FLT_MAX : a < 0.0f ? FLT_MAX : 0.0f; // these signs are what retail has
	return a / b;
}

int32_t truncate(float value) { // NaN and values out of range give INT32_MIN, like cvttsd2si
	return value >= -2147483648.0f && value < 2147483648.0f ? int32_t(value) : INT32_MIN;
}

}

// The state of one call. While it runs there is also an Active.
struct ScriptExec::Frame {
	ScriptObject *const object;
	Function *const function;
	const uint32_t numLocals; // fields set up so far are destroyed with the frame
	uint32_t numFields = 0;
	uint8_t *locals = nullptr;
	DataValue *stack = nullptr;
	uint32_t numCells = 0;
	uint32_t pc = 0; // where to continue

private:
	RCPtr<ScriptType> type; // owns the function, which can belong to a parent of the object's type
	alignas(8) uint8_t buffer[512];
	std::unique_ptr<uint64_t[]> large;

	// Arguments first, then locals
	bool field(uint32_t index, ScriptField& result, bool report) {
		const uint32_t numArgs = function->prototype->GetNumArgs();
		const bool arg = index < numArgs;
		DataMember& member = arg ? function->prototype->args[index] : function->m_locals[index - numArgs];
		const char *problem = result.Set(member, function->m_localSize);
		if (arg && !problem && result.type == DataType::DYNARRAY)
			problem = "dynamic array";
		if (problem && report)
			fail(function, "%s %u cannot be stored: %s", arg ? "argument" : "local", arg ? index : index - numArgs, problem);
		return !problem;
	}

public:
	Frame(ScriptObject *object, Function *function) :
		object(object), function(function), numLocals(function->m_locals ? uint32_t(function->m_locals.size()) : 0),
		type(function->prototype->scriptType ? function->prototype->scriptType : object->GetType())
	{}
	Frame(Frame const&) = delete;

	bool setup(DataValue *args, void *result) {
		const uint32_t localBytes = (function->m_localSize * slotScale + 7) & ~7;
		const uint32_t bytes = localBytes + function->m_stackSize * sizeof(DataValue);
		if (bytes > sizeof(buffer)) {
			large.reset(new uint64_t[bytes / 8 + 1]());
			locals = reinterpret_cast<uint8_t*>(large.get());
		} else {
			memset(buffer, 0, bytes);
			locals = buffer;
		}
		stack = reinterpret_cast<DataValue*>(locals + localBytes);

		// Where to return a value is the first local
		if (function->prototype->returnType.type & 15) {
			if (function->m_localSize < 4)
				return fail(function, "no room for the return address");
			*reinterpret_cast<void**>(locals) = result;
		}
		const uint32_t numArgs = function->prototype->GetNumArgs();
		for (; numFields < numArgs + numLocals; numFields++) {
			ScriptField f;
			if (!field(numFields, f, true))
				return false;
			if (numFields >= numArgs)
				f.Init(locals);
			else if (function->prototype->args[numFields].m_type.type % 16 != DataType::ARRAY)
				f.Copy(locals, &args[numFields]);
			else
				return fail(function, "argument %u cannot be stored: array", numFields);
		}
		for (uint32_t i = numArgs; i < numFields; i++) {
			ScriptField f;
			if (field(i, f, false))
				f.Attach(locals, object);
		}
		return true;
	}

	void mark() {
		GCMark(object);
		for (uint32_t i = 0; i < numFields; i++) {
			ScriptField f;
			if (field(i, f, false))
				f.Mark(locals);
		}
	}

	~Frame() {
		for (uint32_t i = 0; i < numFields; i++) {
			ScriptField f;
			if (field(i, f, false))
				f.Destroy(locals);
		}
	}
};

namespace {

// A frame that runs right now, possibly inside others
struct Active {
	static Active *top;

	Active *const previous = top;
	ScriptExec::Frame& frame;
	ScriptSequence *const sequence;
	const GCPtr<ScriptObject> object; // also keeps the members and locals alive
	const Deeper deeper;

	Active(ScriptExec::Frame& frame, ScriptSequence *sequence) : frame(frame), sequence(sequence), object(frame.object) {
		if (!previous)
			instructionsLeft = maxInstructions;
		top = this;
	}
	Active(Active const&) = delete;
	~Active() { top = previous; }
};

Active *Active::top;

}

void ScriptExec::MarkFrames(ScriptObject *object) {
	for (Active *active = Active::top; active; active = active->previous) {
		if (active->object == object) {
			active->frame.mark();
			if (active->sequence) // it may not belong to anybody yet
				active->sequence->Mark();
		}
	}
}

bool ScriptExec::Call(ScriptObject *object, Function *function, int32_t numArgs, DataValue *args, void *result) {
	if (!function || !function->prototype)
		return fail(function, "call of a function that does not exist");
	Prototype& prototype = *function->prototype;
	if (numArgs < 0 || uint32_t(numArgs) < prototype.GetNumArgs())
		return fail(function, "called with %d of %u arguments", numArgs, prototype.GetNumArgs());

	if (function->flags & Function::NATIVE)
		return CallNative(object, function, numArgs, args, result);
	if (prototype.callType)
		return StartEvent(object, function, args);
	if (!function->m_scriptFunc)
		return fail(function, "has no code");
	if (depth >= maxDepth)
		return fail(function, "more than %u calls inside each other", maxDepth);

	Frame frame(object, function);
	return frame.setup(args, result) && Run(frame, nullptr) == Result::DONE;
}

std::shared_ptr<ScriptSequence> ScriptExec::CreateSequence(ScriptObject *object, Function *function, DataValue *args) {
	const char *problem = nullptr;
	if (!function->m_scriptFunc)
		problem = "has no code";
	else if (ScriptSequence::all.size() >= maxSequences)
		problem = "too many sequences wait at the same time";
	if (problem) {
		fail(function, "%s", problem);
		return nullptr;
	}
	auto sequence = std::make_shared<ScriptSequence>(object, function);
	return sequence->frame->setup(args, nullptr) ? sequence : nullptr;
}

// Runs on its own, so the caller does not stop with it
bool ScriptExec::StartEvent(ScriptObject *object, Function *function, DataValue *args) {
	if (object->m_stopped)
		return true;
	auto sequence = CreateSequence(object, function, args);
	if (!sequence)
		return false;
	sequence->Process(0.0f);
	if (sequence->IsActive())
		object->AddSequence(sequence);
	return !sequence->failed;
}

bool ScriptExec::StartChild(Frame& frame, ScriptSequence& parent, ScriptObject *object, Function *function) {
	DataValue *args;
	void *result; // not used, because the function can end after the caller
	TakeArguments(frame, *function->prototype, args, result);
	if (object->m_stopped)
		return true;
	if (function->flags & Function::NATIVE)
		return StartNative(parent, object, object, function, args);
	auto sequence = CreateSequence(object, function, args);
	if (!sequence)
		return false;
	parent.children.push_back(sequence);
	sequence->Process(0.0f);
	return !sequence->failed;
}

bool ScriptExec::StartNative(ScriptSequence& parent, ScriptObject *object, void *self, Function *function, DataValue *args) {
	if (!function->nativeFunc || function->prototype->callType != 2)
		return fail(function, "this native sequence is not implemented yet");
	if (ScriptSequence::all.size() >= maxSequences)
		return fail(function, "too many sequences wait at the same time");
	std::unique_ptr<NativeSequence> native;
	function->nativeFunc(self, function->prototype->GetNumArgs(), args, &native);
	if (native && !parent.ended)
		parent.children.push_back(std::make_shared<ScriptSequence>(object, std::move(native)));
	return true;
}

bool ScriptExec::StartState(ScriptObject *object) { // 0x5dd980
	Function *function = object->scriptType->blob->m_vtables.FindStateFunction(object->GetState());
	if (!function)
		return true;
	if (!function->prototype || function->prototype->GetNumArgs())
		return fail(function, "a state cannot have arguments");
	auto sequence = CreateSequence(object, function, nullptr);
	if (sequence)
		object->AddSequence(sequence);
	return sequence != nullptr;
}

std::vector<ScriptSequence*> ScriptSequence::all;

ScriptSequence::ScriptSequence(ScriptObject *object, Function *function) :
	frame(new ScriptExec::Frame(object, function)), object(object)
{
	all.push_back(this);
}

ScriptSequence::ScriptSequence(ScriptObject *object, std::unique_ptr<NativeSequence> native) :
	native(std::move(native)), object(object)
{
	all.push_back(this);
}

ScriptSequence::~ScriptSequence() {
	all.erase(std::find(all.begin(), all.end(), this));
}

void ScriptSequence::Process(float seconds) { // 0x5df640
	if (ended || running)
		return;
	if (native) {
		running = true;
		native->Process(seconds);
		const bool active = !ended && native->IsActive();
		running = false;
		if (!active)
			End();
		return;
	}
	if (depth >= maxDepth) {
		fail(frame->function, "more than %u sequences inside each other", maxDepth);
		failed = true;
		End();
		return;
	}
	const Deeper deeper;
	running = true;
	bool done = false;
	const auto started = children; // End drops them
	for (size_t i = started.size(); i-- && !ended && !failed;) {
		started[i]->Process(seconds);
		failed = started[i]->failed;
	}
	RemoveEnded(children);
	if (!ended && !failed && children.empty()) {
		time -= seconds;
		if (!(time > 0.0f)) {
			const auto result = ScriptExec::Run(*frame, this);
			failed = result == ScriptExec::Result::FAILED;
			done = result == ScriptExec::Result::DONE;
			if (time < 0.0f) // until here it shortens the next wait
				time = 0.0f;
		}
	}
	running = false;
	if (ended || failed || done)
		End();
}

void ScriptSequence::End() {
	ended = true;
	const auto started = std::move(children);
	children.clear();
	for (auto& child : started)
		child->End();
	if (!running) {
		frame.reset();
		native.reset();
	}
}

void ScriptSequence::RemoveEnded(std::vector<std::shared_ptr<ScriptSequence>>& list) {
	list.erase(std::remove_if(list.begin(), list.end(), [](auto& sequence) { return sequence->ended; }), list.end());
}

void ScriptSequence::Mark() {
	if (frame)
		frame->mark();
	if (native && object)
		GCMark(object);
	for (auto& child : children)
		child->Mark();
}

void ScriptSequence::EndAll(ScriptObject *object) {
	for (size_t i = 0; i < all.size();) {
		ScriptSequence *sequence = all[i];
		if (sequence->ended || sequence->object != object) {
			i++;
		} else {
			sequence->End();
			i = 0; // others can be gone
		}
	}
}

bool ScriptExec::CallNative(void *self, Function *function, int32_t numArgs, DataValue *args, void *result) {
	if (!function->nativeFunc || function->prototype->callType) // only a sequence can wait for one
		return fail(function, "this native function is not implemented yet");
	static const bool trace = [] { const char *mode = std::getenv("ICARUS_MENU_SMOKE"); return mode && !std::strcmp(mode, "first-level"); }();
	if (trace) {
		ScriptType *type=function->prototype->scriptType;
		const char *name=type&&type->blob?type->blob->m_nativeScriptName:nullptr;
		if(name&&(!std::strcmp(name,"sequencergraph")||!std::strcmp(name,"briefing"))){
			int index=-1;for(size_t i=0;i<type->blob->m_functions.size();++i)if(&type->blob->m_functions[i]==function){index=int(i);break;}
			std::fprintf(stderr,"First-level native type=%s function=%d args=%d\n",name,index,numArgs);
		}
	}
	function->nativeFunc(self, numArgs, args, result);
	return true;
}

// Takes the arguments and the return address below them from the stack. Returns false if there
// is no place for the result, then retail skips the call.
bool ScriptExec::TakeArguments(Frame& frame, Prototype& prototype, DataValue *&args, void *&result) {
	frame.numCells -= prototype.GetNumArgs();
	args = frame.stack + frame.numCells;
	result = nullptr;
	if (prototype.returnType.type & 15) {
		result = frame.stack[--frame.numCells].nativeValue;
		return result != nullptr;
	}
	return true;
}

bool ScriptExec::Call(Frame& frame, ScriptObject *object, Function *function) {
	DataValue *args;
	void *result;
	if (!TakeArguments(frame, *function->prototype, args, result))
		return true;
	if (function->prototype->callType && !(function->flags & Function::NATIVE)) {
		StartEvent(object, function, args);
		return true;
	}
	return Call(object, function, function->prototype->GetNumArgs(), args, result);
}

ScriptExec::Result ScriptExec::Run(Frame& frame, ScriptSequence *sequence) {
	const Active active(frame, sequence);
	auto fail = [](Function *function, const char *format, auto... values) {
		cdc::fail(function, format, values...);
		return Result::FAILED;
	};
	Function *const function = frame.function;
	ScriptObject *const self = frame.object;
	const uintptr_t *const code = function->m_scriptFunc.begin();
	const uint32_t size = uint32_t(function->m_scriptFunc.size());
	const uint32_t selfSize = self->scriptType->GetStorage().size;
	uint32_t pc = frame.pc;

	// Values on the stack do not survive, but there is still their number
	auto wait = [&] {
		std::fill_n(frame.stack, frame.numCells, DataValue{});
		frame.pc = pc;
		return Result::WAITING;
	};

	while (pc < size) {
		if (!instructionsLeft)
			return fail(function, "stopped after %u instructions", maxInstructions);
		instructionsLeft--;

		const uint32_t at = pc;
		const uintptr_t word = code[pc++];
		const uint32_t op = uint32_t(word >> 24 & 0xFF), zx = word & 0xFFFFFF;
		const int32_t sx = int32_t(zx ^ 0x800000) - 0x800000;

		Effect effect;
		if (word > UINT32_MAX || op >= SCMD_NUM_BYTECODE)
			return fail(function, "word %u is not an instruction", at);
		if (!effectOf(op, effect))
			return fail(function, "instruction %u, %s, is not supported yet", at, opcodeNames[op]);
		if (frame.numCells < effect.pops)
			return fail(function, "instruction %u, %s, needs more values than there are", at, opcodeNames[op]);
		if (frame.numCells - effect.pops + effect.pushes > function->m_stackSize)
			return fail(function, "instruction %u, %s, exceeds the stack of %u values", at, opcodeNames[op], function->m_stackSize);

		// Calls and both ways to start a sequence have the same variants
		const bool serial = op >= SCMD_SSEQU && op <= SCMD_SSEQ5, parallel = op >= SCMD_PSEQU && op <= SCMD_PSEQ5;
		const uint32_t call = parallel ? op - SCMD_PSEQU + SCMD_CALLU : serial ? op - SCMD_SSEQU + SCMD_CALLU : op;
		if (!sequence && (serial || parallel || op == SCMD_START || op == SCMD_SLEEP || op == SCMD_WAIT))
			return fail(function, "instruction %u, %s, is outside of a sequence", at, opcodeNames[op]);

		const uint32_t operands = call == SCMD_CALL2 ? 2 : op == SCMD_PUSH || op == SCMD_PUSHC || op == SCMD_ISTYPE || op == SCMD_NEW ||
			op == SCMD_MOVEU || op == SCMD_MOVEAU || op == SCMD_START || (call >= SCMD_CALLU && call <= SCMD_CALL5) ? 1 : 0;
		if (operands > size - pc)
			return fail(function, "instruction %u, %s, has no operand", at, opcodeNames[op]);
		const uintptr_t *const operand = code + pc;
		pc += operands;

		// The first value taken, which is also where a result goes. b is the topmost of two.
		DataValue *const cells = frame.stack + frame.numCells - effect.pops;
		DataValue& a = cells[0];
		DataValue& b = cells[1];
		frame.numCells += effect.pushes;
		frame.numCells -= effect.pops;

		// Loads from locals and members. An address has no size of its own.
		auto inside = [&](uint32_t bytes, uint32_t available) {
			if (zx <= available && bytes <= available - zx)
				return true;
			fail(function, "instruction %u, %s, is outside of %u bytes", at, opcodeNames[op], available);
			return false;
		};

		switch (call) {
		case SCMD_NOP: case SCMD_POP:
			break;
		case SCMD_PUSH: case SCMD_PUSHC:
			set(a, operand[0]);
			break;
		case SCMD_PUSHI:
			set(a, uintptr_t(uint32_t(sx)));
			break;
		case SCMD_PUSHI8:
			set(a, uintptr_t(uint8_t(zx)));
			break;

		case SCMD_PUSHL8: case SCMD_PUSHL16: case SCMD_PUSHL32: case SCMD_PUSHLR: {
			const uint32_t bytes = op == SCMD_PUSHL8 ? 1 : op == SCMD_PUSHL16 ? 2 : 4;
			if (!inside(bytes, function->m_localSize))
				return Result::FAILED;
			set(a, load(frame.locals + zx * slotScale, bytes));
			break;
		}
		case SCMD_PUSHLA:
			if (!inside(0, function->m_localSize))
				return Result::FAILED;
			a.address = frame.locals + zx * slotScale;
			break;

		case SCMD_PUSHS:
			set(a, uintptr_t(0));
			a.object = self;
			break;
		case SCMD_PUSHS8: case SCMD_PUSHS16: case SCMD_PUSHS32: case SCMD_PUSHSR: {
			const uint32_t bytes = op == SCMD_PUSHS8 ? 1 : op == SCMD_PUSHS16 ? 2 : 4;
			if (!inside(bytes, selfSize))
				return Result::FAILED;
			set(a, load(self->m_instance + zx * slotScale, bytes));
			break;
		}
		case SCMD_PUSHSA:
			if (!inside(0, selfSize))
				return Result::FAILED;
			a.address = self->m_instance + zx * slotScale;
			break;

		// Members of another object, zero if there is none
		case SCMD_PUSHM8: case SCMD_PUSHM16: case SCMD_PUSHM32: case SCMD_PUSHMA: case SCMD_PUSHMR: {
			auto *object = static_cast<ScriptObject*>(a.object);
			if (!object || !object->m_instance) {
				set(a, uintptr_t(0));
				break;
			}
			const uint32_t bytes = op == SCMD_PUSHMA ? 0 : op == SCMD_PUSHM8 ? 1 : op == SCMD_PUSHM16 ? 2 : 4;
			if (!inside(bytes, object->scriptType->GetStorage().size))
				return Result::FAILED;
			uint8_t *address = object->m_instance + zx * slotScale;
			if (bytes)
				set(a, load(address, bytes));
			else
				a.address = address;
			break;
		}

		// Relative to an address. A null address stays null.
		case SCMD_PUSHT8: case SCMD_PUSHT16: case SCMD_PUSHT32: case SCMD_PUSHTR:
			if (a.address)
				set(a, load(a.address + zx * slotScale, op == SCMD_PUSHT8 ? 1 : op == SCMD_PUSHT16 ? 2 : 4));
			break;
		case SCMD_PUSHTA:
			if (a.address)
				a.address += zx * slotScale;
			break;

		// Array element, index on top
		case SCMD_DREF8: case SCMD_DREF16: case SCMD_DREF32: case SCMD_DREFR: {
			const int32_t bytes = op == SCMD_DREF8 ? 1 : op == SCMD_DREF16 ? 2 : 4;
			if (a.address)
				set(a, load(a.address + ptrdiff_t(b.intValue) * bytes * int32_t(slotScale), bytes));
			break;
		}
		case SCMD_DREFA:
			if (a.address)
				a.address += ptrdiff_t(b.intValue) * ptrdiff_t(zx * slotScale);
			break;
		case SCMD_DREFD: { // the elements of a dynamic array and their number, for DBOUNDS
			auto *list = static_cast<ScriptList*>(a.object);
			set(a, uintptr_t(0));
			set(b, uintptr_t(list ? list->GetSize() : 0));
			if (list)
				a.address = list->GetData();
			break;
		}
		case SCMD_DBOUNDS: { // leaves the elements and the index
			const DataValue index = cells[2];
			const bool valid = index.int32Value < b.int32Value;
			if (!valid)
				set(a, uintptr_t(0));
			set(b, uintptr_t(valid ? index.int32Value : 0));
			break;
		}
		case SCMD_BOUNDS: // an index outside turns the array into null
			if (b.int32Value >= zx)
				set(a, uintptr_t(0));
			break;

		// Assignment of b to the address a, ignored if that is null
		case SCMD_MOVE8:
			if (a.address)
				*a.address = b.int8Value;
			break;
		case SCMD_MOVE32:
			if (a.address)
				memcpy(a.address, &b.int32Value, 4);
			break;
		case SCMD_MOVER:
			if (a.address)
				GCAssign(*reinterpret_cast<GCObject**>(a.address), b.object);
			break;
		case SCMD_MOVEC:
			if (a.address)
				AssignScriptString(*reinterpret_cast<char**>(a.address), b.stringValue);
			break;
		case SCMD_MOVED: // copies the elements
			if (a.address && b.object)
				if (auto *list = static_cast<ScriptList*>(*reinterpret_cast<GCObject**>(a.address)))
					list->Assign(*static_cast<ScriptList*>(b.object));
			break;
		case SCMD_MOVEN:
			if (a.address && b.address)
				memmove(a.address, b.address, zx * slotScale);
			break;

		case SCMD_MOVEU: case SCMD_MOVEAU: { // one native value, or an array of them
			auto *type = reinterpret_cast<ScriptType*>(operand[0]);
			NativeScriptType *native = GetNativeValueType(type);
			if (!native)
				return fail(function, "instruction %u, %s, copies a native value of a type that is not implemented: %s", at, opcodeNames[op],
					type && type->blob && type->blob->m_nativeScriptName ? type->blob->m_nativeScriptName : "unknown");
			if (a.address && b.address && a.address != b.address)
				for (uint32_t i = 0, count = op == SCMD_MOVEAU ? zx : 1; i < count; i++)
					native->CopyValue(a.address + i * native->size * slotScale, b.address + i * native->size * slotScale);
			break;
		}

		// Unsigned, because overflow wraps around
		case SCMD_NEGI: set(a, uintptr_t(0u - a.int32Value)); break;
		case SCMD_ADDI: set(a, uintptr_t(a.int32Value + b.int32Value)); break;
		case SCMD_SUBI: set(a, uintptr_t(a.int32Value - b.int32Value)); break;
		case SCMD_MULI: set(a, uintptr_t(a.int32Value * b.int32Value)); break;
		case SCMD_DIVI: set(a, uintptr_t(uint32_t(divide(a.intValue, b.intValue)))); break;
		case SCMD_MODI: set(a, uintptr_t(uint32_t(b.intValue == 0 || b.intValue == -1 ? 0 : a.intValue % b.intValue))); break;
		case SCMD_LTI: set(a, uintptr_t(a.intValue < b.intValue)); break;
		case SCMD_LTEQI: set(a, uintptr_t(a.intValue <= b.intValue)); break;
		case SCMD_EQI: set(a, uintptr_t(get(a) == get(b))); break; // also compares objects
		case SCMD_EQI8: set(a, uintptr_t(a.int8Value == b.int8Value)); break;

		case SCMD_NEGF: set(a, -a.floatValue); break;
		case SCMD_ADDF: set(a, a.floatValue + b.floatValue); break;
		case SCMD_SUBF: set(a, a.floatValue - b.floatValue); break;
		case SCMD_MULF: set(a, a.floatValue * b.floatValue); break;
		case SCMD_DIVF: set(a, divide(a.floatValue, b.floatValue)); break;
		case SCMD_LTF: set(a, uintptr_t(a.floatValue < b.floatValue)); break;
		case SCMD_LTEQF: set(a, uintptr_t(a.floatValue <= b.floatValue)); break;
		case SCMD_EQF: set(a, uintptr_t(a.floatValue == b.floatValue)); break;
		case SCMD_EQC: // retail crashes for null
			set(a, uintptr_t(a.stringValue && b.stringValue ? !strcmp(a.stringValue, b.stringValue) : a.stringValue == b.stringValue));
			break;

		case SCMD_NOTB: set(a, uintptr_t(!a.int8Value)); break;
		case SCMD_ANDB: set(a, uintptr_t(a.int8Value && b.int8Value)); break;
		case SCMD_ORB: set(a, uintptr_t(a.int8Value || b.int8Value)); break;
		case SCMD_XORB: set(a, uintptr_t(!a.int8Value != !b.int8Value)); break;
		case SCMD_AND: set(a, uintptr_t(a.int32Value & b.int32Value)); break;
		case SCMD_OR: set(a, uintptr_t(a.int32Value | b.int32Value)); break;
		case SCMD_XOR: set(a, uintptr_t(a.int32Value ^ b.int32Value)); break;
		case SCMD_SHL: set(a, uintptr_t(a.int32Value << (b.int32Value & 31))); break;
		case SCMD_SHR: set(a, uintptr_t(uint32_t(a.intValue >> (b.int32Value & 31)))); break;
		case SCMD_INV: set(a, uintptr_t(a.int32Value ^ UINT32_MAX)); break;

		// C is a string
		case SCMD_FTOI: set(a, uintptr_t(uint32_t(truncate(a.floatValue)))); break;
		case SCMD_FTOB: set(a, uintptr_t(a.floatValue != 0.0f)); break;
		case SCMD_ITOF: set(a, float(a.intValue)); break;
		case SCMD_ITOB: set(a, uintptr_t(a.int32Value != 0)); break;
		case SCMD_BTOI: set(a, uintptr_t(uint32_t(int32_t(a.boolValue)))); break;
		case SCMD_BTOF: set(a, float(a.boolValue)); break;
		case SCMD_CTOI: set(a, uintptr_t(uint32_t(a.stringValue ? atoi(a.stringValue) : 0))); break;
		case SCMD_CTOF: set(a, a.stringValue ? float(atof(a.stringValue)) : 0.0f); break;
		case SCMD_CTOB: set(a, uintptr_t(a.stringValue != nullptr)); break;

		case SCMD_JMPF:
			if (a.int8Value)
				break;
			[[fallthrough]];
		case SCMD_JMP:
			if (sx < -int64_t(pc) || sx >= int64_t(size) - pc)
				return fail(function, "instruction %u, %s, leaves the code", at, opcodeNames[op]);
			pc += sx;
			break;

		case SCMD_CALL1: case SCMD_CALL2: case SCMD_CALL3: case SCMD_CALL4: case SCMD_CALL5: {
			auto *object = call == SCMD_CALL4 || call == SCMD_CALL5 ? static_cast<ScriptObject*>(a.object) : self;
			const bool exists = object && object->m_instance;
			Function *target = nullptr;
			Prototype *prototype;
			if (call == SCMD_CALL1 || call == SCMD_CALL4) {
				target = reinterpret_cast<Function*>(operand[0]);
				prototype = target ? target->prototype : nullptr;
			} else {
				// CALL2 is for the function of a certain parent type
				prototype = reinterpret_cast<Prototype*>(operand[operands - 1]);
				auto *tables = call == SCMD_CALL2 ? reinterpret_cast<VTableArray*>(operand[0]) :
					exists ? &object->scriptType->blob->m_vtables : nullptr;
				if (prototype && tables)
					target = tables->Find(self == object ? self->GetState() : exists ? object->GetState() : 0, prototype->vtIndex);
			}
			if (!prototype)
				return fail(function, "instruction %u, %s, has no function", at, opcodeNames[op]);
			const uint32_t taken = prototype->GetNumArgs() + ((prototype->returnType.type & 15) != 0);
			if (frame.numCells < taken)
				return fail(function, "instruction %u, %s, needs %u arguments", at, opcodeNames[op], taken);
			if (!exists || !target) {
				// Without an object or function only the arguments are dropped. The result keeps its value.
				frame.numCells -= taken;
				break;
			}
			// Overrides have the same arguments, but the stack depends on it
			if (!target->prototype || target->prototype->GetNumArgs() != prototype->GetNumArgs() ||
				!(target->prototype->returnType.type & 15) != !(prototype->returnType.type & 15))
				return fail(function, "instruction %u, %s, finds a function with other arguments", at, opcodeNames[op]);
			if (!(serial || parallel ? StartChild(frame, *sequence, object, target) : Call(frame, object, target)))
				return Result::FAILED;
			break;
		}
		case SCMD_CALLU: { // method of the native value a points to
			if (operand[0] & 1) { // not an address, see convertCode in ScriptConvert.cpp
				// A byte that is 1, the DataType of the container and the method in the upper half
				const uint32_t binding = uint32_t(sizeof(uintptr_t) > 4 ? uint64_t(operand[0]) >> 1 : operand[0]);
				const uint32_t containerMethod = binding >> 16;
				if ((binding & 0xFFFF) != (DataType::DYNARRAY << 8 | 1) || containerMethod >= ScriptList::NUM_METHODS || serial || parallel)
					return fail(function, "instruction %u, %s, calls %x of an array or map, which is not supported yet", at, opcodeNames[op], binding);
				const bool returns = containerMethod == ScriptList::SIZE;
				const uint32_t taken = ScriptList::NumArgs(containerMethod) + returns;
				if (frame.numCells < taken)
					return fail(function, "instruction %u, %s, needs %u arguments", at, opcodeNames[op], taken);
				frame.numCells -= taken;
				DataValue *args = frame.stack + frame.numCells;
				auto *list = static_cast<ScriptList*>(a.object);
				if (list && !(returns && !args[0].nativeValue) && !list->Call(containerMethod, args, args[0].nativeValue))
					return fail(function, "instruction %u, %s, makes a dynamic array of more than %u elements", at, opcodeNames[op], ScriptList::maxSize);
				break;
			}
			auto *target = reinterpret_cast<Function*>(operand[0]);
			if (!target || !target->prototype || !(target->flags & Function::NATIVE))
				return fail(function, "instruction %u, %s, has no native function", at, opcodeNames[op]);
			Prototype& prototype = *target->prototype;
			const uint32_t taken = prototype.GetNumArgs() + ((prototype.returnType.type & 15) != 0);
			if (frame.numCells < taken)
				return fail(function, "instruction %u, %s, needs %u arguments", at, opcodeNames[op], taken);
			void *value = a.address;
			DataValue *args;
			void *result;
			// Without a value or a place for the result only the arguments are dropped
			if (TakeArguments(frame, prototype, args, result) && value &&
				!(serial || parallel ? StartNative(*sequence, nullptr, value, target, args) :
					CallNative(value, target, prototype.GetNumArgs(), args, result)))
				return Result::FAILED;
			break;
		}
		case SCMD_RET:
			return Result::DONE;

		case SCMD_START: { // the same state of the parent type, for example
			auto *target = reinterpret_cast<Function*>(operand[0]);
			if (target && (!target->prototype || target->prototype->GetNumArgs()))
				return fail(function, "instruction %u, %s, has a function with arguments", at, opcodeNames[op]);
			if (target && !StartChild(frame, *sequence, self, target))
				return Result::FAILED;
			if (!zx)
				return wait();
			break;
		}
		case SCMD_SLEEP: // until everything that was started has ended, but at least for a frame
			return wait();
		case SCMD_WAIT:
			sequence->time += a.floatValue;
			if (sequence->time > 0.0f)
				return wait();
			break;

		case SCMD_NEW: { // an object without an instance, 0x5DF900
			auto *type = reinterpret_cast<ScriptType*>(operand[0]);
			const GCPtr<ScriptObject> object(type ? type->CreateObject() : nullptr); // stays until it is on the stack
			if (!object)
				return fail(function, "instruction %u, %s, needs a type of which there are no objects yet", at, opcodeNames[op]);
			object->Start();
			set(a, uintptr_t(0));
			a.object = object.Get();
			break;
		}
		case SCMD_ISTYPE: { // null unless the object has this type
			auto *object = static_cast<ScriptObject*>(a.object);
			ScriptType *type = object ? object->scriptType.Get() : nullptr;
			while (type && type != reinterpret_cast<ScriptType*>(operand[0]))
				type = type->getParentType();
			if (!type)
				set(a, uintptr_t(0));
			break;
		}
		}

		if (sequence && sequence->ended) // by something it called
			return Result::DONE;
		if (serial)
			return wait();
	}
	return fail(function, "code ends without a return");
}

}
