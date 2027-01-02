#include "render.h"
#include "cdcFile/FileHelpers.h"
#include "cdcNative/game/NsInstance.h"
#include "cdcResource/DTPDataSection.h"
#include "cdcResource/GenericSection.h"
#include "cdcScript/GarbageCollector.h"
#include "cdcScript/NativeInit.h"
#include "cdcScript/ScriptExec.h"
#include "cdcScript/ScriptStorage.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/InstanceManager.h"
#include "cdcWorld/Intro.h"
#include "cdcWorld/stream.h"
#include "cdcWorld/StreamUnit.h"
#include "game/DX3Player.h"
#include "game/Weapon/WeaponKinds.h"
#include "game/GameState.h"
#include "game/ObjectiveManager.h"
#include "game/dtp/objecttypes/globalplayerinfo.h"
#include "game/dtp/objecttypes/playerintro.h"
#include "game/ui/ObjectivesView.h"
#include "game/ui/MissionsData.h"
#include "game/script/game/NativeMethods.h"
#include "game/LightAnimation.h"
#include "cdc/dtp/unitdata.h"
#include "game/script/game/NsScenario.h"
#include "cdcSound/SoundGroups.h"
#include <algorithm>
#include <string>

// Script methods that need the player, run on the engine's objectives and missions. There is no
// level here, so nothing is found in it.
std::vector<uint32_t> objectiveDatabase;
GlobalPlayerInfo* globalPlayerInfo;
char* cdc::FSHelper_ReadFile(const char*) { return nullptr; }
const char* localstr_get(uint32_t) { return nullptr; }
Instance* Instance::Find(uint32_t) { return nullptr; }
std::vector<Instance*> InstanceManager::s_instances;
dtp::Intro* IntroManager::FindIntroUniqueID(int32_t, int32_t*) { return nullptr; }
static StreamUnit* lightUnit;
StreamUnit* STREAM_GetStreamUnitWithID(int32_t id) { return id == 114 ? lightUnit : nullptr; }
void ScenarioRefGet(void*, int32_t, DataValue*, void*) { std::abort(); } // see level.cpp
UserDataComponent* UserDataComponent::CreateIfNeeded(Instance*) { std::abort(); }

static std::string gameCalls; // see gamevalues.cpp for what they do
static ScriptObject* gameGlobals;
void MOVEMENT_Fall(Instance*, bool) {}
void GAME_SetControls(const PlayerControls&) {}
EnergyValues PLAYER_GetEnergyValues() { return {}; }
void PLAYER_SetFailure(const AugmentationFailure&) {}
void GAME_HideHud() { gameCalls += "hide "; }
void GAME_ShowHud() { gameCalls += "show "; }
void GAME_ChangeLevel(const LevelChange& to) { gameCalls += "level" + std::to_string(to.unit) + ":" + std::to_string(to.spawnPoint) + " "; }
void GAME_Fade(bool black, float seconds) { gameCalls += (black ? "black" : "clear") + std::to_string(int(seconds * 1000 + .5f)) + " "; }
void GAME_RequestCheckpoint() { gameCalls += "checkpoint "; }
static bool streamLoads;
bool STREAM_IsLoading() { return streamLoads; }
bool GAME_IsFading() { return gameCalls.empty(); }
ScriptObject* GAME_GetGlobals() { return gameGlobals; }

static std::string lightCalls;
void LIGHT_Do(uint32_t instance, LightCommand command, const dtp::LightAnimations* animations) {
    lightCalls += std::to_string(instance) + ":" + std::to_string(int(command)) + (animations ? ":" + std::to_string(animations->colors) : "") + " ";
}

static float roomLevel;
void cdc::SOUND_SetReverb(const AudioReverb& reverb) { roomLevel = reverb.room; }

static std::string sequencerCalls;
void SEQUENCER_Start(uint32_t id) { sequencerCalls += "start" + std::to_string(id) + " "; }
void SEQUENCER_Stop(uint32_t id) { sequencerCalls += "stop" + std::to_string(id) + " "; }
void SEQUENCER_Pause(uint32_t id, bool paused) { sequencerCalls += (paused ? "pause" : "resume") + std::to_string(id) + " "; }
void SEQUENCER_SendSymbol(uint32_t id, uint16_t symbol) { sequencerCalls += "send" + std::to_string(id) + ":" + std::to_string(symbol) + " "; }
bool SEQUENCER_IsPlaying(uint32_t id) { return id == 6; }
static std::string briefingCalls;
uint16_t TALK_Symbol(uint32_t id) { return uint16_t(id + 1); }
void TALK_Start(uint32_t id) { briefingCalls += "talk" + std::to_string(id) + " "; }
void BRIEFING_Play(uint32_t id) { briefingCalls += "play" + std::to_string(id) + " "; }
void BRIEFING_Stop(uint32_t id) { briefingCalls += "stop" + std::to_string(id) + " "; }
void BRIEFING_OfferNext() { briefingCalls += "offer "; }
bool BRIEFING_IsPlaying(uint32_t id) { return id == 7; }
bool BRIEFING_IsAnyPlaying() { return true; }
bool BRIEFING_WasHeard(uint32_t id) { return id == 8; }

enum : uint32_t { MAIN = 1, SIDE = 2, FIRST = 3, SECOND = 4, SIDEFIRST = 5, LOCATED = 6, SIDESECOND = 7, MISSING = 99 };

static Part objective(uint32_t id, uint32_t mission,bool secondary=false) {
    Part part{7, id, std::vector<char>(0x34)};
    part.put(0x08, mission);
    part.bytes[5]=char(secondary);
    return part;
}

// With a group of no locators and one of two, the second of which is shown at first
static Part located(uint32_t id, uint32_t mission) {
    Part part = objective(id, mission);
    part.bytes.resize(0x34 + 2 * 0x18 + 2 * 8);
    part.put(0x2C, 2);
    part.local(0x30, 0x34);
    part.put(0x34 + 0x18 + 0x10, 2);
    part.local(0x34 + 0x18 + 0x14, 0x64);
    part.bytes[0x64 + 8 + 4] = 1;
    return part;
}

static Part mission(uint32_t id, uint8_t flags) {
    Part part{7, id, std::vector<char>(8)};
    part.bytes[4] = char(flags);
    return part;
}

// Augmentations. Each node has the cost of the augmentation or upgrade, its id is the one of the augmentation plus its index
struct Node { bool upgrade; uint32_t cost; };
static void augmentation(std::vector<Part>& parts, uint32_t id, const std::vector<Node>& nodes, const std::vector<std::pair<uint32_t, uint32_t>>& links) {
    const auto at = uint32_t(0x10 + nodes.size() * 0x5C);
    Part part{7, id, std::vector<char>(at + links.size() * 8)};
    part.put(0, uint32_t(nodes.size())), part.put(8, uint32_t(links.size()));
    part.local(4, 0x10), part.local(0xC, at);
    for (uint32_t i = 0; i < nodes.size(); ++i) {
        const uint32_t node = 0x10 + i * 0x5C;
        part.put(node + 8, nodes[i].upgrade);
        part.put(node + 0x10, nodes[i].upgrade ? id + 1 + i : 3);
        if (!nodes[i].upgrade) { part.put(node + 0x18, nodes[i].cost); continue; }
        Part upgrade{7, id + 1 + i, std::vector<char>(8)};
        upgrade.put(0, nodes[i].cost);
        parts.push_back(upgrade);
    }
    for (uint32_t i = 0; i < links.size(); ++i) part.put(at + i * 8, links[i].first), part.put(at + i * 8 + 4, links[i].second);
    parts.push_back(part);
}

void SMART_ReturnFloat(void*, int32_t, DataValue*, void*) {}

int main() {
    GarbageCollector::Create();
    const auto methods = GetPlayerMethods();
    auto call = [&](const char* type, int32_t index, uint32_t id) {
        uint8_t value[2 * 4 * slotScale]{}, result[8];
        std::memcpy(value + 4 * slotScale, &id, 4);
        std::memset(result, 9, sizeof result);
        for (auto& method : methods)
            if (!std::strcmp(method.type, type) && method.index == index) {
                method.function(value, 0, nullptr, result);
                return int(result[0]);
            }
        std::abort();
    };
    auto state = [&](const char* type, uint32_t id) { // the only one that is reported
        const int first = type[0] == 'o' ? 8 : 2, count = type[0] == 'o' ? 6 : 5;
        int found = -1;
        for (int i = 0; i < count; ++i) {
            const int is = call(type, first + i, id);
            CHECK(is == 0 || is == 1);
            if (is) { CHECK(found == -1); found = i; }
        }
        return found;
    };
    auto run = [&](const char* type, int32_t index, std::vector<uint32_t> words, void* result = nullptr) {
        uint8_t value[4 * 4 * slotScale]{};
        for (uint32_t i = 0; i < words.size(); ++i) std::memcpy(value + i * 4 * slotScale, &words[i], 4);
        for (auto& method : methods)
            if (!std::strcmp(method.type, type) && method.index == index)
                return method.function(value, 0, nullptr, result);
        std::abort();
    };
    // What does not exist is left out, or nothing is there
    GCObject* object = nullptr;
    run("globalsref", 0, {1}, &object);
    CHECK(!object);
    {
        uint8_t unit[12 * slotScale]{}, spawnPoint[8 * slotScale]{}, chapter[4 * slotScale]{};
        const uint32_t words[] = {0xBEBE000E, 0x41B};
        std::memcpy(unit, &words[0], 4), std::memcpy(spawnPoint, &words[1], 4);
        auto change = [&](int32_t index, std::vector<void*> values) {
            std::vector<DataValue> args(values.size());
            for (size_t i = 0; i < values.size(); ++i) args[i].nativeValue = values[i];
            for (auto& method : GetGameMethods())
                if (method.index == index) method.function(nullptr, int32_t(args.size()), args.data(), nullptr);
            return std::exchange(gameCalls, {});
        };
        auto fade = [&](int32_t index, DataValue a, int32_t b = 0) {
            DataValue args[2]{a};
            args[1].intValue = b;
            for (auto& method : methods)
                if (!std::strcmp(method.type, "globaleffect") && method.index == index) method.function(nullptr, 2, args, nullptr);
            return std::exchange(gameCalls, {});
        };
        DataValue frames{}, seconds{}, slot{};
        frames.intValue = 45, seconds.floatValue = 1.5f, slot.intValue = 10;
        CHECK(fade(1, seconds) == "black1500 " && fade(2, seconds) == "clear1500 " && fade(4, frames) == "black1500 " && fade(5, frames) == "clear1500 ");
        CHECK(fade(3, slot, 30) == "clear1000 " && fade(3, slot, -30) == "black1000 " && fade(3, frames, 30).empty());
        CHECK(call("globaleffect", 0, 0) == 0);
        gameCalls = "no fade";
        CHECK(call("globaleffect", 0, 0) == 1);
        gameCalls.clear();
        CHECK(change(35, {nullptr}) == "hide " && change(34, {nullptr}) == "show ");
        CHECK(change(31, {}) == "checkpoint " && change(32, {}) == "checkpoint " && change(33, {}).empty());
        CHECK(change(44, {unit, nullptr, chapter}) == "level14:0 ");
        CHECK(change(45, {unit, spawnPoint, nullptr, chapter}) == "level14:1051 ");
        CHECK(change(46, {unit, spawnPoint}) == "level14:1051 ");
    }
    for (bool loads : {true, false}) {
        streamLoads = loads;
        for (auto& method : GetGameMethods()) {
            uint8_t result = 9;
            if (method.index == 43) { method.function(nullptr, 0, nullptr, &result); CHECK(result == loads); }
        }
    }
    { // whether two actions are the same
        NativeAction crouch{"crouch"}, again{"crouch"}, jump{"jump"}, unnamed{}, another{};
        NativeActionInit inits[] = {{&crouch}, {&again}, {&jump}, {&unnamed}, {&another}};
        auto same = [&](const NativeActionInit* a, const NativeActionInit* b) {
            uint8_t left[3 * 4 * slotScale]{}, right[3 * 4 * slotScale]{}, result = 9;
            std::memcpy(left, &a, sizeof a), std::memcpy(right, &b, sizeof b);
            DataValue args[1]{};
            args[0].nativeValue = right;
            for (auto& method : methods)
                if (!std::strcmp(method.type, "action") && method.index == 0) method.function(left, 1, args, &result);
            CHECK(result <= 1);
            return result == 1;
        };
        CHECK(same(&inits[0], &inits[0]) && same(&inits[0], &inits[1]) && !same(&inits[0], &inits[2]) && same(nullptr, nullptr) && !same(&inits[0], nullptr));
        CHECK(same(&inits[3], &inits[3]) && !same(&inits[3], &inits[4]));
        const uint8_t more[] = {7, 200};
        NativeAction takedown{"takedown", 0, 3, 2, more};
        NativeActionInit init{&takedown}, empty{};
        auto is = [&](const NativeActionInit* action, int32_t kind) {
            uint8_t value[3 * 4 * slotScale]{}, result = 9;
            std::memcpy(value, &action, sizeof action);
            DataValue args[1]{};
            args[0].intValue = kind;
            for (auto& method : methods)
                if (!std::strcmp(method.type, "action") && method.index == 1) method.function(value, 1, args, &result);
            CHECK(result <= 1);
            return result == 1;
        };
        CHECK(is(&init, 3) && is(&init, 7) && is(&init, 200) && !is(&init, 2) && !is(&init, 259) && !is(&init, -56));
        CHECK(!is(&empty, 0) && !is(nullptr, 0));
    }
    { // sound groups: 0 with 1 to 8 in it, and one preset
        std::vector<uint32_t> info(0x40 / 4), groups(9 * 0x9C / 4), defaults{1, 1, 2, 2, 3, 2, 3, 4, 4, 4, 0, 0, 0}, presets(15);
        const float one = 1, room = -750;
        for (uint32_t i = 0; i < 9; i++) {
            std::memcpy(&groups[i * 39 + 5], &one, 4), std::memcpy(&groups[i * 39 + 8], &one, 4);
            groups[i * 39 + 28] = i ? 0 : UINT32_MAX;
        }
        std::memcpy(&presets[1], &room, 4);
        if (sizeof(void*) == 4) { // elsewhere this needs a record, see sound.cpp
            info[1] = 9, info[2] = uint32_t(uintptr_t(groups.data())), info[11] = uint32_t(uintptr_t(defaults.data()));
            info[14] = 1, info[15] = uint32_t(uintptr_t(presets.data()));
            CHECK(gSoundGroups.Load(nullptr, uintptr_t(info.data())));
            auto fade = [&](int32_t index, uint32_t group, float to, float seconds) {
                uint8_t value[slotScale * 4]{};
                std::memcpy(value, &group, 4);
                DataValue args[2]{};
                args[0].floatValue = to, args[1].floatValue = seconds;
                for (auto& method : methods)
                    if (!std::strcmp(method.type, "soundgroup") && method.index == index) method.function(value, 2, args, nullptr);
                gSoundGroups.Update(1);
            };
            fade(1, 5, .5f, 2); CHECK(gSoundGroups.Get(5, SoundGroups::kVolume) == .75f);
            fade(1, 5, .5f, 0), fade(4, 5, -.25f, 0); CHECK(gSoundGroups.Get(5, SoundGroups::kVolume) == .25f);
            fade(2, 6, 3, 0), fade(5, 6, 1, 0); CHECK(gSoundGroups.Get(6, SoundGroups::kPitch) == 4);
            fade(3, 6, 500, 0), fade(6, 6, 100, 0); CHECK(gSoundGroups.Get(6, SoundGroups::kFilter) == 600);
            fade(8, 6, .1f, 0); CHECK(gSoundGroups.Get(6, SoundGroups::kReverb) == .1f);
            fade(1, 99, 0, 0);
            DataValue yes[1]{};
            uint8_t value[slotScale * 4]{7};
            for (bool pause : {true, false}) {
                yes[0].intValue = pause;
                for (auto& method : methods)
                    if (!std::strcmp(method.type, "soundgroup") && method.index == 7) method.function(value, 1, yes, nullptr);
                CHECK(gSoundGroups.Total(7).flags == uint32_t(pause));
            }
            float volume = 9;
            value[0] = 5;
            for (auto& method : methods)
                if (!std::strcmp(method.type, "soundgroup") && method.index == 9) method.function(value, 0, nullptr, &volume);
            CHECK(volume == .25f);
            run("reverbpreset", 1, {0}); CHECK(roomLevel == -750);
            run("reverbpreset", 1, {1}); CHECK(roomLevel == -750); // there is none
            gSoundGroups.Clear();
        }
        const float other[15] {0, -300};
        for (const float* words : {other, static_cast<const float*>(nullptr)}) {
            uint8_t value[slotScale * 4]{};
            std::memcpy(value, &words, sizeof words);
            for (auto& method : methods)
                if (!std::strcmp(method.type, "reverb") && method.index == 1) method.function(value, 0, nullptr, nullptr);
            CHECK(roomLevel == -300);
        }
    }
    CHECK(call("sequencergraph", 4, 0) == 0);
    CHECK(call("briefing", 4, 6) == 0 && call("briefing", 4, 7) == 1 && call("briefing", 5, 0) == 1 && call("briefing", 6, 7) == 0 && call("briefing", 6, 8) == 1);
    for (int32_t i : {1, 2, 7}) run("briefing", i, {0, 7});
    for (int32_t i : {2, 7}) run("briefing", i, {0, UINT32_MAX}); // none
    CHECK(briefingCalls == "offer play7 stop7 ");
    briefingCalls.clear();
    { // the value keeps the address of its record
        const uint32_t target[] = {501, 3};
        const NativeConversationInit talk{NativeConversationInit::INSTANCE, target}, line{NativeConversationInit::LINE, target}, empty{NativeConversationInit::INSTANCE, nullptr};
        for (const NativeConversationInit* init : {&talk, &line, &empty, static_cast<const NativeConversationInit*>(nullptr)}) {
            uint8_t value[2 * 4 * slotScale]{};
            std::memcpy(value, &init, sizeof init);
            for (auto& method : methods)
                if (!std::strcmp(method.type, "conversation") && method.index == 1) method.function(value, 0, nullptr, nullptr);
        }
        CHECK(briefingCalls == "talk501 "); // a line is not implemented, and nothing is done without data
        for (const NativeConversationInit* init : {&line, &talk, &empty, static_cast<const NativeConversationInit*>(nullptr)}) {
            uint8_t value[2 * 4 * slotScale]{};
            uint32_t person = 9;
            std::memcpy(value, &init, sizeof init);
            for (auto& method : methods)
                if (!std::strcmp(method.type, "conversation") && method.index == 3) method.function(value, 0, nullptr, &person);
            CHECK(person == (init == &line ? 501u : 0u));
            uint16_t symbol[2] {9, 9};
            for (auto& method : methods)
                if (!std::strcmp(method.type, "conversation") && method.index == 2) method.function(value, 0, nullptr, symbol);
            CHECK(symbol[0] == (init == &talk ? 502u : 0u) && symbol[1] == 9);
        }
        for (int32_t index : {6, 7}) { // of a level that is not there
            float number = 9;
            uint32_t unit = 14;
            for (auto& method : methods)
                if (!std::strcmp(method.type, "unitref") && method.index == index) method.function(&unit, 0, nullptr, &number);
            CHECK(number == (index == 7 ? 0.5f : 0.f));
        }
    }
    { // lights, alone and in groups
        uint32_t record[13] {77};
        record[11] = 0x358;
        const uint32_t* records[] {record, nullptr};
        for (const uint32_t* address : records)
            for (auto& method : methods) {
                uint8_t value[slotScale * 24]{};
                std::memcpy(value, &address, sizeof address);
                if (!std::strcmp(method.type, "deferredlight")) method.function(value, 0, nullptr, nullptr);
            }
        CHECK(lightCalls == "77:0:856 77:1:856 77:2:856 77:3:856 77:4:856 77:5:856 ");
        lightCalls.clear();

        const uint32_t ids[] {501, 502}, parts[] {9, 9};
        const dtp::UnitData::LightGroup groups[] {{0, nullptr, 1, parts}, {2, ids, 0, nullptr}};
        dtp::LightAnimations animations[2] {};
        animations[1].colors = 5;
        dtp::UnitData::PostProcessing post {};
        post.numLightGroups = post.numLightAnimations = 2, post.lightGroups = groups, post.lightAnimations = animations;
        dtp::UnitData data {};
        data.postprocessing = &post;
        Level level {};
        level.unitData = &data;
        auto unit = std::make_unique<StreamUnit>();
        unit->used = StreamUnit::Loaded, unit->level = &level;
        lightUnit = unit.get();
        auto group = [&](int32_t method, uint32_t id, uint32_t index, std::vector<uint32_t> animation) {
            uint8_t value[2 * 4 * slotScale]{}, given[2 * 4 * slotScale]{};
            std::memcpy(value, &id, 4), std::memcpy(value + 4 * slotScale, &index, 4);
            DataValue args[1]{};
            if (!animation.empty()) std::memcpy(given, &animation[0], 4), std::memcpy(given + 4 * slotScale, &animation[1], 4), args[0].nativeValue = given;
            for (auto& entry : methods)
                if (!std::strcmp(entry.type, "deferredobjgroup") && entry.index == method) entry.function(value, 1, args, nullptr);
            return std::exchange(lightCalls, {});
        };
        for (int32_t i : {0, 1, 3, 4}) CHECK(group(i, 114, 1, {}) == "501:" + std::to_string(i) + " 502:" + std::to_string(i) + " ");
        CHECK(group(2, 114, 1, {114, 1}) == "501:2:5 502:2:5 " && group(5, 114, 1, {114, 0}) == "501:5:0 502:5:0 ");
        for (int32_t i : {2, 5}) CHECK(group(i, 114, 1, {}).empty() && group(i, 114, 1, {114, 2}).empty() && group(i, 114, 1, {7, 0}).empty());
        CHECK(group(0, 114, 0, {}).empty() && group(0, 114, 2, {}).empty() && group(0, 114, UINT32_MAX, {}).empty() && group(0, 7, 1, {}).empty());
        post.numLightGroups = 0; CHECK(group(0, 114, 1, {}).empty());
        data.postprocessing = nullptr; CHECK(group(0, 114, 1, {}).empty());
        level.unitData = nullptr; CHECK(group(0, 114, 1, {}).empty());
        unit->level = nullptr; CHECK(group(0, 114, 1, {}).empty());
        lightUnit = nullptr;
    }
    run("instanceref", 3, {5});

    for (int32_t i : {1, 2, 5, 6}) run("sequencergraph", i, {0, 6});
    CHECK(call("sequencergraph", 4, 6) == 1);
    auto withArgument = [&](int32_t index, void* argument, void* result) {
        uint8_t value[2 * 4 * slotScale]{};
        value[4 * slotScale] = 6;
        DataValue args[1]{};
        args[0].nativeValue = argument;
        for (auto& method : methods)
            if (!std::strcmp(method.type, "sequencergraph") && method.index == index) method.function(value, 1, args, result);
    };
    uint16_t symbol = 0x1234;
    withArgument(3, &symbol, nullptr), withArgument(3, nullptr, nullptr);
    CHECK(sequencerCalls == "start6 stop6 pause6 resume6 send6:4660 ");
    uint8_t other[2 * 4 * slotScale]{}, same = 9;
    withArgument(0, nullptr, &same);
    CHECK(same == 9);
    withArgument(0, other, &same);
    CHECK(same == 0);
    other[4 * slotScale] = 6;
    withArgument(0, other, &same);
    CHECK(same == 1);

    // Without a player
    run("objectivescriptablelocator", 2, {0, 1, 0, LOCATED});
    CHECK(call("playerref", 3, 0) == 0 && call("playerref", 2, 0) == 1);
    auto wait = [&] {
        for (auto& method : methods)
            if (!std::strcmp(method.type, "playerref") && method.index == 4) {
                std::unique_ptr<NativeSequence> sequence;
                method.function(nullptr, 0, nullptr, &sequence);
                return sequence;
            }
        std::abort();
    }();
    CHECK(wait && wait->IsActive());
    CHECK(call("objective", 9, FIRST) == 0 && call("objective", 8, FIRST) == 1);
    call("objective", 2, FIRST);

    GenericSection generic;
    DTPDataSection dtpHandler;
    ResolveSection* handlers[16] = {};
    handlers[0] = &generic;
    handlers[7] = &dtpHandler;
    setupDX3PlayerDelegate();
    PlayerPair::init();
    CHECK(call("playerref", 3, 0) == 0 && wait->IsActive());
    {
        Instance* somewhere = reinterpret_cast<Instance*>(&generic); // only compared with null
        auto*& instance = PlayerPair::s_pair->getPlayer()->instance;
        instance = somewhere;
        CHECK(!wait->IsActive());
        instance = nullptr;
    }
    { // augmentations and the equipment of a new player
        enum : uint32_t { FREE = 100, BOUGHT = 200, ROOTLESS = 300, ABSENT = 400 };
        std::vector<Part> parts;
        // 1 is free, 2 is not, 3 is free after 2, 4 needs 1 and 2, 5 has no way to it, 6 and 7 need each other
        augmentation(parts, FREE, {{false, 0}, {true, 0}, {true, 9}, {true, 0}, {true, 9}, {true, 9}, {true, 0}, {true, 0}},
            {{0, 1}, {1, 2}, {2, 3}, {1, 4}, {2, 4}, {6, 7}, {7, 6}, {0, 50}, {50, 2}});
        augmentation(parts, BOUGHT, {{false, 500}, {true, 0}, {true, 9}, {true, 9}}, {{0, 1}, {1, 2}, {2, 3}});
        augmentation(parts, ROOTLESS, {{true, 0}}, {});
        SectionRecord record;
        auto file = build(parts);
        drm::Plan plan;
        CHECK(drm::decode(file.data(), file.size(), plan));
        CHECK(record.load<storage>(plan, file.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));

        auto is = [&](int32_t method, uint32_t augmentation, uint32_t upgrade) {
            uint8_t result = 7;
            run("augmentationupgrade", method, {augmentation, upgrade, 0xFFFFFFFF}, &result);
            CHECK(result < 2);
            return result == 1;
        };
        auto& player = *PlayerPair::s_pair->getPlayer();
        player.GiveEquipment(nullptr); // without global data
        CHECK(player.hasEquipment && !player.augmentations.NumUpgrades() && !is(1, 0, 1) && !is(2, 0, 1));

        uint32_t ids[] = {FREE, BOUGHT, ROOTLESS, ABSENT};
        UpgradeInfo info{4, ids, 0, nullptr};
        GlobalPlayerInfo global{};
        global.upgradeInfo = &info;
        globalPlayerInfo = &global;
        player.GiveEquipment(nullptr);
        CHECK(player.augmentations.NumUpgrades() == 1 && is(1, 0, 1) && !is(1, 0, 2) && !is(1, 1, 1)); // only what is free
        CHECK(is(2, 0, 2) && !is(2, 0, 1) && !is(2, 0, 3) && !is(2, 0, 4) && !is(2, 0, 5) && !is(2, 0, 6));
        CHECK(!is(2, 1, 1)); // the augmentation itself is missing
        for (auto [a, u] : std::vector<std::pair<uint32_t, uint32_t>>{{0, 0}, {0, 8}, {2, 0}, {3, 0}, {4, 0}, {0xFFFFFFFF, 0xFFFFFFFF}, {0, 0xFFFFFFFF}}) {
            run("augmentationupgrade", 3, {a, u, 0xFFFFFFFF});
            CHECK((a == 2 && !u) == is(1, a, u) && !is(2, a, u)); // the third has no beginning, but retail installs it
        }
        player.TakeEquipment();
        CHECK(!player.hasEquipment && !is(1, 0, 1));
        player.GiveEquipment(nullptr);
        run("augmentationupgrade", 3, {0, 4, 0xFFFFFFFF}); // needs 2
        CHECK(!is(1, 0, 4));
        run("augmentationupgrade", 3, {0, 2, 0xFFFFFFFF}); // brings 3
        CHECK(is(1, 0, 2) && is(1, 0, 3) && !is(1, 0, 4) && is(2, 0, 4));

        // The order of the upgrades does not matter. The one that does not exist is left out
        uint32_t upgrades[] = {3, 2, 9};
        dtp::InitialAugmentation start{1, 3, upgrades};
        dtp::InitialItem items[2]{};
        items[0].pickup = 0x5FB, items[0].count = 1;
        items[1].pickup = 0x5FC, items[1].count = 20;
        dtp::IntroDataPlayer intro{};
        intro.type = dtp::IntroDataPlayer::kType;
        intro.numItems = 2, intro.items = items;
        intro.numAugmentations = 1, intro.augmentations = &start;
        player.TakeEquipment();
        player.GiveEquipment(&intro);
        CHECK(player.augmentations.NumUpgrades() == 4 && is(1, 1, 1) && is(1, 1, 2) && is(1, 1, 3) && is(1, 0, 1));
        CHECK(player.pickups.Count(0x5FB) == 1 && player.pickups.Count(0x5FC) == 20 && !player.pickups.Count(5));
        CHECK(player.weaponPickup == 0x5FB && player.weapon.drawn && !player.weapon.IsLoaded()); // the first item is the primary weapon
        player.TakeEquipment();
        CHECK(!player.pickups.Count(0x5FC) && !player.weaponPickup && !player.weapon.drawn);

        // A rifle that is put away, as in New Game
        items[0].pickup = 10569, items[0].isCustom = 1, items[0].loaded = 20;
        for (uint32_t flags : {9u, 2u, 8u}) {
            intro.flags = flags;
            player.GiveEquipment(&intro);
            CHECK(player.CarriedWeapon() && player.CarriedWeapon()->ammo == 8562 && player.weapon.Loaded() == 20 && player.weapon.drawn == (flags == 8));
            player.TakeEquipment();
        }
        intro.flags = 0, intro.primaryWeapon = ~0u; // in the pockets
        player.GiveEquipment(&intro);
        CHECK(player.weaponPickup == 10569 && !player.weapon.drawn);
        player.pickups.Remove(10569, 1), player.pickups.Add(1531, 1); // another weapon starts anew
        CHECK(player.CarriedWeapon() == WEAPON_FindKind(1531) && player.weaponPickup == 1531 && !player.weapon.IsLoaded());
        player.TakeEquipment();
        globalPlayerInfo = nullptr;
    }
    {
        SectionRecord record;
        Part saves = objective(SECOND, MAIN);
        saves.bytes[4] = 1; // when it ends
        auto file = build({mission(MAIN, 0), mission(SIDE, 1), objective(FIRST, MAIN), saves, objective(SIDEFIRST, SIDE), objective(SIDESECOND,SIDE,true), located(LOCATED, SIDE)});
        drm::Plan plan;
        CHECK(drm::decode(file.data(), file.size(), plan));
        CHECK(record.load<storage>(plan, file.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));

        CHECK(state("objective", FIRST) == 0 && state("mission", MAIN) == 0);
        auto& journal=*PlayerPair::s_pair->getPlayer()->objectiveManager;
        CHECK(icarus::ui::listedMissions(journal,false).empty()&&icarus::ui::listedMissions(journal,true).empty());
        icarus::ui::MissionsData feed;std::string feedError;CHECK(icarus::ui::collectMissionsData(journal,feed,feedError)&&feed.missions.empty()&&!feed.hasCompleted);
        call("objective", 2, FIRST); // starts the mission too
        CHECK(state("objective", FIRST) == 1 && state("mission", MAIN) == 1 && state("objective", SECOND) == 0);
        CHECK(icarus::ui::listedMissions(journal,false).size()==1&&icarus::ui::listedMissions(journal,false)[0]->m_dtpIndex==MAIN);
        auto* activeMain=journal.getMission(MAIN);CHECK(activeMain);activeMain->m_active=true;activeMain->m_missionIndex=4;activeMain->m_dword18=9;
        CHECK(icarus::ui::collectMissionsData(journal,feed,feedError)&&feed.missions.size()==1&&!feed.hasCompleted);
        CHECK(feed.missions[0].id==MAIN&&feed.missions[0].index==4&&feed.missions[0].category==1&&feed.missions[0].contentState==9&&feed.missions[0].state==6);
        CHECK(feed.missions[0].objectives.size()==1&&feed.missions[0].objectives[0].id==FIRST&&feed.missions[0].objectives[0].category==1&&feed.missions[0].objectives[0].state==1);
        activeMain->m_active=false;activeMain->m_dword18=1;
        call("objective", 4, FIRST);
        CHECK(state("objective", FIRST) == 3 && state("mission", MAIN) == 1); // the second one is open
        call("objective", 2, FIRST);
        CHECK(state("objective", FIRST) == 3); // completed ones do not start again
        call("objective", 3, FIRST);
        CHECK(state("objective", FIRST) == 3);
        call("objective", 7, FIRST); // unless forced
        CHECK(state("objective", FIRST) == 2);
        gameCalls.clear();
        objectiveDatabase = {FIRST, SECOND, SIDEFIRST, SIDESECOND, LOCATED};
        const auto before = journal.save(); // for a checkpoint
        call("objective", 4, SECOND);
        CHECK(std::exchange(gameCalls, {}) == "checkpoint ");
        call("objective", 2, SIDEFIRST);
        run("objectivescriptablelocator", 2, {0, 1, 0, LOCATED}), run("objectivescriptablelocator", 3, {0, 1, 1, LOCATED});
        CHECK(state("mission", SIDE) == 1 && journal.m_inProgress.size() == 1);
        for (int i = 0; i < 2; ++i) {
            journal.restore(before);
            CHECK(state("objective", FIRST) == 2 && state("objective", SECOND) == 0 && state("mission", MAIN) == 1);
            CHECK(state("mission", SIDE) == 0 && state("objective", SIDEFIRST) == 0 && journal.m_inProgress.empty());
            CHECK(!journal.getObjective(LOCATED)->isLocatorActive(1, 0) && journal.getObjective(LOCATED)->isLocatorActive(1, 1));
        }
        CHECK(gameCalls.empty());
        objectiveDatabase.clear();
        call("objective", 4, SECOND);
        CHECK(state("objective", SECOND) == 3 && state("mission", MAIN) == 3);
        CHECK(icarus::ui::listedMissions(journal,false).empty()&&icarus::ui::listedMissions(journal,true).size()==1);

        call("mission", 8, SIDE);
        call("objective", 2, SIDEFIRST);
        call("objective", 2, SIDESECOND);
        CHECK(state("mission", SIDE) == 1 && state("objective", SIDEFIRST) == 1);
        auto* activeSide=journal.getMission(SIDE);CHECK(activeSide);activeSide->m_active=true;
        CHECK(icarus::ui::collectMissionsData(journal,feed,feedError)&&feed.hasCompleted&&feed.missions.size()==2);
        auto sideRow=std::find_if(feed.missions.begin(),feed.missions.end(),[](const auto& row){return row.id==SIDE;});
        CHECK(sideRow!=feed.missions.end()&&sideRow->category==2&&sideRow->state==6&&sideRow->objectives.size()==2);
        CHECK(sideRow->objectives[0].category==1&&sideRow->objectives[1].category==2&&sideRow->objectives[1].optional==false);
        activeSide->m_active=false;
        call("mission", 9, SIDE); // forced, also with an open objective
        CHECK(state("mission", SIDE) == 3 && state("objective", SIDEFIRST) == 1);
        call("mission", 10, SIDE);
        CHECK(state("mission", SIDE) == 4);
        call("mission", 12, SIDE); // cancels its objectives
        CHECK(state("mission", SIDE) == 2 && state("objective", SIDEFIRST) == 2);
        call("mission", 11, SIDE);
        CHECK(state("mission", SIDE) == -1); // deleted
        CHECK(icarus::ui::listedMissions(journal,true).size()==1); // deleted and unassigned missions never appear
        call("objective", 6, SIDEFIRST);
        CHECK(state("objective", SIDEFIRST) == 2);

        // Locators
        auto& objectives = *PlayerPair::s_pair->getPlayer()->objectiveManager;
        auto shown = [&](uint32_t group, uint32_t index) { return objectives.getOrCreateObjective(LOCATED)->isLocatorActive(group, index); };
        auto locator = [&](bool show, uint32_t group, uint32_t index, uint32_t id = LOCATED) { run("objectivescriptablelocator", show ? 2 : 3, {0, group, index, id}); };
        CHECK(!shown(1, 0) && shown(1, 1) && !shown(0, 0) && !shown(1, 2) && !shown(2, 0));
        locator(true, 1, 0), locator(false, 1, 1);
        CHECK(shown(1, 0) && !shown(1, 1));
        locator(true, 1, 2), locator(true, 0, 0), locator(true, 2, 0), locator(true, 0xFFFFFFFF, 0); // there are no such ones
        locator(true, 1, 1, MISSING), locator(true, 1, 1, 0);
        CHECK(shown(1, 0) && !shown(1, 1));

        // Not loaded: nothing is made up
        auto& manager = *PlayerPair::s_pair->getPlayer()->objectiveManager;
        const auto missions = manager.m_missions.size();
        call("objective", 2, MISSING);
        call("mission", 8, MISSING);
        CHECK(state("objective", MISSING) == 0 && state("mission", MISSING) == 0 && manager.m_missions.size() == missions);
        manager.uninit();
    }
    std::printf("%zu-bit player methods passed\n", sizeof(void*) * 8);
}
