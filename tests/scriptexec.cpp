#include "scripts.h"
#include "heap.h"
#include "cdcScript/ByteCodeEnum.h"
#include "cdcScript/GarbageCollector.h"
#include "cdcScript/NativeFunctions.h"
#include "cdcScript/NativeScriptType.h"
#include "cdcScript/NativeValues.h"
#include "cdcScript/ScriptExec.h"
#include "cdcScript/ScriptManager.h"
#include "cdcScript/ScriptObject.h"
#include "cdcScript/ScriptStorage.h"
#include "cdcSound/SoundVariables.h"
#include <cfloat>
#include <climits>
#include <cmath>
#include <initializer_list>
#include <map>

// Runs synthetic bytecode with the engine's interpreter. Offsets and sizes in the scripts are
// the serialized ones, for 4-byte pointers.
enum : uint32_t { BASE = 100, CHILD = 101, NATIVES = 110 };

// A word of code and what it refers to
struct Word {
    enum Kind { VALUE, TEXT, FUNCTION, PROTOTYPE, TYPE, VTABLES, METHOD } kind = VALUE;
    uint32_t value = 0; // or the index of a function or prototype, or a script id
    const char* text = nullptr;
    Word(uint32_t value) : value(value) {}
    Word(int value) : value(uint32_t(value)) {}
    Word(Kind kind, uint32_t value) : kind(kind), value(value) {}
    Word(const char* text) : kind(TEXT), text(text) {}
};
using Code = std::vector<Word>;
static uint32_t op(uint32_t code, uint32_t low = 0) { return code << 24 | (low & 0xFFFFFF); }
static uint32_t bits(float f) { uint32_t u; std::memcpy(&u, &f, 4); return u; }
static Code operator+(Code a, const Code& b) { a.insert(a.end(), b.begin(), b.end()); return a; }

struct Member {
    uint32_t type, offset;
    Word init = 0;
    uint32_t count = 0, element = 0;
    int native = -1; // index of the type below
    std::vector<uint32_t> record = {}; // its initial value
};
struct Fn {
    uint32_t returns = DataType::DTVOID;
    std::vector<Member> args, locals;
    Code code;
    uint32_t flags = 0, callType = 0, localSize = 64, stack = 16;
};
struct Script {
    uint32_t id = BASE, size = 64;
    std::vector<Member> members;
    std::vector<Fn> functions;
    std::vector<std::vector<int>> states; // functions of each virtual one by state, from the base if negative
    uint32_t name = 0;
    const char *package = "game", *native = "base";
    std::vector<int> stateFunctions = {}; // by state, -1 for none
};

// Native types that are loaded with every program, and where their methods are
static std::vector<Script> nativeTypes;
static std::vector<std::vector<uint32_t>> methodsOf;
static uint32_t firstNative;
static Word method(uint32_t type, uint32_t function) { return {Word::METHOD, type << 8 | function}; }
static Word typeOf(uint32_t type) { return {Word::TYPE, NATIVES + type}; }

static Part assemble(const Script& s, uint32_t baseSection, const std::vector<uint32_t>& baseFunctions,
                     const std::vector<uint32_t>& basePrototypes, std::vector<uint32_t>* functions = nullptr,
                     std::vector<uint32_t>* prototypes = nullptr) {
    Builder b(s.id, s.id - BASE);
    for (uint32_t i = 0x1C; i < 0x2C; i += 4) b.part.put(i, 0);
    b.part.put(0x1C, s.size);
    b.part.put(0x08, s.name ? s.name : s.id);
    if (s.id != CHILD) {
        b.part.local(0x0C, b.text(s.package));
        b.part.local(0x10, b.text(s.native));
    } else {
        b.part.byId(0x18, SCRIPT, BASE);
    }
    auto members = [&](const std::vector<Member>& list) {
        std::vector<std::vector<uint32_t>> words;
        for (auto& m : list) words.push_back({m.type | m.count << 8, m.offset, m.init.value});
        const auto at = b.members(words);
        for (size_t i = 0; i < list.size(); ++i) {
            const auto member = at + uint32_t(i) * 0x14;
            if (list[i].init.text) b.part.local(member + 0x10, b.text(list[i].init.text));
            if (list[i].init.kind == Word::TYPE) b.part.byId(member + 0x10, SCRIPT, list[i].init.value);
            auto type = member;
            if (list[i].element) b.part.local(member + 8, type = b.add({list[i].element, 0, 0}));
            if (list[i].native >= 0) b.part.byId(type + 8, SCRIPT, NATIVES + list[i].native);
            if (!list[i].record.empty()) {
                const auto reference = b.add({0});
                b.part.local(member + 0x10, reference);
                b.part.local(reference, b.add(list[i].record));
            }
        }
        return at;
    };
    if (!s.members.empty()) b.part.local(0x2C, members(s.members));

    std::vector<uint32_t> ownPrototypes, own;
    const auto table = s.functions.empty() ? 0 : b.functions(uint32_t(s.functions.size()));
    for (size_t i = 0; i < s.functions.size(); ++i) {
        auto& f = s.functions[i];
        const auto at = b.add({0, f.callType << 8 | uint32_t(i) << 16, 0, 0, f.returns, 0, 0});
        b.part.byId(at, SCRIPT, s.id);
        if (!f.args.empty()) b.part.local(at + 0x0C, members(f.args));
        ownPrototypes.push_back(at);
        own.push_back(table + uint32_t(i) * 0x1C);
        b.part.local(own[i], at);
        b.part.put(own[i] + 4, f.flags | f.localSize << 16);
        b.part.put(own[i] + 8, f.stack << 16);
        if (!f.locals.empty()) b.part.local(own[i] + 0x0C, members(f.locals));
    }
    for (size_t i = 0; i < s.functions.size(); ++i) {
        auto& code = s.functions[i].code;
        if (code.empty()) continue;
        std::vector<uint32_t> words;
        for (auto& w : code) words.push_back(w.value);
        const auto at = b.array(uint32_t(words.size()), words);
        b.part.local(own[i] + 0x18, at);
        for (size_t k = 0; k < code.size(); ++k) {
            const auto site = at + uint32_t(k) * 4;
            const auto v = code[k].value;
            switch (code[k].kind) {
            case Word::VALUE: break;
            case Word::TEXT: b.part.local(site, b.text(code[k].text)); break;
            case Word::FUNCTION: b.part.local(site, own[v]); break;
            case Word::PROTOTYPE: b.part.local(site, ownPrototypes[v]); break;
            case Word::TYPE: b.part.byId(site, SCRIPT, v); break;
            case Word::METHOD: b.part.cross(site, firstNative + (v >> 8), methodsOf[v >> 8][v & 0xFF]); break;
            case Word::VTABLES:
                if (s.id == BASE) b.part.local(site, 0x3C);
                else b.part.cross(site, baseSection, 0x3C);
            }
        }
    }
    if (!s.states.empty()) {
        std::vector<uint32_t> tables;
        for (auto& list : s.states) {
            std::vector<uint32_t> words(list.size() + 1);
            words[0] = uint32_t(list.size());
            const auto at = b.add(words);
            tables.push_back(at);
            for (size_t i = 0; i < list.size(); ++i) {
                const auto site = at + 4 + uint32_t(i) * 4;
                if (list[i] >= 0) b.part.local(site, own[list[i]]);
                else b.part.cross(site, baseSection, baseFunctions[-1 - list[i]]);
            }
        }
        const auto at = b.add(std::vector<uint32_t>(tables.size()));
        for (size_t i = 0; i < tables.size(); ++i) b.part.local(at + uint32_t(i) * 4, tables[i]);
        b.part.put(0x3C, uint32_t(tables.size()));
        b.part.local(0x44, at);
    }
    if (!s.stateFunctions.empty()) {
        const auto at = b.add(std::vector<uint32_t>(s.stateFunctions.size()));
        for (size_t i = 0; i < s.stateFunctions.size(); ++i)
            if (s.stateFunctions[i] >= 0) b.part.local(at + uint32_t(i) * 4, own[s.stateFunctions[i]]);
        b.part.put(0x3C, uint32_t(s.states.size()) | uint32_t(s.stateFunctions.size()) << 16);
        b.part.local(0x40, at);
    }
    (void)basePrototypes;
    if (functions) *functions = own;
    if (prototypes) *prototypes = ownPrototypes;
    return b.part;
}

// Native functions of the base, by index
static int nativeCalls;
static void nativeAdd(void* self, int32_t count, DataValue* args, void* result) {
    CHECK(self && count == 2);
    ++nativeCalls;
    *static_cast<int32_t*>(result) = args[0].intValue + args[1].intValue;
}
static void nativeCollect(void*, int32_t, DataValue*, void*) { GarbageCollector::s_instance->Collect(); }
static void nativeAgain(void* self, int32_t, DataValue*, void*) { // calls virtual function 0
    auto* object = static_cast<ScriptObject*>(self);
    CHECK(!object->CallFunction(object->GetFunction(0, 0), 0, nullptr, nullptr));
}

static void nativeStop(void* self, int32_t, DataValue*, void*) { static_cast<ScriptObject*>(self)->Stop(); }

struct Processed final : ScriptObject { // like units and instances
    using ScriptObject::ScriptObject;
    void OnSequences() override { ScriptManager::s_instance->AddActiveObject(this); }
};
// Waits until the test says so
struct NativeWait final : NativeSequence {
    static int live;
    static bool done;
    static float time;
    NativeWait() { ++live; }
    ~NativeWait() override { --live; }
    void Process(float seconds) override { time += seconds; }
    bool IsActive() override { return !done; }
};
int NativeWait::live;
bool NativeWait::done;
float NativeWait::time;
static void nativeWait(void* self, int32_t, DataValue*, void* result) {
    CHECK(self);
    static_cast<std::unique_ptr<NativeSequence>*>(result)->reset(new NativeWait);
}
static void nativeNoWait(void*, int32_t, DataValue*, void* result) { CHECK(!*static_cast<std::unique_ptr<NativeSequence>*>(result)); }
static void nativeStopAndWait(void* self, int32_t count, DataValue* args, void* result) {
    static_cast<ScriptObject*>(self)->Stop();
    nativeWait(self, count, args, result);
}

static std::map<uint32_t, CallbackCallFunction*> natives;
struct BaseType final : NativeScriptType {
    BaseType() : NativeScriptType("game", "base") {}
    bool InitType(ScriptType* type) override {
        NativeScriptType::InitType(type);
        for (auto& n : natives) InitFunction(int32_t(n.first), n.second);
        return true;
    }
    ScriptObject* CreateObject(ScriptType* type) override { return new Processed(type); }
};

struct Program {
    Handlers handlers;
    SectionRecord record;
    ScriptType *base, *child;
    explicit Program(const Script& baseScript, const Script* childScript = nullptr) {
        std::vector<uint32_t> functions, prototypes;
        std::vector<Part> last;
        firstNative = childScript ? 2 : 1;
        methodsOf.assign(nativeTypes.size(), {});
        for (size_t i = 0; i < nativeTypes.size(); ++i) {
            nativeTypes[i].id = NATIVES + uint32_t(i);
            last.push_back(assemble(nativeTypes[i], 0, {}, {}, &methodsOf[i]));
        }
        std::vector<Part> parts{assemble(baseScript, 0, {}, {}, &functions, &prototypes)};
        if (childScript) parts.push_back(assemble(*childScript, 0, functions, prototypes));
        parts.insert(parts.end(), last.begin(), last.end());
        CHECK(handlers.load(record, parts));
        base = handlers.scripts.FindScript(BASE);
        child = handlers.scripts.FindScript(CHILD);
    }
    Function* function(uint32_t i, ScriptType* type = nullptr) { return &(type ? type : base)->blob->m_functions[i]; }
    ~Program() {
        GarbageCollector::s_instance->Collect(); // before the types go
        CHECK(!GarbageCollector::s_instance->NumObjects());
    }
};
struct Root : GCPtr<ScriptObject> {
    using GCPtr::GCPtr;
    ScriptObject* operator->() const { return Get(); }
};

static const Code ret{op(SCMD_RET)};
static Code push(int32_t v) { return {op(SCMD_PUSHI, uint32_t(v))}; }
static Code pushWord(uint32_t v) { return {op(SCMD_PUSH), v}; }
static Code pushFloat(float v) { return pushWord(bits(v)); }
static Code pushText(const char* v) { return {op(SCMD_PUSHC), v}; }
static Code returning(const Code& value) { return Code{op(SCMD_PUSHL32, 0)} + value + Code{op(SCMD_MOVE32)} + ret; }

// Value of an expression as the 32 bits a script would store
static uint32_t eval(const Code& value) {
    Program p({BASE, 4, {}, {{DataType::INT, {}, {}, returning(value)}}});
    Root object(p.base->CreateObject());
    uint32_t result[2] = {0xDEADBEEF, 0xCAFECAFE};
    CHECK(object->CallFunction(p.function(0), 0, nullptr, result));
    CHECK(result[1] == 0xCAFECAFE); // native results are 4 bytes on every platform
    return result[0];
}
static int32_t ints(int32_t a, uint32_t code, int32_t b) { return int32_t(eval(pushWord(uint32_t(a)) + pushWord(uint32_t(b)) + Code{op(code)})); }
static float floats(float a, uint32_t code, float b) {
    const uint32_t r = eval(pushFloat(a) + pushFloat(b) + Code{op(code)});
    float f; std::memcpy(&f, &r, 4); return f;
}
static bool compare(float a, uint32_t code, float b) { return eval(pushFloat(a) + pushFloat(b) + Code{op(code)}) == 1; }
static uint32_t convert(uint32_t v, uint32_t code) { return eval(pushWord(v) + Code{op(code)}); }

static void arithmetic() {
    CHECK(int32_t(eval(push(-3))) == -3 && eval(push(0x7FFFFF)) == 0x7FFFFF && eval({op(SCMD_PUSHI8, 0x1FE)}) == 0xFE);
    CHECK(ints(7, SCMD_ADDI, -9) == -2 && ints(7, SCMD_SUBI, 9) == -2 && ints(-7, SCMD_MULI, 9) == -63);
    CHECK(ints(INT_MAX, SCMD_ADDI, 1) == INT_MIN && ints(INT_MIN, SCMD_SUBI, 1) == INT_MAX);
    CHECK(ints(-7, SCMD_DIVI, 2) == -3 && ints(-7, SCMD_MODI, 2) == -1);
    CHECK(ints(5, SCMD_DIVI, 0) == INT_MAX && ints(-5, SCMD_DIVI, 0) == INT_MIN && ints(0, SCMD_DIVI, 0) == 0);
    CHECK(ints(5, SCMD_MODI, 0) == 0 && ints(INT_MIN, SCMD_DIVI, -1) == INT_MIN && ints(INT_MIN, SCMD_MODI, -1) == 0);
    CHECK(int32_t(convert(5, SCMD_NEGI)) == -5 && convert(0x80000000, SCMD_NEGI) == 0x80000000);
    CHECK(ints(-1, SCMD_LTI, 0) == 1 && ints(0, SCMD_LTI, 0) == 0 && ints(0, SCMD_LTEQI, 0) == 1 && ints(1, SCMD_LTEQI, 0) == 0);
    CHECK(eval(push(-1) + pushWord(0xFFFFFFFF) + Code{op(SCMD_EQI)}) == 1 && ints(0x101, SCMD_EQI, 1) == 0 && ints(0x101, SCMD_EQI8, 1) == 1);

    CHECK(floats(1.5f, SCMD_ADDF, 2) == 3.5f && floats(1.5f, SCMD_SUBF, 2) == -0.5f && floats(1.5f, SCMD_MULF, 2) == 3);
    CHECK(floats(3, SCMD_DIVF, 2) == 1.5f && floats(1, SCMD_DIVF, 0) == -FLT_MAX && floats(-1, SCMD_DIVF, 0) == FLT_MAX);
    CHECK(floats(0, SCMD_DIVF, 0) == 0 && convert(bits(2.0f), SCMD_NEGF) == bits(-2.0f));
    CHECK(compare(1, SCMD_LTF, 2) && !compare(2, SCMD_LTF, 2) && compare(2, SCMD_LTEQF, 2) && compare(2, SCMD_EQF, 2));
    CHECK(!compare(NAN, SCMD_LTF, 1) && !compare(NAN, SCMD_LTEQF, 1) && !compare(NAN, SCMD_EQF, NAN));

    CHECK(convert(0, SCMD_NOTB) == 1 && convert(2, SCMD_NOTB) == 0 && ints(2, SCMD_ANDB, 1) == 1 && ints(2, SCMD_ANDB, 0) == 0);
    CHECK(ints(0, SCMD_ORB, 2) == 1 && ints(0, SCMD_ORB, 0) == 0 && ints(2, SCMD_XORB, 1) == 0 && ints(2, SCMD_XORB, 0) == 1);
    CHECK(ints(12, SCMD_AND, 10) == 8 && ints(12, SCMD_OR, 10) == 14 && ints(12, SCMD_XOR, 10) == 6 && convert(0, SCMD_INV) == 0xFFFFFFFF);
    CHECK(ints(3, SCMD_SHL, 4) == 48 && ints(-16, SCMD_SHR, 2) == -4 && ints(1, SCMD_SHL, 33) == 2);

    CHECK(int32_t(convert(bits(-2.9f), SCMD_FTOI)) == -2 && int32_t(convert(bits(3e9f), SCMD_FTOI)) == INT_MIN && int32_t(convert(bits(NAN), SCMD_FTOI)) == INT_MIN);
    CHECK(convert(bits(-0.0f), SCMD_FTOB) == 0 && convert(bits(0.1f), SCMD_FTOB) == 1 && convert(uint32_t(-7), SCMD_ITOF) == bits(-7.0f));
    CHECK(convert(0x100, SCMD_ITOB) == 1 && convert(0, SCMD_ITOB) == 0 && convert(1, SCMD_BTOI) == 1 && convert(1, SCMD_BTOF) == bits(1.0f));
    auto text = [](const char* t, uint32_t code) { return eval(pushText(t) + Code{op(code)}); };
    CHECK(int32_t(text("-42x", SCMD_CTOI)) == -42 && text("2.5", SCMD_CTOF) == bits(2.5f) && text("", SCMD_CTOB) == 1);
    CHECK(convert(0, SCMD_CTOI) == 0 && convert(0, SCMD_CTOF) == 0 && convert(0, SCMD_CTOB) == 0);
    CHECK(eval(pushText("abc") + pushText("abc") + Code{op(SCMD_EQC)}) == 1 && eval(pushText("abc") + pushText("abd") + Code{op(SCMD_EQC)}) == 0);
    CHECK(eval(pushText("abc") + push(0) + Code{op(SCMD_EQC)}) == 0);
    CHECK(eval(push(1) + push(2) + Code{op(SCMD_POP), op(SCMD_NOP)}) == 1);
}

static void jumps() {
    // sum = 0; for (i = n; !(i == 0); i--) sum += i; return sum
    const Code loop = Code{op(SCMD_PUSHL32, 8)} + push(0) + Code{op(SCMD_EQI), op(SCMD_NOTB), op(SCMD_JMPF, 11),   // 0
        op(SCMD_PUSHLA, 12), op(SCMD_PUSHL32, 12), op(SCMD_PUSHL32, 8), op(SCMD_ADDI), op(SCMD_MOVE32),             // 5
        op(SCMD_PUSHLA, 8), op(SCMD_PUSHL32, 8)} + push(1) + Code{op(SCMD_SUBI), op(SCMD_MOVE32),                    // 10
        op(SCMD_JMP, uint32_t(-16))} + returning({op(SCMD_PUSHL32, 12)});                                             // 15
    Program p({BASE, 4, {}, {{DataType::INT, {{DataType::INT, 8}}, {{DataType::INT, 12, 5}}, loop},
                             {0, {}, {}, {op(SCMD_JMP, uint32_t(-1))}}}});
    Root object(p.base->CreateObject());
    DataValue arg[1]{};
    arg[0].intValue = 100;
    int32_t result = 0;
    CHECK(object->CallFunction(p.function(0), 1, arg, &result) && result == 5055 && arg[0].intValue == 100);
    CHECK(object->CallFunction(p.function(0), 1, arg, &result) && result == 5055); // locals start again
    CHECK(object->CallFunction(p.function(0), 1, arg, nullptr)); // nobody wants the result
    CHECK(!object->CallFunction(p.function(0), 0, nullptr, &result)); // argument missing
    CHECK(!object->CallFunction(p.function(1), 0, nullptr, nullptr)); // endless
    CHECK(object->CallFunction(p.function(0), 1, arg, &result)); // the limit is for each call
}

static void members() {
    // The child replaces the integer of the base and adds an object and arrays
    const Script base{BASE, 64, {{DataType::INT, 4, uint32_t(-5)}, {DataType::BOOL, 8, 1}, {DataType::STRING, 12, "hello"},
        {DataType::FLOAT, 16, bits(1.5f)}, {DataType::NTENUM, 20, 3}}, {
        /* 0 */ {DataType::INT, {}, {}, returning({op(SCMD_PUSHS32, 4)})},
        /* 1 */ {DataType::BOOL, {}, {}, {op(SCMD_PUSHL32, 0), op(SCMD_PUSHS8, 8), op(SCMD_MOVE8), op(SCMD_RET)}},
        /* 2 */ {DataType::STRING, {}, {}, {op(SCMD_PUSHL32, 0), op(SCMD_PUSHS32, 12), op(SCMD_MOVEC), op(SCMD_RET)}},
        /* 3 */ {0, {{DataType::STRING, 4}}, {{DataType::STRING, 8, "local"}}, // member = local; local = argument; member = local; member = member
            {op(SCMD_PUSHSA, 12), op(SCMD_PUSHL32, 8), op(SCMD_MOVEC), op(SCMD_PUSHLA, 8), op(SCMD_PUSHL32, 4), op(SCMD_MOVEC),
             op(SCMD_PUSHSA, 12), op(SCMD_PUSHL32, 8), op(SCMD_MOVEC), op(SCMD_PUSHSA, 12), op(SCMD_PUSHS32, 12), op(SCMD_MOVEC), op(SCMD_RET)}},
        /* 4 */ {DataType::INT, {}, {}, returning({op(SCMD_PUSHS32, 16), op(SCMD_FTOI), op(SCMD_PUSHS32, 20), op(SCMD_ADDI)})},
    }};
    const Script child{CHILD, 96, {{DataType::INT, 4, 70000}, {DataType::SCRIPT, 64}, {DataType::ARRAY, 68, 0, 3, DataType::INT},
        {DataType::ARRAY, 80, 0, 4, DataType::BOOL}, {DataType::ARRAY, 84, 0, 2, DataType::STRING}, {DataType::NATIVE, 92}}, {
        /* 0 */ {0, {{DataType::SCRIPT, 4}}, {}, {op(SCMD_PUSHSA, 64), op(SCMD_PUSHLR, 4), op(SCMD_MOVER), op(SCMD_RET)}},
        /* 1 */ {0, {{DataType::INT, 4}, {DataType::INT, 8}}, {}, // ints[a] = b, unless out of bounds
            {op(SCMD_PUSHSA, 68), op(SCMD_PUSHL32, 4), op(SCMD_BOUNDS, 3), op(SCMD_DREFA, 4), op(SCMD_PUSHL32, 8), op(SCMD_MOVE32), op(SCMD_RET)}},
        /* 2 */ {DataType::INT, {{DataType::INT, 4}}, {},
            returning({op(SCMD_PUSHSA, 68), op(SCMD_PUSHL32, 4), op(SCMD_BOUNDS, 3), op(SCMD_DREF32)})},
        /* 3 */ {DataType::INT, {}, {}, // bools[2] = 1; return bools[1] | bools[2] << 1
            Code{op(SCMD_PUSHSA, 80), op(SCMD_PUSHI, 2), op(SCMD_DREFA, 1), op(SCMD_PUSHI8, 1), op(SCMD_MOVE8)} +
            returning({op(SCMD_PUSHSA, 80), op(SCMD_PUSHI, 1), op(SCMD_DREF8), op(SCMD_PUSHSA, 80), op(SCMD_PUSHI, 2), op(SCMD_DREF8),
                       op(SCMD_PUSHI, 1), op(SCMD_SHL), op(SCMD_OR)})},
        /* 4 */ {0, {}, {}, {op(SCMD_PUSHSA, 84), op(SCMD_PUSHI, 1), op(SCMD_DREFA, 4), op(SCMD_PUSHC), "element", op(SCMD_MOVEC), op(SCMD_RET)}},
        /* 5 */ {DataType::INT, {{DataType::SCRIPT, 4}}, {}, // members of another object
            returning({op(SCMD_PUSHLR, 4), op(SCMD_PUSHM32, 4), op(SCMD_PUSHLR, 4), op(SCMD_PUSHMA, 4), op(SCMD_PUSHT32, 0), op(SCMD_ADDI),
                       op(SCMD_PUSHLR, 4), op(SCMD_PUSHMA, 0), op(SCMD_PUSHTA, 4), op(SCMD_PUSHT16, 0), op(SCMD_ADDI)})},
        /* 6 */ {DataType::INT, {{DataType::SCRIPT, 4}}, {}, returning({op(SCMD_PUSHLR, 4), op(SCMD_PUSHS), op(SCMD_EQI)})},
        /* 7 */ {DataType::INT, {{DataType::SCRIPT, 4}}, {},
            returning({op(SCMD_PUSHLR, 4), op(SCMD_ISTYPE), Word(Word::TYPE, CHILD), op(SCMD_PUSHI, 0), op(SCMD_EQI), op(SCMD_NOTB)})},
        /* 8 */ {DataType::INT, {{DataType::SCRIPT, 4}}, {},
            returning({op(SCMD_PUSHLR, 4), op(SCMD_ISTYPE), Word(Word::TYPE, BASE), op(SCMD_PUSHI, 0), op(SCMD_EQI), op(SCMD_NOTB)})},
        /* 9 */ {DataType::SCRIPT, {}, {}, {op(SCMD_PUSHL32, 0), op(SCMD_PUSHSR, 64), op(SCMD_MOVER), op(SCMD_RET)}},
        /* 10 */ {DataType::INT, {{DataType::INT, 4}, {DataType::INT, 8}}, {}, // copies two locals
            Code{op(SCMD_PUSHLA, 12), op(SCMD_PUSHLA, 4), op(SCMD_MOVEN, 8)} + returning({op(SCMD_PUSHL32, 12), op(SCMD_PUSHL32, 16), op(SCMD_SUBI)})},
        /* 11 */ {DataType::SCRIPT, {}, {}, {op(SCMD_PUSHL32, 0), op(SCMD_NEW), Word(Word::TYPE, CHILD), op(SCMD_MOVER), op(SCMD_RET)}},
        /* 12 */ {DataType::SCRIPT, {}, {}, {op(SCMD_PUSHL32, 0), op(SCMD_NEW), 0u, op(SCMD_MOVER), op(SCMD_RET)}}, // without a type
    }};
    Program p(base, &child);
    Root a(p.base->CreateObject()), c(p.child->CreateObject());
    auto number = [&](ScriptObject* object, Function* f, std::vector<DataValue> args = {}) {
        int32_t result = 0x7F000000;
        CHECK(object->CallFunction(f, int32_t(args.size()), args.data(), &result));
        return result;
    };
    auto value = [](int32_t v) { DataValue d{}; d.intValue = v; return d; };
    auto ref = [](GCObject* v) { DataValue d{}; d.object = v; return d; };

    CHECK(number(a, p.function(0)) == -5 && number(c, p.function(0)) == 70000 && number(a, p.function(4)) == 4);
    uint8_t flag[2] = {9, 9};
    CHECK(c->CallFunction(p.function(1), 0, nullptr, flag) && flag[0] == 1 && flag[1] == 9);
    char* text = nullptr;
    CHECK(a->CallFunction(p.function(2), 0, nullptr, &text) && !std::strcmp(text, "hello"));
    DataValue argument{};
    char bytes[] = "argument";
    argument.stringValue = bytes;
    CHECK(a->CallFunction(p.function(3), 1, &argument, nullptr));
    bytes[0] = 'X'; // the script has its own copy
    CHECK(a->CallFunction(p.function(2), 0, nullptr, &text) && !std::strcmp(text, "argument"));
    CHECK(c->CallFunction(p.function(2), 0, nullptr, &text) && !std::strcmp(text, "hello"));
    argument.stringValue = nullptr;
    CHECK(a->CallFunction(p.function(3), 1, &argument, nullptr) && a->CallFunction(p.function(2), 0, nullptr, &text) && !text);

    auto f = [&](uint32_t i) { return p.function(i, p.child); };
    for (int32_t i : {0, 1, 2, 3, -1}) {
        DataValue args[2] = {value(i), value(i - 10)};
        CHECK(c->CallFunction(f(1), 2, args, nullptr));
    }
    CHECK(number(c, f(2), {value(0)}) == -10 && number(c, f(2), {value(1)}) == -9 && number(c, f(2), {value(2)}) == -8);
    CHECK(number(c, f(2), {value(3)}) == 0 && number(c, f(2), {value(-1)}) == 0 && number(c, f(3)) == 2);
    CHECK(c->CallFunction(f(4), 0, nullptr, nullptr) && c->CallFunction(f(4), 0, nullptr, nullptr));
    CHECK(number(c, f(10), {value(9), value(4)}) == 5);
    CHECK(number(c, f(5), {ref(a)}) == -5 - 5 + 0xFFFB && number(c, f(5), {ref(nullptr)}) == 0);
    CHECK(number(c, f(6), {ref(c)}) == 1 && number(c, f(6), {ref(a)}) == 0);
    CHECK(number(c, f(7), {ref(c)}) == 1 && number(c, f(7), {ref(a)}) == 0 && number(c, f(7), {ref(nullptr)}) == 0);
    {   // new objects, which only their receiver keeps
        const int32_t before = GarbageCollector::s_instance->NumObjects();
        GCObject* made = nullptr;
        CHECK(c->CallFunction(f(11), 0, nullptr, &made) && made);
        {
            Root object(static_cast<ScriptObject*>(made));
            CHECK(object.Get() != c.Get() && object->GetType() == p.child && number(object, p.function(0)) == 70000);
            GarbageCollector::s_instance->Collect();
            CHECK(GarbageCollector::s_instance->NumObjects() == before + 1);
        }
        GarbageCollector::s_instance->Collect();
        CHECK(GarbageCollector::s_instance->NumObjects() == before);
        made = nullptr;
        CHECK(!c->CallFunction(f(12), 0, nullptr, &made) && !made);
    }
    CHECK(number(c, f(8), {ref(c)}) == 1 && number(c, f(8), {ref(a)}) == 1);

    // Members keep other objects alive
    auto objects = [] { GarbageCollector::s_instance->Collect(); return GarbageCollector::s_instance->NumObjects(); };
    DataValue other = ref(p.base->CreateObject());
    CHECK(c->CallFunction(f(0), 1, &other, nullptr) && objects() == 3);
    GCObject* found = nullptr;
    CHECK(c->CallFunction(f(9), 0, nullptr, &found) && found == other.object);
    other = ref(nullptr);
    CHECK(c->CallFunction(f(0), 1, &other, nullptr) && objects() == 2);
}

static void calls() {
    nativeCalls = 0;
    natives = {{1, nativeAdd}, {5, nativeCollect}, {7, nativeAgain}};
    const std::vector<Member> two{{DataType::INT, 4}, {DataType::INT, 8}}, one{{DataType::SCRIPT, 4}};
    const Word self(Word::FUNCTION, 2);
    // calls one with a local for the result, then returns it plus what is left on the stack
    auto through = [](const Code& before, const Code& call) {
        return returning(push(1000) + Code{op(SCMD_PUSHLA, 32)} + before + call + Code{op(SCMD_PUSHL32, 32), op(SCMD_ADDI)});
    };
    const std::vector<Member> local{{DataType::INT, 32, 7}};
    const Script base{BASE, 8, {}, {
        /* 0 virtual */ {DataType::INT, {}, {}, returning(push(10))},
        /* 1 */ {DataType::INT, two, {}, {}, Function::NATIVE},
        /* 2 fib */ {DataType::INT, {{DataType::INT, 4}}, {{DataType::INT, 8}, {DataType::INT, 12}},
            Code{op(SCMD_PUSHL32, 4), op(SCMD_PUSHI, 2), op(SCMD_LTI), op(SCMD_JMPF, 4)} + returning({op(SCMD_PUSHL32, 4)}) + Code{
                op(SCMD_PUSHLA, 8), op(SCMD_PUSHL32, 4), op(SCMD_PUSHI, 1), op(SCMD_SUBI), op(SCMD_CALL1), self,
                op(SCMD_PUSHLA, 12), op(SCMD_PUSHL32, 4), op(SCMD_PUSHI, 2), op(SCMD_SUBI), op(SCMD_CALL1), self} +
            returning({op(SCMD_PUSHL32, 8), op(SCMD_PUSHL32, 12), op(SCMD_ADDI)})},
        /* 3 native */ {DataType::INT, {}, local, through(push(5) + push(-2), {op(SCMD_CALL1), Word(Word::FUNCTION, 1)})},
        /* 4 other state */ {DataType::INT, {}, {}, returning(push(20))},
        /* 5 */ {0, {}, {}, {}, Function::NATIVE},
        /* 6 garbage collection during a call */ {DataType::SCRIPT, one, {{DataType::SCRIPT, 8}},
            {op(SCMD_PUSHLA, 8), op(SCMD_PUSHLR, 4), op(SCMD_MOVER), op(SCMD_PUSHLA, 4), op(SCMD_PUSHI, 0), op(SCMD_MOVER),
             op(SCMD_CALL1), Word(Word::FUNCTION, 5), op(SCMD_PUSHL32, 0), op(SCMD_PUSHLR, 8), op(SCMD_MOVER), op(SCMD_RET)}},
        /* 7 */ {0, {}, {}, {}, Function::NATIVE},
        /* 8 */ {DataType::INT, {}, {{DataType::INT, 32, 7}}, // no address for the result
            returning(Code{op(SCMD_PUSHI, 0), op(SCMD_CALL1), Word(Word::FUNCTION, 0), op(SCMD_PUSHL32, 32)})},
    }, {{0, 4}}};
    const Script child{CHILD, 8, {}, {
        /* 0 virtual */ {DataType::INT, {}, {}, returning(push(30))},
        /* 1 */ {DataType::INT, {}, local, through({}, {op(SCMD_CALL3), Word(Word::PROTOTYPE, 0)})},
        /* 2 */ {DataType::INT, {}, local, through({}, {op(SCMD_CALL2), Word(Word::VTABLES, 0), Word(Word::PROTOTYPE, 0)})},
        /* 3 */ {DataType::INT, one, local, through({op(SCMD_PUSHLR, 4)}, {op(SCMD_CALL4), Word(Word::FUNCTION, 0)})},
        /* 4 */ {DataType::INT, one, local, through({op(SCMD_PUSHLR, 4)}, {op(SCMD_CALL5), Word(Word::PROTOTYPE, 0)})},
        /* 5 not in the tables */ {DataType::INT, {}, local, through({}, {op(SCMD_CALL3), Word(Word::PROTOTYPE, 5)})},
    }, {{0, -1 - 4}}};
    Program p(base, &child);
    Root a(p.base->CreateObject()), c(p.child->CreateObject());
    auto number = [](ScriptObject* object, Function* f, GCObject* other = nullptr, int32_t n = 0) {
        DataValue arg{};
        arg.object = other;
        if (n) arg.intValue = n;
        int32_t result = 0x7F000000;
        CHECK(object->CallFunction(f, 1, &arg, &result));
        return result;
    };
    auto f = [&](uint32_t i) { return p.function(i, p.child); };

    CHECK(number(a, p.function(3)) == 1003 && nativeCalls == 1);
    CHECK(number(a, p.function(2), nullptr, 15) == 610 && number(a, p.function(8)) == 7);
    CHECK(number(c, f(1)) == 1030 && number(c, f(2)) == 1010);
    CHECK(number(a, f(1)) == 1010); // virtual, although the code belongs to the child
    CHECK(number(c, f(3), a) == 1030 && number(c, f(4), a) == 1010 && number(c, f(4), c) == 1030);
    CHECK(number(c, f(3)) == 1007 && number(c, f(4)) == 1007 && number(c, f(5)) == 1007); // the result keeps its value

    // Tables have a function for each state, the first one is for all others
    CHECK(p.child->GetVFunction(1, 0) == p.function(4) && p.child->GetVFunction(9, 0) == f(0));
    CHECK(!p.child->GetVFunction(0, 1) && !p.child->GetVFunction(0, -1));

    // An object that only a local of a running script refers to
    {
        DataValue other{};
        other.object = p.base->CreateObject();
        GCObject* found = nullptr;
        CHECK(a->CallFunction(p.function(6), 1, &other, &found) && found == other.object);
        CHECK(GarbageCollector::s_instance->NumObjects() == 3);
    }
    CHECK(!a->CallFunction(nullptr, 0, nullptr, nullptr));
}

// Types with values
enum : uint32_t { REFERENCE, GOAL, EVENT, WAYPOINT, SYMBOL, OBJECTIVE, COMMAND, VECTOR, TRACKED, MISSING };
static Fn nativeMethod(uint32_t returns, int argument = -1) {
    Fn f;
    f.returns = returns;
    f.flags = Function::NATIVE;
    if (argument >= 0) f.args = {{DataType::NATIVE, 4, 0, 0, 0, argument}};
    return f;
}
static std::vector<Script> valueTypes() {
    auto type = [](const char* package, const char* name, std::vector<Fn> functions) {
        Script s;
        s.package = package;
        s.native = name;
        s.functions = std::move(functions);
        return s;
    };
    const char *core = "game/script/core/core", *game = "game/script/game/game";
    const uint32_t b = DataType::BOOL, i = DataType::INT;
    const auto unused = nativeMethod(0);
    return {
        type(game, "instanceref", {nativeMethod(b, REFERENCE), unused, unused, unused, unused, unused, unused, nativeMethod(DataType::SCRIPT)}),
        type(game, "goal", {nativeMethod(b), nativeMethod(b, GOAL), nativeMethod(i)}),
        type(game, "uberobjectevent", {nativeMethod(b, EVENT), nativeMethod(i)}),
        type(game, "waypointnode", {nativeMethod(b, WAYPOINT), nativeMethod(i), nativeMethod(i), nativeMethod(i)}),
        type(core, "symbol", {nativeMethod(b, SYMBOL)}),
        type(game, "objective", {}), type(game, "uberobjectcommand", {}), type(core, "vector", {}),
        type("test", "tracked", {}), type("test", "missing", {}),
    };
}

struct Tracked final : NativeScriptType {
    int live = 0, copied = 0, attached = 0;
    ScriptObject* owner = nullptr;
    Tracked() : NativeScriptType("test", "tracked") { size = 4; }
    void InitValue(void* value, const void* record) override { CHECK(!record && !*static_cast<uint32_t*>(value)); *static_cast<uint32_t*>(value) = 1; ++live; }
    void DestroyValue(void* value) override { CHECK(*static_cast<uint32_t*>(value)); --live; }
    void CopyValue(void* value, const void* from) override { CHECK(*static_cast<uint32_t*>(value) && *static_cast<const uint32_t*>(from)); ++copied; }
    void AttachValue(void* value, ScriptObject* object) override { CHECK(*static_cast<uint32_t*>(value)); owner = object; ++attached; }
};
static Tracked tracked;

static uint8_t* seen; // members of the object that called
static void nativeInspect(void*, int32_t, DataValue* args, void*) { seen = args[0].address; }
static uint32_t wordAt(uint32_t offset) { uint32_t v; std::memcpy(&v, seen + offset * slotScale, 4); return v; }

static std::map<uint32_t, GCObject*> objectsByID;
static void referenceGet(void* value, int32_t count, DataValue*, void* result) {
    CHECK(!count);
    GCAssign(*static_cast<GCObject**>(result), objectsByID[*static_cast<uint32_t*>(value)]);
}

static void values() {
    nativeTypes = valueTypes();
    natives = {{0, nativeInspect}};
    auto native = [](uint32_t offset, uint32_t type, std::vector<uint32_t> record = {}) {
        return Member{DataType::NATIVE, offset, 0, 0, 0, int(type), std::move(record)};
    };
    auto goals = [](uint32_t offset) { return Member{DataType::ARRAY, offset, 0, 2, DataType::NATIVE, int(GOAL)}; };
    const Word self(Word::FUNCTION, 0);
    const uint32_t B = DataType::BOOL, I = DataType::INT;
    auto one = [&](uint32_t type) { return std::vector<Member>{native(4, type)}; };
    // address of the result, arguments, address of the value
    auto call = [](const Code& before, uint32_t type, uint32_t index) { return before + Code{op(SCMD_CALLU), method(type, index)}; };
    Script base{BASE, 104, {native(4, REFERENCE, {77}), native(12, GOAL), native(16, GOAL, {5}), native(20, EVENT, {0xAAAA0002, 9}),
        native(36, WAYPOINT, {0x00040003, 8}), native(52, SYMBOL, {0xAAAABEEF}), {DataType::INT, 54 + 2, 1234}, goals(60),
        native(68, OBJECTIVE, {6}), native(76, COMMAND, {0x33, 44}), native(84, VECTOR, {bits(1.5f), bits(-2.0f), bits(3.0f)}), native(100, TRACKED)}, {
        /* 0 */ {0, {{DataType::INT, 4}}, {}, {}, Function::NATIVE},
        /* 1 */ {0, {}, {}, {op(SCMD_PUSHSA, 0), op(SCMD_CALL1), self, op(SCMD_RET)}},
        /* 2 */ {DataType::SCRIPT, {}, {}, call({op(SCMD_PUSHL32, 0), op(SCMD_PUSHSA, 4)}, REFERENCE, 7) + ret},
        /* 3 */ {B, one(GOAL), {}, call({op(SCMD_PUSHL32, 0), op(SCMD_PUSHLA, 4), op(SCMD_PUSHSA, 16)}, GOAL, 1) + ret},
        /* 4 */ {B, one(GOAL), {}, call({op(SCMD_PUSHL32, 0), op(SCMD_PUSHLA, 4)}, GOAL, 0) + ret},
        /* 5 */ {0, one(GOAL), {}, {op(SCMD_PUSHSA, 12), op(SCMD_PUSHLA, 4), op(SCMD_MOVEU), typeOf(GOAL), op(SCMD_RET)}},
        /* 6 */ {0, {}, {}, {op(SCMD_PUSHSA, 60), op(SCMD_PUSHSA, 12), op(SCMD_MOVEAU, 2), typeOf(GOAL), op(SCMD_RET)}},
        /* 7 null value, result, target, source and argument */ {I, {}, {{DataType::INT, 32, 7}, native(36, GOAL, {1})},
            Code{op(SCMD_PUSHI, 1000)} + call({op(SCMD_PUSHLA, 32), op(SCMD_PUSHI, 0)}, GOAL, 0) +
            call({op(SCMD_PUSHI, 0), op(SCMD_PUSHSA, 16)}, GOAL, 0) +
            Code{op(SCMD_PUSHI, 0), op(SCMD_PUSHSA, 16), op(SCMD_MOVEU), typeOf(GOAL), op(SCMD_PUSHSA, 16), op(SCMD_PUSHI, 0), op(SCMD_MOVEU), typeOf(GOAL)} +
            call({op(SCMD_PUSHLA, 32), op(SCMD_PUSHI, 0), op(SCMD_PUSHSA, 16)}, GOAL, 1) +
            Code{op(SCMD_POP)} + returning({op(SCMD_PUSHL32, 32)})},
        /* 8 */ {I, {}, {{DataType::INT, 32}, {DataType::INT, 36}, {DataType::INT, 40}},
            call({op(SCMD_PUSHLA, 32), op(SCMD_PUSHSA, 36)}, WAYPOINT, 1) + call({op(SCMD_PUSHLA, 36), op(SCMD_PUSHSA, 36)}, WAYPOINT, 2) +
            call({op(SCMD_PUSHLA, 40), op(SCMD_PUSHSA, 36)}, WAYPOINT, 3) +
            returning({op(SCMD_PUSHL32, 32), op(SCMD_PUSHI, 100), op(SCMD_MULI), op(SCMD_PUSHL32, 36), op(SCMD_PUSHI, 10), op(SCMD_MULI),
                       op(SCMD_ADDI), op(SCMD_PUSHL32, 40), op(SCMD_ADDI)})},
        /* 9 */ {B, one(EVENT), {}, call({op(SCMD_PUSHL32, 0), op(SCMD_PUSHLA, 4), op(SCMD_PUSHSA, 20)}, EVENT, 0) + ret},
        /* 10 */ {DataType::NATIVE, {}, {}, {op(SCMD_PUSHL32, 0), op(SCMD_PUSHSA, 16), op(SCMD_MOVEU), typeOf(GOAL), op(SCMD_RET)}},
        /* 11 */ {0, {}, {native(32, OBJECTIVE, {9})}, {op(SCMD_PUSHSA, 68), op(SCMD_PUSHLA, 32), op(SCMD_MOVEU), typeOf(OBJECTIVE), op(SCMD_RET)}},
        /* 12 local with a record */ {B, {}, {native(8, EVENT, {2, 9})}, call({op(SCMD_PUSHL32, 0), op(SCMD_PUSHLA, 8), op(SCMD_PUSHSA, 20)}, EVENT, 0) + ret},
        /* 13 */ {B, one(SYMBOL), {}, call({op(SCMD_PUSHL32, 0), op(SCMD_PUSHLA, 4), op(SCMD_PUSHSA, 52)}, SYMBOL, 0) + ret},
        /* 14 */ {0, one(TRACKED), {native(8, TRACKED)}, {op(SCMD_PUSHLA, 8), op(SCMD_PUSHLA, 4), op(SCMD_MOVEU), typeOf(TRACKED), op(SCMD_RET)}},
        /* 15 */ {B, one(REFERENCE), {}, call({op(SCMD_PUSHL32, 0), op(SCMD_PUSHLA, 4), op(SCMD_PUSHSA, 4)}, REFERENCE, 0) + ret},
    }};
    const Script child{CHILD, 104};
    tracked.live = tracked.copied = tracked.attached = 0;
    uint8_t kept[16 * slotScale]{}; // an event that outlives its program
    CallbackCallFunction* equalEvent = nullptr;
    {
        Program p(base, &child);
        equalEvent = p.handlers.scripts.FindScript(NATIVES + EVENT)->blob->m_functions[0].nativeFunc;
        Root a(p.base->CreateObject()), c(p.child->CreateObject());
        CHECK(tracked.live == 2 && tracked.attached == 2 && tracked.owner == c.Get());
        auto look = [&](Root& object) { CHECK(object->CallFunction(p.function(1), 0, nullptr, nullptr)); };
        auto test = [&](ScriptObject* object, uint32_t f, const void* argument = nullptr) {
            DataValue d{};
            d.nativeValue = const_cast<void*>(argument);
            uint8_t result[2] = {9, 9};
            CHECK(object->CallFunction(p.function(f), 1, &d, result) && result[1] == 9);
            return int(result[0]);
        };

        // Defaults and records
        look(a);
        CHECK(wordAt(4) == 77 && wordAt(12) == UINT32_MAX && wordAt(16) == 5 && wordAt(60) == UINT32_MAX && wordAt(64) == UINT32_MAX);
        CHECK(wordAt(20) == 2 && wordAt(24) == UINT32_MAX && wordAt(28) == 9 && wordAt(36) == 3 && wordAt(40) == 4 && wordAt(44) == 8);
        CHECK(*reinterpret_cast<uint16_t*>(seen + 52 * slotScale) == 0xBEEF && wordAt(56) == 1234 && !wordAt(68) && wordAt(72) == 6);
        CHECK(wordAt(84) == bits(1.5f) && wordAt(88) == bits(-2.0f) && wordAt(92) == bits(3.0f) && !wordAt(96));
        uint32_t* record;
        std::memcpy(&record, seen + 76 * slotScale, sizeof record);
        CHECK(record[0] == 0x33 && record[1] == 44);

        // References and arguments, which are given by their address
        objectsByID = {{77, c.Get()}};
        GCObject* found = nullptr;
        CHECK(a->CallFunction(p.function(2), 0, nullptr, &found) && found == c.Get());
        objectsByID.clear();
        CHECK(a->CallFunction(p.function(2), 0, nullptr, &found) && !found);
        uint32_t goal[2]{5}, reference[4]{77};
        CHECK(test(a, 3, goal) == 1 && test(a, 4, goal) == 1 && test(a, 15, reference) == 1);
        goal[0] = 4; reference[0] = 0;
        CHECK(test(a, 3, goal) == 0 && test(a, 4, goal) == 1 && test(a, 15, reference) == 0);
        CHECK(test(a, 3) == 0 && test(a, 4) == 0); // nothing given, so the default
        uint32_t symbol[2]{0xBEEF};
        CHECK(test(a, 13, symbol) == 1 && test(a, 13) == 0);

        // Copies
        CHECK(a->CallFunction(p.function(5), 1, [&] { static DataValue d; d.nativeValue = goal; return &d; }(), nullptr));
        look(a);
        CHECK(wordAt(12) == 4 && wordAt(16) == 5);
        CHECK(a->CallFunction(p.function(6), 0, nullptr, nullptr));
        CHECK(wordAt(60) == 4 && wordAt(64) == 5 && wordAt(12) == 4);
        CHECK(a->CallFunction(p.function(11), 0, nullptr, nullptr) && wordAt(72) == 6); // like retail
        uint32_t returned[2]{UINT32_MAX, 0};
        CHECK(a->CallFunction(p.function(10), 0, nullptr, returned) && returned[0] == 5 && !returned[1]);
        int32_t number = 0;
        CHECK(a->CallFunction(p.function(7), 0, nullptr, &number) && number == 7);
        CHECK(a->CallFunction(p.function(8), 0, nullptr, &number) && number == 348);

        // Events belong to a type. Those of related types can be equal.
        CHECK(test(a, 12) == 1 && test(c, 12) == 1 && test(a, 9) == 0);
        look(c);
        CHECK(test(a, 9, seen + 20 * slotScale) == 1);
        look(a);
        CHECK(test(c, 9, seen + 20 * slotScale) == 1);
        { // one that the engine sends, and a command
            UberObjectEventValue sent(2, 7, 9, p.child), another(2, 7, 8, p.child);
            CHECK(test(a, 9, &sent) == 1 && test(a, 9, &another) == 0);
            uint32_t index = 0;
            CHECK(GetUberObjectCommand(seen + 76 * slotScale, p.base, index) && index == 44);
            index = 0;
            CHECK(GetUberObjectCommand(seen + 76 * slotScale, p.child, index) && index == 44);
            look(c);
            CHECK(!GetUberObjectCommand(seen + 76 * slotScale, p.base, index)); // meant for the child
            look(a);
            const uint64_t empty[4]{};
            CHECK(!GetUberObjectCommand(empty, p.base, index) && !GetUberObjectQuery(empty, p.base, index));
            CHECK(!FindUberObjectReaction(p.child));
        }
        std::memcpy(kept, seen + 20 * slotScale, sizeof kept);

        const int before = tracked.attached;
        uint32_t value[2]{1};
        DataValue d{};
        d.nativeValue = value;
        CHECK(a->CallFunction(p.function(14), 1, &d, nullptr) && tracked.live == 2 && tracked.copied == 2);
        CHECK(tracked.attached == before + 1 && tracked.owner == a.Get()); // the local, not the argument
    }
    CHECK(!tracked.live);

    base.name = 0x900;
    Program other(base);
    Root a(other.base->CreateObject());
    CHECK(a->CallFunction(other.function(1), 0, nullptr, nullptr));
    DataValue d{};
    d.nativeValue = kept;
    uint8_t result = 9;
    equalEvent(seen + 20 * slotScale, 1, &d, &result);
    CHECK(result == 0); // same event of an unrelated type
    d.nativeValue = nullptr;
    result = 9;
    equalEvent(seen + 20 * slotScale, 1, &d, &result);
    CHECK(result == 9);
}

// Functions of the types that all scripts derive from
static void baseFunctions() {
    const char *core = "game/script/core/core", *game = "game/script/game/game";
    enum : uint32_t { CORE, GAME, PICKUP, WAYPOINT, PLAYER };
    nativeTypes.resize(5);
    const char* names[] = {"corebase", "gamebase", "pickup", "waypointnode", "playerref"};
    for (uint32_t i = 0; i < 5; ++i) {
        nativeTypes[i].package = i ? game : core;
        nativeTypes[i].native = names[i];
        nativeTypes[i].functions.assign(30, nativeMethod(DataType::INT));
    }
    auto native = [](uint32_t offset, uint32_t type, std::vector<uint32_t> record = {}) {
        return Member{DataType::NATIVE, offset, 0, 0, 0, int(type), std::move(record)};
    };
    Program p({BASE, 60, {native(4, PICKUP, {7}), native(28, WAYPOINT, {0xAAAA0008, 9}), native(52, PLAYER), {DataType::INT, 56, 5}}, {
        {DataType::INT, {}, {{DataType::INT, 32, 9}}, Code{op(SCMD_PUSHLA, 32), op(SCMD_PUSHSA, 28), op(SCMD_CALLU), method(WAYPOINT, 1)} +
            returning({op(SCMD_PUSHL32, 32), op(SCMD_PUSHS32, 56), op(SCMD_ADDI)})},
        {DataType::INT, {}, {}, {op(SCMD_PUSHLA, 8), op(SCMD_PUSHI, 1), op(SCMD_PUSHSA, 4), op(SCMD_CALLU), method(PICKUP, 1), op(SCMD_RET)}},
    }});
    Root object(p.base->CreateObject());
    int32_t result = 0;
    CHECK(object->CallFunction(p.function(0), 0, nullptr, &result) && result == 13);
    CHECK(!object->CallFunction(p.function(1), 0, nullptr, &result)); // this one is not implemented

    auto function = [&](uint32_t type, uint32_t index) { return p.handlers.scripts.FindScript(NATIVES + type)->blob->m_functions[index].nativeFunc; };
    uint8_t out[8];
    auto call = [&](uint32_t type, uint32_t index, uint32_t a = 0, uint32_t b = 0) {
        DataValue args[3]{};
        args[0].int32Value = a;
        args[1].int32Value = b;
        std::memset(out, 9, sizeof out);
        CHECK(function(type, index));
        function(type, index)(nullptr, 2, args, out);
        int32_t value;
        std::memcpy(&value, out, 4);
        return value;
    };
    for (uint32_t i = 0; i < 8; ++i) CHECK(call(CORE, i) == 0x09090909); // no result
    bool seen[3]{};
    for (int i = 0; i < 200; ++i) {
        const int32_t value = call(CORE, 8, uint32_t(-1), 1);
        CHECK(value >= -1 && value <= 1);
        seen[value + 1] = true;
        call(CORE, 9, bits(2.0f), bits(3.0f));
        float f;
        std::memcpy(&f, out, 4);
        CHECK(f >= 2.0f && f <= 3.0f);
    }
    CHECK(seen[0] && seen[1] && seen[2]);
    CHECK(call(CORE, 8, 4, 4) == 4);
    call(CORE, 8, 4, 3); // must not divide by zero
    call(CORE, 13, uint32_t(-3)); CHECK(out[0] == 1 && out[1] == 9);
    call(CORE, 13, 4); CHECK(out[0] == 0 && out[1] == 9);
    call(CORE, 16); CHECK(out[0] == 0 && out[1] == 9);
    call(CORE, 20); CHECK(out[0] == 1 && out[1] == 9);
    CHECK(!function(CORE, 10) && !function(CORE, 14) && !function(CORE, 18) && !function(GAME, 26)); // scripts stop there

    CHECK(call(GAME, 7, 255) == 0);
    call(GAME, 8, 255, 0x1FE); CHECK(call(GAME, 7, 255) == 0xFE);
    call(GAME, 9, 255, 3); CHECK(call(GAME, 7, 255) == 1);
    call(GAME, 10, 255, 2); CHECK(call(GAME, 7, 255) == 255 && g_soundVariables[255] == 255);
    call(GAME, 8, 256, 1); call(GAME, 9, uint32_t(-1), 1); // outside, reported
    CHECK(call(GAME, 7, 256) == 0 && call(GAME, 7, uint32_t(-1)) == 0);
    g_soundVariables[255] = 0;
    CHECK(call(GAME, 23, 6) == 7);
    CHECK(call(GAME, 24, uint32_t(-2), 5) == -2 && call(GAME, 24, 5, uint32_t(-2)) == -2);
    CHECK(call(GAME, 25, uint32_t(-2), 5) == 5 && call(GAME, 25, 5, uint32_t(-2)) == 5);
    CHECK(call(GAME, 29, bits(2.0f)) == int32_t(bits(float(2 * 316.0500183105469))));
    CHECK(call(GAME, 28, bits(float(316.0500183105469))) == int32_t(bits(1.0f)));
}

// The scripts write digits to a number
static void sequences() {
    natives = {{0, nativeCollect}, {1, nativeStop}};
    auto log = [](int digit) {
        return Code{op(SCMD_PUSHSA, 4), op(SCMD_PUSHS32, 4)} + push(10) + Code{op(SCMD_MULI)} + push(digit) + Code{op(SCMD_ADDI), op(SCMD_MOVE32)};
    };
    auto to = [](uint32_t code, uint32_t function, uint32_t low = 0) { return Code{op(code, low), Word(Word::FUNCTION, function)}; };
    auto wait = [](float seconds) { return pushFloat(seconds) + Code{op(SCMD_WAIT)}; };
    auto sequence = [](Code code, std::vector<Member> args = {}, uint32_t callType = 2) {
        Fn f;
        f.args = std::move(args);
        f.code = code + ret;
        f.callType = callType;
        return f;
    };
    Fn native;
    native.flags = Function::NATIVE;
    for (uint32_t i : {SCMD_STATE, SCMD_TSSTART, SCMD_TPSTART, SCMD_TEND}) {
        Fn f = sequence(push(1) + Code{op(i)});
        Program other({BASE, 8, {}, {f}});
        Root object(other.base->CreateObject());
        CHECK(!object->CallFunction(other.function(0), 0, nullptr, nullptr) && !object->HasSequences());
    }

    enum : uint32_t { COLLECT, STOP, MISSINGNATIVE, STATE, SLEEPS, WAITS, WAITS3, CALLS, FAILS, WITHFAILING, STARTS, KEEPS, OTHER, OTHERVIRTUAL,
        STOPS, DEEP, DEEPER, MANY, LEFTOVER, DANGLING, READ, COUNT };
    const Code sleep{op(SCMD_SLEEP)};
    const std::vector<Member> object{{DataType::SCRIPT, 4}};
    Script s{BASE, 12, {{DataType::INT, 4}, {DataType::SCRIPT, 8}}, std::vector<Fn>(COUNT, native), {{WAITS}}};
    s.stateFunctions = {STATE, -1};
    s.functions[STATE] = sequence(log(1) + to(SCMD_SSEQ1, SLEEPS) + log(4) + to(SCMD_PSEQ1, WAITS) + log(5) + sleep + log(6));
    s.functions[SLEEPS] = sequence(log(2) + sleep + log(3));
    s.functions[WAITS] = sequence(log(7) + wait(1) + log(8));
    s.functions[WAITS3] = sequence(wait(.25f) + log(1) + wait(.25f) + log(2) + wait(.25f) + log(3) + wait(-1) + log(4), {}, 1);
    s.functions[CALLS] = sequence(to(SCMD_CALL1, WAITS3) + to(SCMD_CALL1, FAILS) + log(9), {}, 0);
    s.functions[FAILS] = sequence(sleep + to(SCMD_CALL1, MISSINGNATIVE), {}, 1);
    s.functions[WITHFAILING] = sequence(to(SCMD_SSEQ1, FAILS) + log(9));
    s.functions[STARTS] = sequence(Code{op(SCMD_START, 1), 0} + log(1) + Code{op(SCMD_START), 0} + log(2) + to(SCMD_START, SLEEPS, 1) + log(4) + sleep + log(5));
    s.functions[KEEPS] = sequence(sleep + to(SCMD_CALL1, COLLECT) + Code{op(SCMD_PUSHSA, 8), op(SCMD_PUSHLR, 4), op(SCMD_MOVER), // member = argument
        op(SCMD_PUSHSA, 4), op(SCMD_PUSHL32, 8), op(SCMD_CTOI), op(SCMD_MOVE32)}, {{DataType::SCRIPT, 4}, {DataType::STRING, 8}}, 1);
    s.functions[OTHER] = sequence(Code{op(SCMD_PUSHLR, 4)} + to(SCMD_SSEQ4, WAITS) + log(9), object);
    s.functions[OTHERVIRTUAL] = sequence(Code{op(SCMD_PUSHLR, 4), op(SCMD_SSEQ5), Word(Word::PROTOTYPE, 0)} + log(9), object);
    s.functions[STOPS] = sequence(to(SCMD_PSEQ1, WAITS) + to(SCMD_CALL1, STOP) + log(9));
    s.functions[DEEP] = sequence(to(SCMD_SSEQ1, DEEP));
    s.functions[DEEPER] = sequence(sleep + to(SCMD_SSEQ1, DEEPER));
    s.functions[MANY] = sequence(to(SCMD_PSEQ1, SLEEPS) + Code{op(SCMD_JMP, uint32_t(-3))});
    s.functions[LEFTOVER] = sequence(Code{op(SCMD_PUSHSA, 8), op(SCMD_PUSHS)} + sleep + Code{op(SCMD_MOVER)}); // the stack is lost
    s.functions[DANGLING] = sequence(to(SCMD_PSEQ1, SLEEPS)); // ends what still runs
    s.functions[READ] = {DataType::INT, {}, {}, Code{op(SCMD_PUSHL32, 0), op(SCMD_PUSHS32, 4), op(SCMD_MOVE32),
        op(SCMD_PUSHSA, 4), op(SCMD_PUSHI, 0), op(SCMD_MOVE32)} + ret};
    Program p(s);
    Root a(p.base->CreateObject()), b(p.base->CreateObject());
    auto& manager = *ScriptManager::s_instance;
    auto number = [&](Root& object) { // reads and clears it
        int32_t result = -1;
        CHECK(object->CallFunction(p.function(READ), 0, nullptr, &result));
        return result;
    };
    auto run = [&](uint32_t f, ScriptObject* argument = nullptr, Root* on = nullptr) {
        DataValue args[2]{};
        char text[] = "42";
        args[0].object = argument;
        args[1].stringValue = text;
        return (on ? *on : a)->CallFunction(p.function(f), 2, args, nullptr);
    };

    // The sequence of the state waits for what it started
    a->Start();
    CHECK(number(a) == 12 && a->HasSequences());
    manager.Process(0.0f); // paused
    CHECK(!number(a));
    manager.Process(0.25f);
    CHECK(number(a) == 3475);
    manager.Process(0.5f);
    CHECK(!number(a) && a->HasSequences());
    manager.Process(0.5f);
    CHECK(number(a) == 86 && !a->HasSequences());
    manager.Process(1.0f);
    CHECK(!number(a));

    // Time that was too long shortens the next wait
    CHECK(run(WAITS3) && !number(a));
    manager.Process(0.625f);
    CHECK(number(a) == 12);
    manager.Process(0.0625f);
    CHECK(!number(a));
    manager.Process(0.0625f);
    CHECK(number(a) == 34 && !a->HasSequences());

    // Events do not hold up or stop their caller
    CHECK(run(CALLS) && number(a) == 9 && a->HasSequences());
    manager.Process(0.25f); // the second event fails
    CHECK(number(a) == 1);
    manager.Process(1.0f);
    CHECK(number(a) == 234 && !a->HasSequences());
    CHECK(run(WITHFAILING) && a->HasSequences());
    manager.Process(1.0f);
    manager.Process(1.0f);
    CHECK(!number(a) && !a->HasSequences());

    CHECK(run(STARTS) && number(a) == 1);
    manager.Process(1.0f);
    CHECK(number(a) == 224);
    manager.Process(1.0f);
    CHECK(number(a) == 35 && !a->HasSequences());

    // Arguments stay until the sequence ends, also through garbage collections
    {
        ScriptObject* argument = p.base->CreateObject();
        CHECK(run(KEEPS, argument));
        GarbageCollector::s_instance->Collect();
        CHECK(GarbageCollector::s_instance->NumObjects() == 3);
        manager.Process(1.0f);
        GarbageCollector::s_instance->Collect(); // now it is a member
        CHECK(number(a) == 42 && GarbageCollector::s_instance->NumObjects() == 3 && !a->HasSequences());
        CHECK(run(KEEPS, nullptr));
        manager.Process(1.0f);
        GarbageCollector::s_instance->Collect();
        CHECK(number(a) == 42 && GarbageCollector::s_instance->NumObjects() == 2);
    }

    // On another object, which can be missing or stop
    for (uint32_t f : {OTHER, OTHERVIRTUAL}) {
        CHECK(run(f, b.Get()) && number(b) == 7 && !b->HasSequences());
        manager.Process(1.0f);
        CHECK(number(b) == 8 && number(a) == 9);
        CHECK(run(f) && !number(a));
        manager.Process(1.0f);
        CHECK(number(a) == 9 && !a->HasSequences());
        CHECK(run(f, b.Get()) && number(b) == 7);
        b->Stop();
        manager.Process(5.0f);
        CHECK(!number(b) && number(a) == 9 && !a->HasSequences());
        CHECK(run(f, b.Get()) && !number(b)); // nothing starts there anymore
        manager.Process(5.0f);
        CHECK(number(a) == 9 && run(WAITS, nullptr, &b) && !number(b) && !b->HasSequences());
        b->Start();
        CHECK(number(b) == 12 && b->HasSequences());
        b->Stop();
        CHECK(!b->HasSequences());
        b->Start();
        CHECK(run(f, b.Get()) && number(b) == 127);
        a->Stop(); // also stops what it started there
        manager.Process(1.0f);
        CHECK(number(b) == 3475 && !number(a) && !a->HasSequences());
        b->Stop();
        for (Root* object : {&a, &b}) { // allow sequences again
            (*object)->Start();
            for (int i = 0; i < 4; ++i) manager.Process(1.0f);
            CHECK(number(*object) == 12347586 && !(*object)->HasSequences());
        }
    }

    CHECK(run(STOPS) && number(a) == 7 && !a->HasSequences()); // by itself, at once
    manager.Process(5.0f);
    CHECK(!number(a));
    a->Start();
    for (int i = 0; i < 4; ++i) manager.Process(1.0f);
    number(a);

    CHECK(!run(DEEP) && !a->HasSequences());
    CHECK(run(DEEPER));
    for (int i = 0; i < 300; ++i) manager.Process(1.0f);
    CHECK(!a->HasSequences());
    CHECK(!run(MANY) && !a->HasSequences());
    CHECK(run(LEFTOVER));
    manager.Process(1.0f);
    CHECK(!a->HasSequences());
    number(a);
    CHECK(run(DANGLING) && number(a) == 2 && !a->HasSequences());

    // Destroyed while they wait
    b->Start();
    CHECK(run(OTHER, b.Get()));
    manager.RemoveActiveObject(a);
    manager.RemoveActiveObject(b);
}

// Native functions that a sequence waits for
static void nativeSequences() {
    nativeTypes = valueTypes();
    nativeTypes[GOAL].functions.assign(30, nativeMethod(0));
    for (auto& f : nativeTypes[GOAL].functions) f.callType = 2;
    natives = {{0, nativeWait}, {1, nativeNoWait}, {2, nativeStopAndWait}};
    enum : uint32_t { WAIT, NOWAIT, STOPANDWAIT, ABSENT, SERIAL, PARALLEL, NONE, STOPPED, FAILS, VALUE, PARALLELVALUE, NULLVALUE, FAILINGVALUE, OTHER, READ, COUNT };
    Fn native;
    native.flags = Function::NATIVE;
    native.callType = 2;
    auto add = [](int n) { return Code{op(SCMD_PUSHSA, 4), op(SCMD_PUSHS32, 4)} + push(n) + Code{op(SCMD_ADDI), op(SCMD_MOVE32)}; };
    auto sequence = [](Code code, std::vector<Member> args = {}) { Fn f; f.callType = 2; f.code = code + ret; f.args = std::move(args); return f; };
    auto start = [](uint32_t code, uint32_t f) { return Code{op(code), Word(Word::FUNCTION, f)}; };
    Script s{BASE, 12, {{DataType::INT, 4}, {DataType::NATIVE, 8, 0, 0, 0, int(GOAL), {5}}}, std::vector<Fn>(COUNT, native)};
    s.functions[SERIAL] = sequence(add(1) + start(SCMD_SSEQ1, WAIT) + add(10));
    s.functions[PARALLEL] = sequence(start(SCMD_PSEQ1, WAIT) + start(SCMD_PSEQ1, WAIT) + add(1) + Code{op(SCMD_SLEEP)} + add(10));
    s.functions[NONE] = sequence(start(SCMD_SSEQ1, NOWAIT) + add(1));
    s.functions[STOPPED] = sequence(start(SCMD_SSEQ1, STOPANDWAIT) + add(1));
    s.functions[FAILS] = sequence(start(SCMD_SSEQ1, ABSENT) + add(1));
    s.functions[VALUE] = sequence(Code{op(SCMD_PUSHSA, 8), op(SCMD_SSEQU), method(GOAL, 0)} + add(1));
    s.functions[PARALLELVALUE] = sequence(Code{op(SCMD_PUSHSA, 8), op(SCMD_PSEQU), method(GOAL, 0)} + add(1) + Code{op(SCMD_SLEEP)});
    s.functions[NULLVALUE] = sequence(push(0) + Code{op(SCMD_SSEQU), method(GOAL, 0)} + add(1));
    s.functions[FAILINGVALUE] = sequence(Code{op(SCMD_PUSHSA, 8), op(SCMD_SSEQU), method(GOAL, 5)} + add(1));
    s.functions[OTHER] = sequence(Code{op(SCMD_PUSHLR, 4)} + start(SCMD_SSEQ4, WAIT) + add(1), {{DataType::SCRIPT, 4}});
    s.functions[READ] = {DataType::INT, {}, {}, Code{op(SCMD_PUSHL32, 0), op(SCMD_PUSHS32, 4), op(SCMD_MOVE32),
        op(SCMD_PUSHSA, 4), op(SCMD_PUSHI, 0), op(SCMD_MOVE32)} + ret};
    Program p(s);
    CallbackCallFunction*& onValue = p.handlers.scripts.FindScript(NATIVES + GOAL)->blob->m_functions[0].nativeFunc;
    p.handlers.scripts.FindScript(NATIVES + GOAL)->blob->m_functions[5].nativeFunc = nullptr;
    onValue = nativeWait;
    Root a(p.base->CreateObject()), b(p.base->CreateObject());
    auto& manager = *ScriptManager::s_instance;
    auto number = [&] {
        int32_t result = -1;
        CHECK(a->CallFunction(p.function(READ), 0, nullptr, &result));
        return result;
    };
    auto run = [&](uint32_t f, ScriptObject* argument = nullptr) {
        NativeWait::done = false;
        NativeWait::time = 0;
        DataValue args[1]{};
        args[0].object = argument;
        return a->CallFunction(p.function(f), 1, args, nullptr);
    };
    auto finish = [&] {
        NativeWait::done = true;
        manager.Process(0.5f);
        CHECK(!NativeWait::live);
    };
    for (uint32_t f : {SERIAL, VALUE}) {
        CHECK(run(f) && NativeWait::live == 1 && number() == (f == SERIAL ? 1 : 0));
        manager.Process(0.25f);
        GarbageCollector::s_instance->Collect();
        manager.Process(0.25f);
        CHECK(NativeWait::live == 1 && !number() && NativeWait::time >= 0.5f);
        finish();
        CHECK(number() == (f == SERIAL ? 10 : 1) && !a->HasSequences());
    }
    CHECK(run(PARALLEL) && NativeWait::live == 2 && number() == 1);
    manager.Process(0.5f); // SLEEP waits for both
    CHECK(NativeWait::live == 2 && !number());
    finish();
    CHECK(number() == 10 && !a->HasSequences());
    CHECK(run(PARALLELVALUE) && NativeWait::live == 1 && number() == 1);
    finish();
    CHECK(run(NONE) && !number() && !NativeWait::live); // goes on in the next frame, like after any other sequence
    manager.Process(0.25f);
    CHECK(number() == 1 && !a->HasSequences());
    CHECK(run(NULLVALUE) && !number());
    manager.Process(0.25f);
    CHECK(number() == 1 && !a->HasSequences() && !NativeWait::live);
    CHECK(!run(FAILS) && !run(FAILINGVALUE) && !number() && !a->HasSequences());

    CHECK(run(OTHER, b.Get()) && NativeWait::live == 1);
    b->Stop(); // ends what waits on it
    manager.Process(0.5f);
    CHECK(!NativeWait::live && number() == 1);
    CHECK(run(OTHER, b.Get()) && !NativeWait::live); // it does not start anything now
    manager.Process(0.25f);
    CHECK(number() == 1);

    CHECK(run(SERIAL) && NativeWait::live == 1);
    a->Stop();
    CHECK(!NativeWait::live && number() == 1 && !a->HasSequences());
    a->Start();
    CHECK(run(STOPPED) && !NativeWait::live && !number() && !a->HasSequences()); // the call stopped its caller
    a->Start();
    CHECK(run(SERIAL) && NativeWait::live == 1); // destroyed while it waits
    manager.RemoveActiveObject(a);
    a = nullptr;
    GarbageCollector::s_instance->Collect();
    CHECK(!NativeWait::live);
}

// Dynamic arrays
static void lists() {
    enum : uint32_t { SIZE, CLEAR, RESIZE, REMOVE, PUSH, POP };
    enum : uint32_t { NUMBERS = 4, TEXTS = 8, FLAGS = 12, OBJECTS = 16, VALUES = 20, OTHER = 24, TABLE = 28, UNKNOWN = 32, FLOATS = 36, END = 40 };
    nativeTypes = {Script{0, 64, {}, {}, {}, 0, "test", "tracked"}, Script{0, 64, {}, {}, {}, 0, "test", "missing"}};
    natives = {{0, nativeCollect}, {1, nativeInspect}};
    tracked.live = tracked.copied = tracked.attached = 0;
    auto list = [](uint32_t offset, uint32_t element, int native = -1) { return Member{DataType::DYNARRAY, offset, 0, 0, element, native}; };
    auto on = [](uint32_t offset, uint32_t method) { return Code{op(SCMD_PUSHSR, offset), op(SCMD_CALLU), method << 16 | 0x701}; };
    auto item = [](Code from, Code index) { return from + Code{op(SCMD_DREFD)} + index + Code{op(SCMD_DBOUNDS)}; };
    const Code argument{op(SCMD_PUSHL32, 4)}, resultTo{op(SCMD_PUSHL32, 0)};
    auto at = [&](uint32_t offset) { return item({op(SCMD_PUSHSR, offset)}, argument); };
    const std::vector<Member> number{{DataType::INT, 4}}, text{{DataType::STRING, 4}}, any{{DataType::SCRIPT, 4}};
    auto get = [&](uint32_t offset, uint32_t code) { return Fn{DataType::INT, number, {}, returning(at(offset) + Code{op(code)})}; };
    auto size = [&](uint32_t offset) { return Fn{DataType::INT, {}, {}, resultTo + on(offset, SIZE) + ret}; };
    enum : uint32_t { COLLECT, INSPECT, PUSH_INT, GET_INT, INT_SIZE, INT_RESIZE, INT_REMOVE, INT_POP, INT_CLEAR, PUSH_TEXT, TEXT_IS, PUSH_FLAG,
        GET_FLAG, PUSH_OBJECT, GET_OBJECT, PUSH_VALUE, VALUE_REMOVE, VALUE_RESIZE, VALUE_AGAIN, ASSIGN, OTHER_SIZE, LOCAL, SET_INT, NOTHING,
        TOO_MANY, BAD_METHOD, BAD_MAP, NO_ARGUMENT, WRONG_ASSIGN, TEXT_AGAIN, PUSH_FLOAT, GET_FLOAT, TEXT_REMOVE, VALUE_POP, VALUE_ASSIGN };
    const Code tooFew{op(SCMD_PUSHSR, NUMBERS), op(SCMD_CALLU), PUSH << 16 | 0x701, op(SCMD_RET)};
    Fn collect{}, inspect{0, {{DataType::INT, 4}}};
    collect.flags = inspect.flags = Function::NATIVE;
    Program p({BASE, END, {list(NUMBERS, DataType::INT), list(TEXTS, DataType::STRING), list(FLAGS, DataType::BOOL), list(OBJECTS, DataType::SCRIPT),
            list(VALUES, DataType::NATIVE, 0), list(OTHER, DataType::INT), {DataType::MAP, TABLE}, list(UNKNOWN, DataType::NATIVE, 1), list(FLOATS, DataType::FLOAT)}, {
        collect, inspect,
        {0, number, {}, argument + on(NUMBERS, PUSH) + ret},
        get(NUMBERS, SCMD_DREF32), size(NUMBERS),
        {0, number, {}, argument + on(NUMBERS, RESIZE) + ret},
        {0, number, {}, argument + on(NUMBERS, REMOVE) + ret},
        {0, {}, {}, on(NUMBERS, POP) + ret},
        {0, {}, {}, on(NUMBERS, CLEAR) + ret},
        {0, text, {}, Code{op(SCMD_PUSHLR, 4)} + on(TEXTS, PUSH) + ret},
        {DataType::BOOL, {{DataType::INT, 4}, {DataType::STRING, 8}}, {}, resultTo + at(TEXTS) + Code{op(SCMD_DREFR), op(SCMD_PUSHLR, 8), op(SCMD_EQC), op(SCMD_MOVE8), op(SCMD_RET)}},
        {0, {{DataType::BOOL, 4}}, {}, Code{op(SCMD_PUSHL8, 4)} + on(FLAGS, PUSH) + ret},
        get(FLAGS, SCMD_DREF8),
        {0, any, {}, Code{op(SCMD_PUSHLR, 4)} + on(OBJECTS, PUSH) + ret},
        {DataType::SCRIPT, number, {}, resultTo + at(OBJECTS) + Code{op(SCMD_DREFR), op(SCMD_MOVER), op(SCMD_RET)}},
        {0, {{DataType::NATIVE, 4, 0, 0, 0, 0}}, {}, Code{op(SCMD_PUSHLA, 4)} + on(VALUES, PUSH) + ret},
        {0, number, {}, argument + on(VALUES, REMOVE) + ret},
        {0, number, {}, argument + on(VALUES, RESIZE) + ret},
        {0, number, {}, at(VALUES) + Code{op(SCMD_DREFA, 4)} + on(VALUES, PUSH) + ret}, // one of its own elements
        {0, {}, {}, {op(SCMD_PUSHSA, OTHER), op(SCMD_PUSHSR, NUMBERS), op(SCMD_MOVED), op(SCMD_RET)}},
        size(OTHER),
        {DataType::INT, number, {list(8, DataType::INT)}, argument + Code{op(SCMD_PUSHLR, 8), op(SCMD_CALLU), PUSH << 16 | 0x701, op(SCMD_CALL1), Word(Word::FUNCTION, COLLECT)} +
            returning(item({op(SCMD_PUSHLR, 8)}, push(0)) + Code{op(SCMD_DREF32)})},
        {0, number, {}, at(NUMBERS) + Code{op(SCMD_DREFA, 4)} + push(-1) + Code{op(SCMD_MOVE32), op(SCMD_RET)}},
        {DataType::INT, number, {}, argument + on(UNKNOWN, PUSH) + resultTo + on(UNKNOWN, SIZE) + returning(at(UNKNOWN) + Code{op(SCMD_DREF32)})},
        {0, {}, {}, push(-1) + on(NUMBERS, RESIZE) + ret},
        {0, {}, {}, on(NUMBERS, 6) + ret},
        {0, {}, {}, {op(SCMD_PUSHSR, NUMBERS), op(SCMD_CALLU), 0x801, op(SCMD_RET)}},
        {0, {}, {}, tooFew},
        {0, {}, {}, {op(SCMD_PUSHSA, OTHER), op(SCMD_PUSHSR, TEXTS), op(SCMD_MOVED), op(SCMD_RET)}},
        {0, number, {}, at(TEXTS) + Code{op(SCMD_DREFR)} + on(TEXTS, PUSH) + ret},
        {0, {{DataType::FLOAT, 4}}, {}, argument + on(FLOATS, PUSH) + ret},
        get(FLOATS, SCMD_DREF32),
        {0, number, {}, argument + on(TEXTS, REMOVE) + ret},
        {0, {}, {}, on(VALUES, POP) + ret},
        {0, {}, {}, {op(SCMD_PUSHSA, VALUES), op(SCMD_PUSHSR, VALUES), op(SCMD_MOVED), op(SCMD_RET)}},
    }});
    {
        Root object(p.base->CreateObject()), second(p.base->CreateObject());
        auto run = [&](ScriptObject* on, uint32_t f, DataValue a = {}, DataValue b = {}) {
            DataValue args[]{a, b};
            const auto count = p.function(f)->prototype->GetNumArgs();
            return on->CallFunction(p.function(f), int32_t(count), args, nullptr);
        };
        auto value = [](int32_t v) { DataValue d{}; d.int32Value = uint32_t(v); return d; };
        auto pointer = [](const void* v) { DataValue d{}; d.nativeValue = const_cast<void*>(v); return d; };
        auto ask = [&](ScriptObject* on, uint32_t f, int32_t v = 0) {
            DataValue a = value(v);
            int32_t result = 77;
            CHECK(on->CallFunction(p.function(f), int32_t(p.function(f)->prototype->GetNumArgs()), &a, &result));
            return result;
        };
        auto is = [&](int32_t index, const char* expected) {
            DataValue args[]{value(index), pointer(expected)};
            uint8_t result = 9;
            CHECK(object->CallFunction(p.function(TEXT_IS), 2, args, &result));
            return result == 1;
        };

        // Numbers. An index outside gives zero and is ignored by assignments.
        CHECK(ask(object, INT_SIZE) == 0 && ask(object, GET_INT, 0) == 0);
        for (int i = 0; i < 300; ++i) CHECK(run(object, PUSH_INT, value(i - 5)));
        CHECK(ask(object, INT_SIZE) == 300 && ask(second, INT_SIZE) == 0);
        for (int i = 0; i < 300; ++i) CHECK(ask(object, GET_INT, i) == i - 5);
        CHECK(ask(object, GET_INT, 300) == 0 && ask(object, GET_INT, -1) == 0);
        CHECK(run(object, INT_REMOVE, value(1)) && run(object, INT_REMOVE, value(299)) && run(object, INT_REMOVE, value(-1)));
        CHECK(ask(object, INT_SIZE) == 299 && ask(object, GET_INT, 0) == -5 && ask(object, GET_INT, 1) == -3 && ask(object, GET_INT, 298) == 294);
        CHECK(run(object, INT_POP) && ask(object, INT_SIZE) == 298 && ask(object, GET_INT, 298) == 0);
        CHECK(run(object, INT_RESIZE, value(2)) && run(object, INT_RESIZE, value(4)) && ask(object, INT_SIZE) == 4);
        CHECK(ask(object, GET_INT, 1) == -3 && ask(object, GET_INT, 2) == 0 && ask(object, GET_INT, 3) == 0);
        CHECK(run(object, SET_INT, value(1)) && run(object, SET_INT, value(4)) && ask(object, GET_INT, 1) == -1 && ask(object, INT_SIZE) == 4);

        // Assigning copies
        CHECK(run(object, ASSIGN) && ask(object, OTHER_SIZE) == 4 && run(object, WRONG_ASSIGN) && ask(object, OTHER_SIZE) == 4);
        CHECK(run(object, INT_CLEAR) && ask(object, INT_SIZE) == 0 && ask(object, OTHER_SIZE) == 4);
        CHECK(run(object, INT_POP) && ask(object, INT_SIZE) == 0 && run(object, PUSH_INT, value(8)) && ask(object, GET_INT, 0) == 8);
        CHECK(ask(object, LOCAL, 6) == 6 && ask(object, LOCAL, 7) == 7);

        // Other elements
        DataValue flag{};
        flag.int8Value = 1;
        CHECK(run(object, PUSH_FLAG) && run(object, PUSH_FLAG, flag) && run(object, PUSH_FLAG) && ask(object, GET_FLAG, 0) == 0 && ask(object, GET_FLAG, 1) == 1 && ask(object, GET_FLAG, 2) == 0);
        CHECK(run(object, PUSH_FLOAT, value(int32_t(bits(1.5f)))) && ask(object, GET_FLOAT, 0) == int32_t(bits(1.5f)));
        {
            char temporary[] = "one";
            CHECK(run(object, PUSH_TEXT, pointer(temporary)));
            temporary[0] = 'x';
        }
        CHECK(is(0, "one") && run(object, TEXT_AGAIN, value(0)) && run(object, PUSH_TEXT, pointer("two")) && run(object, PUSH_TEXT));
        CHECK(is(0, "one") && is(1, "one") && is(2, "two") && is(3, nullptr));
        CHECK(run(object, TEXT_REMOVE, value(1)) && is(0, "one") && is(1, "two") && is(2, nullptr));

        // Objects stay alive while they are in one
        {
            Root third(p.base->CreateObject());
            CHECK(run(object, PUSH_OBJECT, pointer(third.Get())) && run(third, PUSH_INT, value(33)));
        }
        run(object, COLLECT);
        GarbageCollector::s_instance->Collect();
        ScriptObject* found = nullptr;
        DataValue zero{};
        CHECK(object->CallFunction(p.function(GET_OBJECT), 1, &zero, &found) && found && ask(found, GET_INT, 0) == 33);

        // Native values
        const uint32_t one[2]{1};
        CHECK(run(object, PUSH_VALUE, pointer(one)) && tracked.live == 1);
        for (int i = 0; i < 4; ++i) CHECK(run(object, VALUE_AGAIN, value(0)) && tracked.live == i + 2);
        CHECK(run(object, VALUE_REMOVE, value(0)) && tracked.live == 4 && run(object, VALUE_RESIZE, value(7)) && tracked.live == 7);
        CHECK(run(object, VALUE_ASSIGN) && tracked.live == 7 && run(object, VALUE_POP) && tracked.live == 6);
        CHECK(run(object, VALUE_RESIZE, value(1)) && tracked.live == 1 && !tracked.attached);

        // Elements that cannot be stored are reported when the type is used. Then there is no array.
        CHECK(ask(object, NOTHING, 5) == 0);
        for (uint32_t f : {TOO_MANY, BAD_METHOD, BAD_MAP, NO_ARGUMENT}) CHECK(!run(object, f));
        CHECK(ask(object, INT_SIZE) == 1);
    }
    GarbageCollector::s_instance->Collect();
    CHECK(!tracked.live && !GarbageCollector::s_instance->NumObjects());
}

static void failures() {
    nativeTypes = valueTypes();
    natives = {{1, nativeAgain}};
    auto refuse = [](const char* what, Fn f, std::initializer_list<DataValue> args = {}) {
        std::vector<DataValue> list(args);
        // The function under test, a native one that is missing, and a caller that must stop too
        Script s{BASE, 8, {}, {f, {}, {}, {}}, {{0}}};
        s.functions[1].flags = Function::NATIVE;
        s.functions[2].code = {op(SCMD_CALL1), Word(Word::FUNCTION, 0), op(SCMD_JMP, uint32_t(-3))};
        s.functions[3].flags = Function::NATIVE;
        Program p(s);
        Root object(p.base->CreateObject());
        const bool accepted = object->CallFunction(p.function(0), int32_t(list.size()), list.data(), nullptr) ||
            (list.empty() && object->CallFunction(p.function(2), 0, nullptr, nullptr));
        if (accepted) std::fprintf(stderr, "accepted: %s\n", what);
        CHECK(!accepted);
    };
    auto code = [&](const char* what, const Code& c) { Fn f; f.code = c; refuse(what, f); };

    for (uint32_t i : {SCMD_CALLU, SCMD_SSEQ1, SCMD_PSEQ1, SCMD_START, SCMD_SLEEP, SCMD_STATE, SCMD_WAIT, SCMD_MOVEAD, SCMD_MAP32, SCMD_MOVET, SCMD_MOVEP})
        code("unsupported", push(0) + push(0) + (i == SCMD_CALLU || i == SCMD_SSEQ1 || i == SCMD_PSEQ1 || i == SCMD_START || i == SCMD_MOVET ? Code{op(i), Word(Word::FUNCTION, 0)} : Code{op(i)}) + ret);
    code("unknown", {op(0x86), op(SCMD_RET)});
    code("no return", {op(SCMD_NOP)});
    code("empty stack", {op(SCMD_POP), op(SCMD_RET)});
    code("one value of two", {op(SCMD_PUSHI), op(SCMD_ADDI), op(SCMD_RET)});
    code("full stack", Code(17, op(SCMD_PUSHI)) + ret);
    code("jump before the start", {op(SCMD_JMP, uint32_t(-2))});
    code("jump to the end", {op(SCMD_JMP, 1), op(SCMD_RET)});
    code("local outside", {op(SCMD_PUSHL32, 61), op(SCMD_RET)});
    code("local far outside", {op(SCMD_PUSHLA, 0xFFFFFF), op(SCMD_RET)});
    code("member outside", {op(SCMD_PUSHS8, 8), op(SCMD_RET)});
    code("member of another object outside", {op(SCMD_PUSHS), op(SCMD_PUSHM16, 7), op(SCMD_RET)});
    code("missing native function", {op(SCMD_CALL1), Word(Word::FUNCTION, 3), op(SCMD_RET)});
    code("endless recursion", {op(SCMD_CALL1), Word(Word::FUNCTION, 0), op(SCMD_RET)});
    code("endless recursion through native code", {op(SCMD_CALL1), Word(Word::FUNCTION, 1), op(SCMD_PUSHL32, 64)});
    code("no code", {});
    code("method of a map", push(0) + push(0) + Code{op(SCMD_CALLU), 0x00801} + ret);
    code("method that is missing", {op(SCMD_PUSHLA, 8), op(SCMD_PUSHLA, 4), op(SCMD_CALLU), method(GOAL, 2), op(SCMD_RET)});
    code("method without its argument", {op(SCMD_PUSHLA, 8), op(SCMD_PUSHLA, 4), op(SCMD_CALLU), method(GOAL, 1), op(SCMD_RET)});
    code("method without a function", push(0) + push(0) + Code{op(SCMD_CALLU), 0} + ret);
    code("copy of a missing type", push(0) + push(0) + Code{op(SCMD_MOVEU), typeOf(MISSING)} + ret);
    code("copy of no type", push(0) + push(0) + Code{op(SCMD_MOVEU), 0} + ret);

    Fn f;
    f.callType = 2;
    f.flags = Function::NATIVE;
    refuse("native sequence", f);
    f.callType = f.flags = 0;
    f.code = ret;
    f.returns = DataType::INT;
    f.localSize = 0;
    refuse("no room for the return address", f);
    f.returns = 0;
    f.localSize = 64;
    for (uint32_t type : {DataType::DYNARRAY, DataType::MAP, DataType::STRUCT, DataType::STRUCT_REF, DataType::UNKNOWN}) {
        f.locals = {{DataType::STRING, 4, "freed"}, {type, 8}};
        refuse("local", f);
        f.locals.clear();
        f.args = {{type, 4}};
        refuse("argument", f, {DataValue{}});
        f.args.clear();
    }
    f.locals = {{DataType::STRING, 61}};
    refuse("local outside", f);
    f.locals = {{DataType::ARRAY, 4, 0, 16, DataType::INT}};
    refuse("array outside", f);
    f.locals = {{DataType::ARRAY, 4, 0, 2, DataType::NATIVE}};
    refuse("array of native values without a type", f);
    f.locals = {{DataType::NATIVE, 4, 0, 0, 0, int(MISSING)}};
    refuse("native value of a missing type", f);
    f.locals = {{DataType::NATIVE, 52, 0, 0, 0, int(EVENT)}};
    refuse("native value outside", f);
    f.locals = {{DataType::ARRAY, 60, 0, 2, DataType::NATIVE, int(GOAL)}};
    refuse("array of native values outside", f);
    f.locals.clear();
    f.args = {{DataType::ARRAY, 4, 0, 2, DataType::INT}};
    refuse("array argument", f, {DataValue{}});

    // The rest of a type with unsupported members works
    Program p({BASE, 12, {{DataType::MAP, 4}, {DataType::INT, 8, 6}, {DataType::INT, 9, 6}}, {{DataType::INT, {}, {}, returning({op(SCMD_PUSHS32, 8)})}}});
    Root object(p.base->CreateObject());
    int32_t result = 0;
    CHECK(object->CallFunction(p.function(0), 0, nullptr, &result) && result == 6);
}

int main() {
    ScriptManager manager;
    ScriptManager::s_instance = &manager;
    GarbageCollector::Create();
    BaseType type;
    manager.RegisterNativeScriptType(&type);
    RegisterNativeValues(manager, {{"instanceref", 7, referenceGet}});
    RegisterNativeFunctions(manager);
    manager.RegisterNativeScriptType(&tracked);
    for (auto* test : {arithmetic, jumps, members, calls, sequences, nativeSequences, values, baseFunctions, lists, failures}) {
        natives.clear();
        nativeTypes.clear();
        test();
        natives.clear();
        nativeTypes.clear();
        methodsOf.clear();
        const auto before = heapBlocks;
        test();
        natives.clear();
        nativeTypes.clear();
        methodsOf.clear();
        CHECK(heapBlocks == before); // strings, frames and members are freed
    }
    std::printf("%zu-bit script interpreter passed\n", sizeof(void*) * 8);
}
