#include "scripts.h"
#include "cdc/dtp/script/scriptsound.h"
#include "cdcScript/ByteCodeEnum.h"
#include "cdcScript/NativeScriptType.h"
#include "cdcScript/GarbageCollector.h"
#include "cdcScript/ScriptObject.h"
#include "cdcScript/ScriptConvert.h"
#include "cdcScript/ScriptManager.h"
#include <functional>
#include <map>

// Three generations of scripts in one DRM, youngest first. They refer to each other
// in both directions, so no order of conversion works without looking ahead.
enum : uint32_t { CHILD = 102, PARENT = 101, BASE = 100, OTHER = 103 };

// Offsets needed by the checks and the malformed cases
static uint32_t baseFunctions, baseProto, baseAbstract, basePackage, baseName, baseVtables, baseVtable1, baseStates, baseMembers,
    parentMembers, parentCode, parentText, parentInit, parentFunctions, parentImports, parentSub, parentCompound,
    parentAbstract, parentVtable, childMembers;

static Part makeBase() {
    Builder b(BASE, 0);
    basePackage = b.text("game");
    baseName = b.text("base");
    b.part.local(0x0C, basePackage);
    b.part.local(0x10, baseName);
    baseMembers = b.members({{DataType::INT, 0x00100004, 0xFFFFFFFB}, {DataType::BOOL, 0x00110008, 1}});
    b.part.local(0x2C, baseMembers);
    const auto args = b.members({{DataType::FLOAT, 4, 0}});
    baseProto = b.prototype(0, args);
    b.part.local(0x34, baseProto);
    const auto proto1 = b.prototype(1);
    baseAbstract = b.prototype(2); // no function uses it
    baseFunctions = b.functions(2);
    b.part.local(baseFunctions, baseProto);
    b.part.put(baseFunctions + 4, Function::NATIVE | 12 << 16);
    b.part.local(baseFunctions + 0x1C, proto1);
    const auto code = b.array(3, {uint32_t(SCMD_ISTYPE) << 24, 0, uint32_t(SCMD_RET) << 24});
    b.part.byId(code + 4, SCRIPT, PARENT);
    b.part.local(baseFunctions + 0x1C + 0x18, code);
    const auto vt0 = b.add({1, 0});
    b.part.local(vt0 + 4, baseFunctions);
    baseVtable1 = b.add({2, 0, 0});
    b.part.local(baseVtable1 + 4, baseFunctions + 0x1C);
    b.part.local(baseVtable1 + 8, baseFunctions);
    baseVtables = b.add({0, 0});
    b.part.local(baseVtables, vt0);
    b.part.local(baseVtables + 4, baseVtable1);
    b.part.put(0x3C, 2 | 2 << 16 | 5 << 24);
    baseStates = b.add({0, 0});
    b.part.local(baseStates + 4, baseFunctions + 0x1C); // the first state has no function
    b.part.local(0x40, baseStates);
    b.part.local(0x44, baseVtables);
    return b.part;
}

static Part makeParent(uint32_t baseSection) {
    Builder b(PARENT, 1);
    b.part.byId(0x18, SCRIPT, BASE);
    parentText = b.text("hello");
    parentInit = b.add({0, 42}); // slot of a native initial value, then what it points to
    b.part.local(parentInit, parentInit + 4);
    parentSub = b.add({DataType::FLOAT, 0, 0});
    parentCompound = b.add({0, 0});
    b.part.byId(parentCompound, SCRIPT, BASE);
    b.part.local(parentCompound + 4, parentSub);
    const auto dyn = b.add({DataType::DYNARRAY, 0, 0}); // array of arrays of itself
    b.part.local(dyn + 8, dyn);
    parentMembers = b.members({
        {DataType::STRING, 0x00120000, 0}, {DataType::NATIVE, 0x00130004, 0}, {DataType::SCRIPT | 0x80, 0x00140008, 0},
        {DataType::DYNARRAY | 3 << 8, 0x0015000C, 0}, {DataType::STRING, 0x00160010, 0}});
    b.part.local(0x2C, parentMembers);
    b.part.local(parentMembers + 0x10, parentText);
    b.part.byId(parentMembers + 0x14 + 8, SCRIPT, BASE);
    b.part.local(parentMembers + 0x14 + 0x10, parentInit);
    b.part.local(parentMembers + 0x28 + 8, parentCompound);
    b.part.local(parentMembers + 0x3C + 8, dyn);

    parentAbstract = b.prototype(3);
    const auto proto = b.prototype(0);
    parentFunctions = b.functions(1);
    b.part.local(parentFunctions, proto);
    b.part.local(parentFunctions + 0x0C, b.members({{DataType::INT, 0, 9}}));
    auto op = [](uint32_t code, uint32_t low = 0) { return code << 24 | low; };
    parentCode = b.array(23, {
        op(SCMD_PUSH), 0x3F800000,            // 0
        op(SCMD_PUSHC), 0,                    // 2
        op(SCMD_CALL1), 0,                    // 4  function of the base
        op(SCMD_CALL3), 0,                    // 6  prototype of a base function
        op(SCMD_CALL2), 0, 0,                 // 8  vtables of the base, its prototype without a function
        op(SCMD_SSEQ5), 0,                    // 11 own prototype without a function
        op(SCMD_NEW), 0,                      // 13
        op(SCMD_MOVEU), 0,                    // 15 native type
        op(SCMD_JMP, 0xFFFFFD),               // 17
        op(SCMD_CALLU), 0x00020501,           // 18 unrelocated binding
        op(SCMD_POP), 0,                      // 20 a pointer where no operand is expected
        op(SCMD_RET)});                       // 22
    b.part.local(parentCode + 3 * 4, parentText);
    b.part.cross(parentCode + 5 * 4, baseSection, baseFunctions + 0x1C);
    b.part.cross(parentCode + 7 * 4, baseSection, baseProto);
    b.part.cross(parentCode + 9 * 4, baseSection, 0x3C);
    b.part.cross(parentCode + 10 * 4, baseSection, baseAbstract);
    b.part.local(parentCode + 12 * 4, parentAbstract);
    b.part.byId(parentCode + 14 * 4, SCRIPT, PARENT);
    b.part.byId(parentCode + 16 * 4, SCRIPT, BASE);
    b.part.local(parentCode + 21 * 4, parentText);
    b.part.local(parentFunctions + 0x18, parentCode);

    parentVtable = b.add({2, 0, 0});
    b.part.local(parentVtable + 4, parentFunctions);
    b.part.cross(parentVtable + 8, baseSection, baseFunctions);
    const auto vts = b.add({0, 0});
    b.part.local(vts, parentVtable);
    b.part.cross(vts + 4, baseSection, baseVtable1);
    b.part.put(0x3C, 2);
    b.part.local(0x44, vts);
    parentImports = b.array(3, {0, 0, 0});
    b.part.byId(parentImports, SCRIPT, CHILD);
    b.part.byId(parentImports + 4, SCRIPT, BASE);
    b.part.byId(parentImports + 8, SCRIPT, 999); // not loaded
    b.part.local(0x48, parentImports);
    return b.part;
}

static Part makeChild() {
    Builder b(CHILD, 2);
    b.part.byId(0x18, SCRIPT, PARENT);
    childMembers = b.array(0, {}); // empty array at the end of the section
    // Relocations always point into the section, so the end needs one more byte.
    b.part.bytes.push_back(0);
    b.part.local(0x2C, childMembers);
    return b.part;
}

static std::vector<Part> fixture() { // sections 0 to 2
    const Part base = makeBase();
    return {makeChild(), makeParent(2), base};
}

using Lookup = std::function<const ScriptTypeStreamData&(ScriptType*)>;
struct Loaded { ScriptType *child, *parent, *base; const char *parentBytes, *baseBytes; };

// The same expectations hold for the relocated x86 payload and for converted scripts.
static void verify(const Loaded& s, const Lookup& of) {
    const auto &base = of(s.base), &parent = of(s.parent), &child = of(s.child);
    auto is = [](const void* p, const char* bytes, uint32_t at) { return static_cast<const char*>(p) == bytes + at; };
    auto value = [](const void* p) { return reinterpret_cast<uintptr_t>(p); };

    CHECK(base.m_version == 7 && base.m_name.nocaseStr.m_id == 0x11 && base.m_name.caseStr.m_id == 0x22);
    CHECK(is(base.m_nativeScriptPackageName, s.baseBytes, basePackage) && !std::strcmp(base.m_nativeScriptName, "base"));
    CHECK(base.m_scriptType == s.base && !base.m_superScriptType && base.m_depth == 0 && base.m_packageName == 0x33);
    CHECK(base.m_instanceSize == 0x7777 && base.padding[0] == 0x77 && base.padding[13] == 0xAA);
    CHECK(!parent.m_nativeScriptName && parent.m_scriptType == s.parent && parent.m_superScriptType == s.base && parent.m_depth == 1);
    CHECK(child.m_superScriptType == s.parent && child.m_depth == 2 && !child.m_functions && !child.m_vtables.table);
    auto empty = child.m_members;
    CHECK(empty && empty.size() == 0 && empty.begin() == empty.end());

    auto members = base.m_members;
    CHECK(members.size() == 2 && members[0].m_type.type == DataType::INT && members[0].m_type.field4 == 2);
    CHECK(members[0].m_offset == 4 && members[0].m_name == 0x10 && members[0].m_init == 0xFFFFFFFB && members[1].m_init == 1);
    members = parent.m_members;
    CHECK(members.size() == 5 && is(reinterpret_cast<char*>(members[0].m_init), s.parentBytes, parentText));
    CHECK(members[1].m_type.GetScriptType() == s.base && is(reinterpret_cast<char*>(members[1].m_init), s.parentBytes, parentInit));
    auto *compound = members[2].m_type.m_compound;
    CHECK(members[2].m_type.GetScriptType() == s.base && compound->m_subType->type == DataType::FLOAT);
    CHECK(members[3].m_type.count == 3 && members[3].m_type.m_subType->type == DataType::DYNARRAY);
    CHECK(members[3].m_type.m_subType->m_subType == members[3].m_type.m_subType && !members[4].m_init);

    auto functions = base.m_functions;
    CHECK(functions.size() == 2 && functions[0].flags == Function::NATIVE && !functions[1].flags);
    CHECK(functions[1].m_localSize == 12 && functions[1].field8 == 0xA1 && functions[1].m_stackSize == 3 && functions[1].padding10 == 0xB1 && !functions[0].m_scriptFunc && !functions[0].m_locals);
    Prototype& proto = *functions[0].prototype;
    CHECK(base.m_prototypes == &proto);
    CHECK(proto.scriptType == s.base && proto.flags4 == 2 && proto.callType == 1 && proto.vtIndex == 0 && proto.id8 == 3 && proto.idA == 4);
    CHECK(proto.GetNumArgs() == 1 && proto.args[0].m_offset == 4 && proto.returnType.type == DataType::FLOAT);
    CHECK(functions[1].prototype->vtIndex == 1 && functions[1].prototype->GetNumArgs() == 0);
    CHECK(functions[1].m_scriptFunc.size() == 3 && functions[1].m_scriptFunc[1] == value(s.parent));
    CHECK(base.m_vtables.size == 2 && base.m_vtables.numStateFunctions == 2 && base.m_vtables.field_3 == 5);
    CHECK(!base.m_vtables.FindStateFunction(0) && base.m_vtables.FindStateFunction(1) == &functions[1] && !base.m_vtables.FindStateFunction(2));
    CHECK(base.m_vtables.table[0]->size == 1 && base.m_vtables.table[0]->funcs[0] == &functions[0]);
    CHECK(base.m_vtables.table[1]->size == 2 && base.m_vtables.table[1]->funcs[0] == &functions[1] && base.m_vtables.table[1]->funcs[1] == &functions[0]);

    auto own = parent.m_functions;
    CHECK(own.size() == 1 && own[0].m_locals.size() == 1 && own[0].m_locals[0].m_init == 9);
    CHECK(parent.m_vtables.table[0]->funcs[0] == &own[0] && parent.m_vtables.table[0]->funcs[1] == &functions[0]);
    CHECK(parent.m_vtables.table[1] == base.m_vtables.table[1]); // shared, not copied
    auto imports = parent.scriptTypeImports;
    CHECK(imports.size() == 3 && imports[0] == s.child && imports[1] == s.base && !imports[2]);

    auto code = own[0].m_scriptFunc;
    CHECK(code.size() == 23 && code[1] == 0x3F800000 && is(reinterpret_cast<char*>(code[3]), s.parentBytes, parentText));
    CHECK(code[4] >> 24 == SCMD_CALL1 && code[5] == value(&functions[1]) && code[7] == value(&proto) && code[9] == value(&base.m_vtables));
    auto *abstract = reinterpret_cast<Prototype*>(code[10]);
    CHECK(abstract->scriptType == s.base && abstract->vtIndex == 2);
    abstract = reinterpret_cast<Prototype*>(code[12]);
    CHECK(abstract->scriptType == s.parent && abstract->vtIndex == 3);
    CHECK(code[14] == value(s.parent) && code[16] == value(s.base) && code[17] == (uint32_t(SCMD_JMP) << 24 | 0xFFFFFD));
    CHECK(code[19] == (native ? (0x00020501u << 1) | 1u : 0x00020501u));
    CHECK(is(reinterpret_cast<char*>(code[21]), s.parentBytes, parentText) && code[22] >> 24 == SCMD_RET);
}

static int called;
static void callback(void*, int32_t, DataValue*, void*) { ++called; }
struct BaseType final : NativeScriptType {
    BaseType() : NativeScriptType("game", "base") {}
    bool InitType(ScriptType* type) override {
        NativeScriptType::InitType(type);
        InitFunction(0, callback);
        InitFunction(2, callback); // reports the missing function
        return true;
    }
    ScriptObject* CreateObject(ScriptType* type) override { return new ScriptObject(type); }
};

static bool converts(const SectionRecord& record, ScriptSection& scripts) {
    if (native) return true; // decided by load
    return convertScripts(record, &scripts) != nullptr;
}

using Edit = std::function<void(std::vector<Part>&)>;
static void refuse(const char* what, const Edit& edit) {
    auto parts = fixture();
    edit(parts);
    Handlers h;
    SectionRecord record;
    const bool accepted = h.load(record, parts, false) && converts(record, h.scripts);
    if (accepted) std::fprintf(stderr, "accepted: %s\n", what);
    CHECK(!accepted);
    if (native) {
        for (uint32_t id : {BASE, PARENT, CHILD}) CHECK(h.scripts.FindResource(id) == UINT32_MAX);
        CHECK(h.load(record, fixture())); // a rejected DRM leaves nothing behind
    }
}

static void unlink(Part& part, uint32_t site) {
    auto& f = part.fixups[0];
    for (size_t i = 0; i < f.size(); i += 2)
        if (f[i] == site) { f.erase(f.begin() + i, f.begin() + i + 2); return; }
    auto& ids = part.fixups[4];
    for (size_t i = 0; i < ids.size(); ++i)
        if ((ids[i] & 0x1FFFFFF) * 4 == site) { ids.erase(ids.begin() + i); return; }
    CHECK(false);
}
static void link(Part& part, uint32_t site, uint32_t offset) { unlink(part, site); part.local(site, offset); }

int main() {
    ScriptManager manager;
    ScriptManager::s_instance = &manager;
    GarbageCollector::Create();
    BaseType type;
    manager.RegisterNativeScriptType(&type);

    for (bool valid : {true, false}) {
        if (!valid && !native) continue;
        Builder sound(BASE, 0), user(PARENT, 1);
        sound.part.local(0x10, sound.text("sound"));
        const auto members = user.members({{DataType::NATIVE, 0, 0}});
        user.part.local(0x2C, members);
        user.part.byId(members + 8, SCRIPT, BASE);
        const auto wave = user.add({121});
        const auto reference = user.add({0});
        const auto init = user.add({dtp::SoundPlex::SoundPlexSelector_Wave, 0, 0x00030002});
        user.part.local(members + 0x10, reference);
        user.part.local(reference, init);
        user.part.local(init + 4, wave);
        if (!valid) user.part.bytes.pop_back();
        Handlers handlers;
        SectionRecord record;
        CHECK(handlers.load(record, {user.part, sound.part}));
        const auto *slot = reinterpret_cast<dtp::ScriptSound* const*>(
            handlers.scripts.FindScript(PARENT)->blob->m_members[0].m_init);
        const auto *value = slot ? *slot : nullptr;
        CHECK(!!value == valid);
        if (value) {
            CHECK(value->m_endType == 2 && value->m_refCount == 3);
            CHECK(value->m_plex.m_type == dtp::SoundPlex::SoundPlexSelector_Wave &&
                static_cast<const dtp::SoundPlex::Wave*>(value->m_plex.m_data)->m_id == 121);
        }
    }

    { // two scripts, the younger first. It gets the native type of the other, which has to be linked before
        Builder young(CHILD, 1), old(BASE, 0);
        young.part.byId(0x18, SCRIPT, BASE);
        old.part.local(0x0C, old.text("game"));
        old.part.local(0x10, old.text("base"));
        const auto table = old.functions(3);
        for (uint32_t i = 0; i < 3; ++i) old.part.local(table + i * 0x1C, old.prototype(i));
        Handlers h;
        SectionRecord record;
        CHECK(h.load(record, {young.part, old.part}));
        CHECK(h.scripts.FindScript(BASE)->nativeScriptType == &type && h.scripts.FindScript(CHILD)->nativeScriptType == &type);
    }

    // Records of values: those that are not read leave the default, damaged ones too
    for (const char* name : {"smartscript", "short smartscript", "globalparams", "inventoryitem"}) {
        if (!native) break; // used in place
        const bool isShort = name[1] == 'h', smart = isShort || name[1] == 'm', known = smart || name[0] == 'i';
        Builder of(BASE, 0), user(PARENT, 1);
        of.part.local(0x10, of.text(isShort ? name + 6 : name));
        const auto members = user.members({{DataType::NATIVE, 0, 0}});
        user.part.local(0x2C, members);
        user.part.byId(members + 8, SCRIPT, BASE);
        const auto reference = user.add({0}), record = user.add({3, 4, 0, 0, 0});
        user.part.local(members + 0x10, reference);
        user.part.local(reference, record);
        if (smart) user.part.local(record, user.add(std::vector<uint32_t>(isShort ? 9 : 10)));
        Handlers handlers;
        SectionRecord loaded;
        CHECK(handlers.load(loaded, {user.part, of.part}));
        CHECK(!!handlers.scripts.FindScript(PARENT)->blob->m_members[0].m_init == (known && !isShort));
    }

    {
        Handlers h;
        SectionRecord first, second, third;
        const auto parts = fixture();
        CHECK(h.load(first, parts));
        auto* find = &h.scripts;
        Loaded s{find->FindScript(CHILD), find->FindScript(PARENT), find->FindScript(BASE),
                 static_cast<char*>(find->GetResolveBasePointer(PARENT)), static_cast<char*>(find->GetResolveBasePointer(BASE))};
        verify(s, [](ScriptType* t) -> const ScriptTypeStreamData& { return *t->blob; });
        if (native)
            for (auto& part : parts) CHECK(!std::memcmp(find->GetResolveBasePointer(part.id), part.bytes.data(), part.bytes.size()));
#ifndef ICARUS_NATIVE_RESOURCES
        auto converted = convertScripts(first, find);
        CHECK(converted && converted->scripts.size() == 3);
        verify(s, [&](ScriptType* t) -> const ScriptTypeStreamData& {
            for (auto& e : converted->scripts) if (e.type == t) return *e.data;
            CHECK(false); return *t->blob;
        });
#endif
        // Linked by depth, although the oldest script comes last
        CHECK(type.type == s.base && s.base->nativeScriptType == &type && s.parent->nativeScriptType == &type && s.child->nativeScriptType == &type);
        CHECK(s.child->getClosestNativeAncestor() == s.base);
        Function* f = s.parent->GetVFunction(1, 0);
        CHECK(f == &s.base->blob->m_functions[0] && f->nativeFunc == callback && s.parent->GetVFunction(5, 0) == &s.parent->blob->m_functions[0]);
        f->nativeFunc(nullptr, 0, nullptr, nullptr);
        CHECK(called == 1);

        // Data outside a script or for an unknown one is ignored
        char junk[4] = {char(0xFF)};
        find->HandleResourceData(BASE, junk, 4, UINT32_MAX - 1);
        find->HandleResourceData(999, junk, 4, 0);
        CHECK(find->FindResource(999) == UINT32_MAX);

        // Another DRM shares the base and refers into it
        Builder other(OTHER, 1);
        other.part.byId(0x18, SCRIPT, BASE);
        const auto fn = other.functions(1);
        other.part.local(fn, other.prototype(0));
        const auto code = other.array(4, {uint32_t(SCMD_CALL1) << 24, 0, uint32_t(SCMD_CALL3) << 24, 0});
        other.part.cross(code + 4, 1, baseFunctions + 0x1C);
        other.part.cross(code + 12, 1, baseAbstract);
        other.part.local(fn + 0x18, code);
        CHECK(h.load(second, {other.part, makeBase()}) && !second.get(1)->fresh && find->FindScript(BASE) == s.base);
        ScriptType* o = find->FindScript(OTHER);
        auto calls = o->blob->m_functions[0].m_scriptFunc;
        CHECK(calls[1] == reinterpret_cast<uintptr_t>(&s.base->blob->m_functions[1]));
        CHECK(calls[3] == s.parent->blob->m_functions[0].m_scriptFunc[10] && o->nativeScriptType == &type);

        // A parent from a dependency needs a link to that record on x64
        Builder last(OTHER + 1, 1);
        last.part.byId(0x18, SCRIPT, BASE);
        CHECK(h.load(third, {last.part}) == !native);
        third.clear();
        CHECK(find->FindResource(OTHER + 1) == UINT32_MAX);
        third.link({&second});
        CHECK(h.load(third, {last.part}) && find->FindScript(OTHER + 1)->nativeScriptType == &type);
        third.clear();

        first.clear(); // the base is still in use by the second DRM
        CHECK(!find->FindScript(CHILD) && !find->FindScript(PARENT) && find->FindScript(BASE) == s.base);
        // On x86 this operand lies in the parent, which is gone. On x64 the converted scripts stay together.
        if (native) CHECK(reinterpret_cast<Prototype*>(calls[3])->vtIndex == 2);
        CHECK(type.type == s.base);
        second.clear();
        CHECK(!find->FindScript(BASE) && !find->FindScript(OTHER) && !type.type);
        CHECK(h.load(first, parts) && type.type == find->FindScript(BASE));
        first.clear();
    }

    // Objects keep their type until they are collected, also after the scripts were unloaded
    {
        Handlers h;
        SectionRecord record;
        CHECK(h.load(record, fixture()));
        ScriptType* base = h.scripts.FindScript(BASE);
        CHECK(base->GetRefCount() == 1);
        {
            GCPtr<ScriptObject> object(base->CreateObject());
            CHECK(base->GetRefCount() == 2);
            base->CreateObject(); // garbage
            GarbageCollector::s_instance->Collect();
            CHECK(base->GetRefCount() == 2 && h.scripts.FindScript(BASE) == base);
            record.clear();
            CHECK(!h.scripts.FindScript(BASE) && type.type == base && base->GetRefCount() == 1);
            // A new copy replaces it while the old object is alive
            CHECK(h.load(record, fixture()) && h.scripts.FindScript(BASE) != base);
            CHECK(type.type == h.scripts.FindScript(BASE));
        }
        GarbageCollector::s_instance->Collect(); // frees the old type, but not the link to the new one
        CHECK(!GarbageCollector::s_instance->NumObjects() && type.type == h.scripts.FindScript(BASE));
        record.clear();
        CHECK(!type.type);
    }

    // A DRM dropped before linking
    {
        Handlers h;
        SectionRecord record;
        bool loaded = false;
        CHECK(h.scripts.StartResource(BASE, 0, 0x50, loaded) == BASE && !loaded);
        h.scripts.ReleaseResource(BASE);
        CHECK(!h.scripts.FindScript(BASE));
        h.scripts.ReleaseResource(BASE); // unknown ids are ignored
        CHECK(h.load(record, fixture()));
    }

    refuse("header too short", [](auto& p) { p[0].bytes.resize(0x4C); p[0].fixups[0].clear(); });
    refuse("unterminated name", [](auto& p) { p[2].bytes.insert(p[2].bytes.end(), 4, 'x'); link(p[2], 0x10, uint32_t(p[2].bytes.size()) - 4); });
    refuse("name without relocation", [](auto& p) { p[2].put(0x10, 0x60); unlink(p[2], 0x10); });
    refuse("too many members", [](auto& p) { p[2].put(baseMembers - 4, 0x10000000); });
    refuse("misaligned members", [](auto& p) { link(p[2], 0x2C, baseMembers + 2); });
    refuse("too many functions", [](auto& p) { p[2].put(baseFunctions - 4, 0x09249250); });
    refuse("function past the end", [](auto& p) { link(p[2], baseVtable1 + 4, uint32_t(p[2].bytes.size()) - 0x18); });
    refuse("prototype past the end", [](auto& p) { link(p[2], baseFunctions, uint32_t(p[2].bytes.size()) - 0x18); });
    refuse("too many vtables", [](auto& p) { p[2].put(0x3C, 0xFFFF); });
    refuse("missing vtables", [](auto& p) { unlink(p[2], 0x44); });
    refuse("missing state functions", [](auto& p) { unlink(p[2], 0x40); });
    refuse("too many state functions", [](auto& p) { p[2].put(0x3C, 2 | 255 << 16); });
    refuse("state function past the end", [](auto& p) { link(p[2], baseStates + 4, uint32_t(p[2].bytes.size()) - 0x18); });
    refuse("vtable past the end", [](auto& p) { p[2].put(baseVtable1, 0xFFFF); });
    refuse("too many imports", [](auto& p) { p[1].put(parentImports - 4, 0x40000000); });
    refuse("unterminated string", [](auto& p) { p[1].bytes.insert(p[1].bytes.end(), 4, 'x'); link(p[1], parentMembers + 0x10, uint32_t(p[1].bytes.size()) - 4); });
    refuse("initial value without relocation", [](auto& p) { p[1].put(parentMembers + 0x24, 0x50); unlink(p[1], parentMembers + 0x24); });
    refuse("subtype past the end", [](auto& p) { link(p[1], parentCompound + 4, uint32_t(p[1].bytes.size()) - 8); });
    refuse("code past the end", [](auto& p) { p[1].put(parentCode - 4, 0x40000000); });
    refuse("missing operand", [](auto& p) { p[1].put(parentCode + 22 * 4, uint32_t(SCMD_CALL2) << 24); });
    refuse("function operand without relocation", [](auto& p) {
        p[1].put(parentCode + 18 * 4, uint32_t(SCMD_CALL1) << 24);
        p[1].put(parentCode + 19 * 4, 0x100);
    });
    refuse("parent of a call is not a vtable", [](auto& p) {
        auto& f = p[1].fixups[1];
        for (size_t i = 0; i < f.size(); i += 2)
            if ((f[i] >> 14 | (f[i + 1] & 63) << 18) == parentCode / 4 + 9) f[i + 1] += 4 << 6;
    });
    refuse("type operand is a payload address", [](auto& p) { link(p[1], parentCode + 14 * 4, 0); });
    refuse("copied type is a payload address", [](auto& p) { link(p[1], parentCode + 16 * 4, 0); });
    refuse("copied type without relocation", [](auto& p) { unlink(p[1], parentCode + 16 * 4); p[1].put(parentCode + 16 * 4, 0x100); });
    refuse("parent is a payload address", [](auto& p) { link(p[0], 0x18, 0); });
    refuse("own ancestor", [](auto& p) { p[2].byId(0x18, SCRIPT, CHILD); });

    std::printf("%zu-bit script conversion passed\n", sizeof(void*) * 8);
}
