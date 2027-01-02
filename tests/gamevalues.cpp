#include "scripts.h"
#include "cdc/dtp/script/scriptsound.h"
#include "cdcNative/game/NsInstance.h"
#include "cdcNative/game/NsUnit.h"
#include "cdcObjects/ObjectManager.h"
#include "cdcObjects/UberObject.h"
#include "cdcResource/DTPDataSection.h"
#include "cdcResource/Specialisation.h"
#include "cdcResource/WaveSection.h"
#include "cdcScript/NativeInit.h"
#include "cdcScript/GarbageCollector.h"
#include "cdcScript/NativeScriptType.h"
#include "cdcScript/NativeValues.h"
#include "cdcScript/ScriptExec.h"
#include "cdcScript/ScriptManager.h"
#include "cdcSound/AudioMix.h"
#include "game/Actor/PatrolUpdate.h"
#include "game/GameState.h"
#include "cdcScript/ScriptStorage.h"
#include "cdcSound/Sound.h"
#include "cdcSound/SoundPlexEnvelope.h"
#include "cdcSound/SoundPlexStream.h"
#include "cdcSound/srmusic.h"
#include "cdcWorld/CollisionWorld.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/InstanceDrawable.h"
#include "cdcResource/CharacterData.h"
#include "cdcWorld/InstanceManager.h"
#include "cdcWorld/Object.h"
#include "cdcWorld/UserDataComponent.h"
#include "game/Actor/AugmentationSystem.h"
#include "game/Actor/HealthUpdate.h"
#include "game/dtp/objecttypes/npcintro.h"
#include "cdcWorld/Object.h"
#include "cdcWorld/StreamUnit.h"
#include "cdcWorld/stream.h"
#include "cdcWorld/Intro.h"
#include "cdcWorld/InstanceProcess.h"
#include "game/Cinematic.h"
#include "game/script/game/NtSmartScript.h"
#include "game/DX3Player.h"
#include "game/dtp/objecttypes/globalplayerinfo.h"
#include "game/script/game/GameValues.h"
#include "game/script/game/NsActor.h"
#include "game/script/game/NsController.h"
#include "cdcAnim/AnimComponentV2.h"
#include "cdcResource/DTPTypes.h"
#include "cdcWorld/InstncG2.h"
#include "cdcWorld/GameTracker.h"
#include "game/AI/EnemyUpdate.h"
#include "game/Actor/Barks.h"
#include "game/Actor/MovementUpdate.h"
#include "game/Actor/Occupations.h"
#include "cdc/dtp/objecttypes/deadbodyintro.h"
#include "game/script/game/NsDeadBody.h"
#include "game/script/game/NsTriggerVolume.h"
#include "game/script/game/NsUberObjectBase.h"
#include "game/script/game/NtActorSensor.h"
#include "game/script/game/NtSticky.h"
#include "game/script/game/NtTutorial.h"
#include "game/script/game/TriggerVolumeData.h"
#include <cmath>
#include <functional>
#include <map>
#include <memory>

// The values anchor, modelmarker, sound, cinematic and actorsensor of scripts, trigger volumes and the
// methods of instance that make anchors. Their records are loaded with a script. The instances are stand-ins without a level.

static std::map<uint32_t, Instance*> instances;
static Instance* animationTarget;
static Instance* fallen;
void MOVEMENT_Fall(Instance* instance, bool) { fallen = instance; }
void PATROL_Assign(Instance*, uint32_t, PatrolRoute) {}
static std::string steered; // what controllers did
static Euler placedRotation;
void MOVEMENT_Stop(Instance* i) { steered += "stop" + std::to_string(i->introUniqueID) + ' '; }
static uint32_t occupation = ~0u;
void OCCUPATION_End(Instance& i) { steered += "end" + std::to_string(i.introUniqueID) + ' '; occupation = ~0u; }
bool OCCUPATION_Begin(Instance&, uint32_t graph, float seconds) { CHECK(seconds == 2); occupation = graph; return true; }
uint32_t OCCUPATION_Current(const Instance&) { return occupation; }
static uint32_t followedVariable;
static std::function<float()> followedValue;
namespace cdc { void AnimComponentV2::FollowVariable(uint32_t variable, std::function<float()> value) { followedVariable = variable, followedValue = std::move(value); } }
bool BARK_Say(Instance* i, uint32_t event) { steered += "say" + std::to_string(i->introUniqueID) + ':' + std::to_string(event) + ' '; return true; }
AiState ENEMY_State(int32_t person) { return person == 77 ? AiState::Alert : AiState::Calm; }
void ENEMY_Notice(int32_t person) { steered += "notice" + std::to_string(person) + ' '; }
namespace cdc { void G2Instance_Place(Instance* i, const cdc::Vector3& position, const cdc::Euler& rotation) { i->position = position; placedRotation = rotation; } }
static int32_t animationTrigger;
namespace cdc { bool ANIM_TriggerTransition(Instance* instance, int32_t trigger) {
    animationTarget=instance;animationTrigger=trigger;return instance&&uint16_t(trigger)==0x1234;
} }
std::vector<Instance*> InstanceManager::s_instances;
static dtp::Model* models[3];
Instance* Instance::Find(uint32_t id) { const auto it = instances.find(id); return it == instances.end() ? nullptr : it->second; }
uint32_t Instance::GetNumModels() { return 3; }
dtp::Model** Instance::GetModels() { return models; }
Instance::~Instance() {}
StreamUnit StreamTracker[80]; // what COLLISION_Line looks at
static bool noDraw;
bool InstanceDrawable::QueryNoDraw() const { return noDraw; }
void InstanceDrawable::EnableNoDraw() { noDraw = true; }
void InstanceDrawable::DisableNoDraw() { noDraw = false; }
InstanceDrawable::InstanceDrawable(Instance* i) : m_instance(i) {}
InstanceDrawable::~InstanceDrawable() {}
void InstanceDrawable::GetBoundingVolume(BasicCullingVolume*) {}
void InstanceDrawable::draw(Matrix*, float) {}
bool InstanceDrawable::GetBoundingSphere(Vector*, float*) { return false; }
bool InstanceDrawable::GetBoundingBox(Vector*, Vector*) { return false; }
std::vector<uint32_t> objectiveDatabase; // for the objectives of the player, which are not used here
const char* localstr_get(uint32_t) { return nullptr; }
dtp::Intro* IntroManager::FindIntroUniqueID(int32_t, int32_t*) { return nullptr; }
StreamUnit* STREAM_GetStreamUnitWithID(int32_t) { return nullptr; }
UserDataComponent* UserDataComponent::CreateIfNeeded(Instance* i) { return i->userDataComponent ? i->userDataComponent : i->userDataComponent = new UserDataComponent(i); }
// Without states. Only one instance has sections, and only one of them is there.
static Instance* withSections;
static uint64_t composite;
UberObjectComposite* UberObjectComposite::Get(Instance* i) {
    return i && i == withSections ? reinterpret_cast<UberObjectComposite*>(&composite) : nullptr;
}
static std::string removed; // u for sections of the object
GlobalPlayerInfo* globalPlayerInfo;
void UBEROBJECT_RemoveSections(Instance* i) { removed += 'u' + std::to_string(i->introUniqueID) + ' '; }
void INSTANCE_PlainDeath(Instance* i) { removed += std::to_string(i->introUniqueID) + ' '; }
Instance* UberObjectComposite::GetSection(uint32_t index) { return index == 4 ? Instance::Find(77) : nullptr; }
char pathPrefix[36]{};
void Specialisation::BlockingChange(uint32_t) {}
static std::string songs; // what the music player is told
bool SRMUSIC_PlayMusic(int slot, const char* name, int down, int up) {
    songs += std::string(name) + '@' + std::to_string(slot) + ' ' + std::to_string(down) + ' ' + std::to_string(up) + ';';
    return true;
}
void SRMUSIC_StopMusic(int slot, int down) { songs += "stop " + std::to_string(slot) + ' ' + std::to_string(down) + ';'; }

namespace cdc {
ObjectTracker objects[604]; // without files
char* FSHelper_ReadFile(const char*) { return nullptr; }
dtp::Model* MeshComponent::GetBaseModel() { return models[m_currentBaseModel]; }
static DTPDataSection dtpHandler;
static WaveSection waveHandler;
ResolveSection* g_resolveSections[16] = {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, &waveHandler, &dtpHandler};
SoundPlexStream::SoundPlexStream(void*, Controls* c, Controls3d* c3d, SoundOwner* owner) : SoundPlexSingleChild(c, c3d, owner) {}
SoundPlex* SoundPlexStream::Update(float) { delete this; return nullptr; }
void SoundPlexStream::End(EndType) {}
}

struct InstanceType final : NativeScriptType {
    InstanceType() : NativeScriptType("game/script/game/game", "instance") {}
    bool InitType(ScriptType* type) override {
        NativeScriptType::InitType(type);
        InitInstanceMethods(*this);
        return true;
    }
    ScriptObject* CreateObject(ScriptType* type) override { return new NsInstance(type); }
};

enum : uint32_t { USER = 1, INSTANCE, ANCHOR, MODELMARKER, SOUND, CINEMATIC, MUSIC, UBEROBJECT, ACTORSENSOR, GAMEBASE, ACTOR, VOLUME, PLANE, SMART,
    STICKYBOOL, STICKYINT, STICKYFLOAT, ACTORNPC, CLOCK, TUTORIAL, COREBASE, SMARTFUNCTION, SMARTREACTION, CONVERSATION, TUTORIALDATA, KILLVOLUME, ACTORPLAYER,
    CONTROLLER, PLAYERCONTROLLER, AICONTROLLER, FACTORY, HUDGROUP, DEADBODY, GLOBALS, UNIT };
enum : uint32_t { SOUND1, SOUND2, HOSTED, UNKNOWN, ADDED, MOVED, NOTHING, CINEMATIC1, CINEMATIC2, SONG1, SONG2, SILENCE, SENSOR,
    SHARED1, SHARED2, NUMBER, FIXED, OWN, EXPRESSION, NOSMART,
    DONE, STEPS, OTHERSTEPS, HEIGHT, TIMER, TICKER, TALK, LINE, NOTALK, OFFER, NUM_MEMBERS };

struct ActorType final : NativeScriptType {
    ActorType() : NativeScriptType("game/script/game/game", "actor") {}
    bool InitType(ScriptType* type) override {
        NativeScriptType::InitType(type);
        InitActorMethods(*this);
        return true;
    }
};

struct ActorNpcType final : NativeScriptType {
    ActorNpcType() : NativeScriptType("game/script/game/game", "actornpc") {}
    bool InitType(ScriptType* type) override {
        NativeScriptType::InitType(type);
        InitActorNpcMethods(*this);
        return true;
    }
    ScriptObject* CreateObject(ScriptType* type) override { return new NsInstance(type); }
};

struct ActorPlayerType final : NativeScriptType {
    ActorPlayerType() : NativeScriptType("game/script/game/game", "actorplayer") {}
    bool InitType(ScriptType* type) override {
        NativeScriptType::InitType(type);
        InitActorPlayerMethods(*this);
        return true;
    }
    ScriptObject* CreateObject(ScriptType* type) override { return new NsInstance(type); }
};

static Part nativeType(uint32_t id, const char* name, uint32_t count = 30, uint32_t numArgs = 0, uint32_t parent = 0, const char* package = "game/script/game/game") {
    Builder b(id, parent ? 1 : 0);
    b.part.put(0x08, 0x00220000 | id); // its name
    for (uint32_t i = 0x1C; i < 0x2C; i += 4) b.part.put(i, 0);
    b.part.local(0x0C, b.text(package));
    if (name) b.part.local(0x10, b.text(name));
    if (parent) b.part.byId(0x18, SCRIPT, parent);
    const auto args = numArgs ? b.members(std::vector<std::vector<uint32_t>>(numArgs, {DataType::INT, 0, 0})) : 0;
    const auto table = b.functions(count), virtuals = b.add(std::vector<uint32_t>(count));
    for (uint32_t i = 0; i < count; ++i) {
        const auto prototype = b.prototype(i, args), states = b.add({1, 0}); // one state
        b.part.local(table + i * 0x1C, prototype);
        b.part.local(states + 4, table + i * 0x1C);
        b.part.local(virtuals + i * 4, states);
    }
    if (id == ACTOR || id == FACTORY) { // the virtual function that it declares itself
        const auto declared = b.array(1, {0, 0x0102, 0x00040003, 0, DataType::SCRIPT, 0, 0});
        b.part.byId(declared, SCRIPT, id);
        b.part.local(0x34, declared);
    }
    b.part.put(0x3C, count);
    b.part.local(0x44, virtuals);
    return b.part;
}
static uint32_t bits(float f) { uint32_t u; std::memcpy(&u, &f, 4); return u; }

static std::vector<Part> scripts() {
    Builder b(USER, 1);
    for (uint32_t i = 0x1C; i < 0x2C; i += 4) b.part.put(i, 0);
    const uint32_t sizes[NUM_MEMBERS] = {4, 4, 24, 24, 24, 24, 24, 4, 4, 8, 8, 8, 4, 16, 16, 16, 16, 16, 16, 16, 24, 24, 24, 24, 4, 4, 8, 8, 8, 4},
        types[] = {SOUND, SOUND, MODELMARKER, MODELMARKER, MODELMARKER, MODELMARKER, MODELMARKER, CINEMATIC, CINEMATIC, MUSIC, MUSIC, MUSIC, ACTORSENSOR,
            SMART, SMART, SMART, SMART, SMART, SMART, SMART, STICKYBOOL, STICKYINT, STICKYINT, STICKYFLOAT, CLOCK, CLOCK, CONVERSATION, CONVERSATION, CONVERSATION, TUTORIALDATA};
    std::vector<std::vector<uint32_t>> list;
    uint32_t offset = 4;
    for (uint32_t size : sizes) { list.push_back({DataType::NATIVE, offset, 0}); offset += size; }
    b.part.put(0x1C, offset);
    const auto members = b.members(list);
    b.part.local(0x2C, members);
    auto record = [&](uint32_t member, std::vector<uint32_t> words, uint32_t site, std::vector<uint32_t> target) {
        const auto reference = b.add({0}), at = b.add(words), data = b.add(target);
        b.part.local(members + member * 0x14 + 0x10, reference);
        b.part.local(reference, at);
        b.part.local(at + site, data);
    };
    for (uint32_t i = 0; i < NUM_MEMBERS; ++i) b.part.byId(members + i * 0x14 + 8, SCRIPT, types[i]);
    record(SOUND1, {dtp::SoundPlex::SoundPlexSelector_Silence, 0, 1}, 4, {bits(2)}); // ends at once
    record(SOUND2, {dtp::SoundPlex::SoundPlexSelector_Silence, 0, 1}, 4, {bits(5)});
    for (uint32_t i : {CINEMATIC1, CINEMATIC2}) {
        const auto reference = b.add({0});
        b.part.local(members + i * 0x14 + 0x10, reference);
        b.part.local(reference, b.add({i, 0xAAAA0004}));
    }
    for (uint32_t i : {SONG1, SONG2}) {
        const auto reference = b.add({0}), at = b.add({0, i == SONG1 ? 2u : 3u}), text = b.text(i == SONG1 ? "calm" : "fight");
        b.part.local(members + i * 0x14 + 0x10, reference);
        b.part.local(reference, at);
        b.part.local(at, text);
    }
    const auto sensor = b.add({0});
    b.part.local(members + SENSOR * 0x14 + 0x10, sensor);
    b.part.local(sensor, b.add({0x0101, ActorSensorInit::SPHERE, bits(10), bits(4), 0, 0x0100, 0x01000101, 0}));
    for (uint32_t i : {TIMER, TICKER}) { // one stands at first, one runs and repeats
        const auto reference = b.add({0});
        b.part.local(members + i * 0x14 + 0x10, reference);
        b.part.local(reference, i == TIMER ? b.add({0xAAAAAA00, 0, 0xAAAAAA00}) : b.add({0xAAAAAA01, bits(1), 0xAAAAAA01}));
    }
    record(HOSTED, {0xAAAA0007, 8, 1, 0}, 12, {33});
    record(TALK, {NativeConversationInit::INSTANCE, 0}, 4, {501}), record(LINE, {NativeConversationInit::LINE, 0}, 4, {502, 3});
    record(UNKNOWN, {0xAAAA0007, 8, 1, 0}, 12, {34});
    record(ADDED, {7, 8, 2, 0}, 12, {0xAAAA0001, 5, bits(1), bits(2), bits(3), bits(180), 0, 0});
    record(MOVED, {7, 8, 2, 0}, 12, {0xAAAAFFFF, 5, bits(4), bits(5), bits(6), 0, 0, 0});
    // Variables of scripts: the type is in the last byte of a word, bit 0 after the pointer to the value makes it read-only
    auto variable = [&](uint32_t type, uint32_t value, uint32_t flags = 0) {
        const auto at = b.add({0, 0, 0, 0, 0, 0, 0, type << 24, 0, flags}), number = b.add({value});
        b.part.local(at + 0x20, number);
        return at;
    };
    const auto shared = variable(5, 1);
    auto smart = [&](uint32_t member, uint32_t target) {
        const auto reference = b.add({0}), at = b.add({0, 7 << 24, 0, 0, 0}); // its own value is not used
        b.part.local(members + member * 0x14 + 0x10, reference);
        b.part.local(reference, at);
        b.part.local(at, target);
    };
    smart(SHARED1, shared), smart(SHARED2, shared);
    smart(NUMBER, variable(7, uint32_t(-5))), smart(FIXED, variable(7, 9, 1)), smart(EXPRESSION, variable(9, 1));
    record(OWN, {0, 7 << 24, 0, 0, 1}, 8, {12});
    for (uint32_t i : {DONE, STEPS, OTHERSTEPS, HEIGHT}) { // their names are 16 bits. Three have the same
        const auto reference = b.add({0});
        b.part.local(members + i * 0x14 + 0x10, reference);
        b.part.local(reference, b.add({i == OTHERSTEPS ? 0xAAAA0008 : 0xBBBB0007}));
    }
    const auto offered = b.add({0}); // the last member, so a larger value would not fit
    b.part.local(members + OFFER * 0x14 + 0x10, offered);
    b.part.local(offered, b.add({302}));
    return {b.part, nativeType(TUTORIAL, "tutorial"), nativeType(TUTORIALDATA, "tutorialdata"), nativeType(CONVERSATION, "conversation"), nativeType(SMART, "smartscript"), nativeType(STICKYBOOL, "stickybool"),
        nativeType(STICKYINT, "stickyint"), nativeType(STICKYFLOAT, "stickyfloat"), nativeType(INSTANCE, "instance", 56, 2), nativeType(ANCHOR, "anchor"), nativeType(MODELMARKER, "modelmarker"), nativeType(SOUND, "sound"),
        nativeType(CINEMATIC, "cinematic"), nativeType(MUSIC, "music"), nativeType(UBEROBJECT, "uberobjectbase"),
        nativeType(ACTORSENSOR, "actorsensor"), nativeType(GAMEBASE, "gamebase", 61, 4), nativeType(ACTOR, "actor", 150, 3, INSTANCE), nativeType(ACTORNPC, "actornpc", 40, 1, ACTOR), nativeType(ACTORPLAYER, "actorplayer", 61, 1, ACTOR),
        nativeType(CLOCK, "clock", 30, 0, 0, "game/script/core/core"), nativeType(CONTROLLER, "controller", 32, 2), nativeType(PLAYERCONTROLLER, "playercontroller", 13, 1, CONTROLLER), nativeType(AICONTROLLER, "aicontroller", 51, 1, CONTROLLER),
        nativeType(FACTORY, "globalscriptbase", 2, 1), nativeType(HUDGROUP, "hudgroup", 1, 1), nativeType(GLOBALS, "gameglobalsbase", 4), nativeType(UNIT, "unit", 14, 1), nativeType(DEADBODY, "deadbodybase", 2, 0, INSTANCE),
        nativeType(COREBASE, "corebase", 29, 1, 0, "game/script/core/core"),
        nativeType(VOLUME, "triggervolumebase", 21, 2), nativeType(PLANE, "triggerplanebase", 10, 1, VOLUME), nativeType(KILLVOLUME, "volume", 1, 0, VOLUME),
        nativeType(SMARTFUNCTION, "smartfunction", 1), nativeType(SMARTREACTION, nullptr, 1, 0, SMARTFUNCTION)};
}

struct Vec { float x, y, z; bool operator==(const Vec& o) const { return x == o.x && y == o.y && z == o.z; } };

struct Game {
    Handlers handlers;
    SectionRecord record;
    Game() { CHECK(handlers.load(record, scripts())); }
    ScriptType* type(uint32_t id) { return handlers.scripts.FindScript(id); }
    NativeScriptType& native(uint32_t id) { return *type(id)->nativeScriptType; }

    void call(uint32_t id, uint32_t method, void* self, void* result = nullptr, DataValue argument = {}) {
        auto* function = type(id)->blob->m_functions[method].nativeFunc;
        CHECK(function);
        function(self, 1, &argument, result);
    }
    bool ask(uint32_t id, uint32_t method, void* self, void* other = nullptr) {
        uint8_t result = 7;
        DataValue argument{};
        argument.nativeValue = other;
        call(id, method, self, &result, argument);
        CHECK(result <= 1);
        return result;
    }
};

// The members of an object of the script, or a local or argument
struct Values {
    Game& game;
    std::vector<ScriptField> fields;
    std::unique_ptr<uint64_t[]> bytes{new uint64_t[128]()};
    explicit Values(Game& game, ScriptObject* owner = nullptr) : game(game), fields(game.type(USER)->GetStorage().fields) {
        CHECK(fields.size() == NUM_MEMBERS);
        for (auto& f : fields) f.Init(data());
        for (auto& f : fields) f.Attach(data(), owner);
    }
    Values(const Values&) = delete;
    ~Values() { for (auto& f : fields) f.Destroy(data()); }
    uint8_t* data() { return reinterpret_cast<uint8_t*>(bytes.get()); }
    void* operator[](uint32_t i) { return data() + fields[i].offset; }
    const dtp::ScriptSound& sound(uint32_t i) { return **reinterpret_cast<const dtp::ScriptSound* const*>(fields[i].init); }
};
struct Value {
    NativeScriptType& type;
    uint64_t bytes[8]{};
    explicit Value(NativeScriptType& type) : type(type) { type.InitValue(bytes, nullptr); }
    Value(const Value&) = delete;
    ~Value() { type.DestroyValue(bytes); }
    operator void*() { return bytes; }
};

static Vec position(Game& game, void* anchor, uint32_t method = 0, void* other = nullptr) {
    uint8_t result[16 * slotScale];
    DataValue argument{};
    argument.nativeValue = other;
    std::memset(result, 9, sizeof result);
    game.call(ANCHOR, method, anchor, result, argument);
    float v[4];
    for (uint32_t i = 0; i < 4; ++i) std::memcpy(&v[i], result + i * 4 * slotScale, 4);
    CHECK(v[3] == 0);
    return {v[0], v[1], v[2]};
}

int main() {
    { // variables of the game by the id of their data
        Part parts[4];
        const uint32_t types[] = {5, 7, 7, 9}, values[] = {1, 6, 9, 1};
        for (uint32_t i = 0; i < 4; ++i) {
            parts[i] = Part{7, 40 + i, std::vector<char>(0x2C)};
            parts[i].put(0x1C, types[i] << 24), parts[i].put(0x24, i == 2), parts[i].put(0x28, values[i]);
            parts[i].local(0x20, 0x28);
        }
        Handlers handlers;
        handlers.list[7] = &dtpHandler;
        SectionRecord record;
        CHECK(handlers.load(record, {parts[0], parts[1], parts[2], parts[3]}));
        CHECK(GetGameBool(40) && !GetGameInt(40) && GetGameInt(41) == 6 && !GetGameBool(41) && GetGameInt(42) == 9);
        SetGameBool(40, false), SetGameInt(41, -7), SetGameInt(42, 5), SetGameInt(43, 5), SetGameInt(44, 5);
        CHECK(!GetGameBool(40) && GetGameInt(41) == -7 && GetGameInt(42) == 9 && !GetGameInt(43) && !GetGameInt(44) && !GetGameBool(44));
        // For checkpoints
        const auto saved = SaveGameVariables();
        CHECK(saved.size() == 4 && saved.at(41).type == 7);
        SetGameBool(40, true), SetGameInt(41, 3);
        RestoreGameVariables(saved);
        CHECK(!GetGameBool(40) && GetGameInt(41) == -7 && GetGameInt(42) == 9);
        RestoreGameVariables({{41, {7, 8}}}); // the others begin again, and one that is not used yet is not lost
        CHECK(SaveGameVariables().at(41).value == 8 && GetGameBool(40) && GetGameInt(41) == 8);
        RestoreGameVariables({});
        CHECK(GetGameBool(40) && GetGameInt(41) == 6 && SaveGameVariables().size() == 2);
        RestoreGameVariables({});
    }
    GarbageCollector::Create();
    ScriptManager manager;
    ScriptManager::s_instance = &manager;
    RegisterNativeValues(manager);
    InstanceType instanceType;
    manager.RegisterNativeScriptType(&instanceType);
    RegisterUberObjectBase(manager);
    ActorType actorType;
    manager.RegisterNativeScriptType(&actorType);
    ActorNpcType actorNpcType;
    manager.RegisterNativeScriptType(&actorNpcType);
    ActorPlayerType actorPlayerType;
    manager.RegisterNativeScriptType(&actorPlayerType);
    RegisterGameValues(manager);
    RegisterTriggerVolumes(manager);
    RegisterDeadBodies(manager);
    RegisterControllers(manager);
    SOUND_Init();

    // Two segments. The first one does not take part, the second one has markers.
    HMarker hidden[] = {{0, 90, 32}}, markers[] = {{1, 3, 30, {1, 0, 0}}, {1, 12, 33, {0, 0, 2}}, {1, 4, 35}};
    HInfo infos[2]{};
    infos[0].numMarkers = 1; infos[0].markers = hidden;
    infos[1].numMarkers = 3; infos[1].markers = markers;
    Segment segments[2]{};
    segments[0].hInfo = &infos[0]; segments[0].flags = 8;
    segments[1].hInfo = &infos[1];
    dtp::Model model{}, other{};
    model.oldNumSegments = 2;
    model.oldSegmentList = segments;
    models[0] = &other; models[1] = &model; // and an absent one

    Matrix matrices[2] = {{{{1,0,0,0},{0,1,0,0},{0,0,1,0},{0,0,0,1}}}, {{{0,1,0,0},{-1,0,0,0},{0,0,1,0},{100,200,300,1}}}}; // x becomes y
    auto* instance = new Instance();
    instance->introUniqueID = 77;
    instance->position = Vector3 {10, 20, 30, 0};
    instance->meshComponent.m_currentBaseModel = 1;
    instance->transformComponent.m_matrix = matrices;
    instances[77] = instance;

    Game game;
    { // A mailbox reaction constructs a smartfunction object and calls its authored override.
        int calls = 0;
        auto& function = game.type(SMARTREACTION)->blob->m_functions[0];
        function.flags |= Function::NATIVE;
        function.prototype->callType = 0;
        static int *seen;
        seen = &calls;
        function.nativeFunc = [](void*, int32_t count, DataValue*, void*) { CHECK(count == 0); ++*seen; };
        Part reaction{7, 55, std::vector<char>(0x40)};
        reaction.put(0x1C, uint32_t(NativeSmartInit::OBJECT) << 24);
        reaction.local(0x20, 0x30);
        reaction.put(0x30, SMARTREACTION);
        Handlers handlers;
        handlers.list[7] = &dtpHandler;
        SectionRecord record;
        CHECK(handlers.load(record, {reaction}));
        g_resolveSections[8] = &game.handlers.scripts;
        CHECK(ExecuteGameSmartScript(55) && calls == 1);
        CHECK(ExecuteGameSmartScript(55) && calls == 2);
        Part given{7, 56, reaction.bytes}; // one with parameters is not run without them
        given.local(0x20, 0x30);
        given.put(0x34, 1);
        SectionRecord other;
        CHECK(handlers.load(other, {given}));
        CHECK(!ExecuteGameSmartScript(56) && calls == 2);
        CHECK(!ExecuteGameSmartScript(57) && !ExecuteGameSmartScript(0)); // not loaded
        g_resolveSections[8] = nullptr;
    }
    auto* object = static_cast<NsInstance*>(game.type(INSTANCE)->CreateObject());
    GCPtr<ScriptObject> keeps(object), nobody(game.type(INSTANCE)->CreateObject());
    ScriptObject *self = object, *empty = nobody.Get();
    object->m_instance = instance;

    { // instance 4 keeps the script result and passes the instance and trigger to the graph.
        uint8_t accepted=9;
        DataValue trigger{};trigger.int32Value=0x10000+0x1234;
        game.call(INSTANCE,4,self,&accepted,trigger);
        CHECK(accepted==1&&animationTarget==instance&&animationTrigger==trigger.int32Value);
        game.call(INSTANCE,4,empty,&accepted,trigger);
        CHECK(accepted==0&&animationTarget==nullptr);
    }

    { // function 30 of an actornpc takes a bool, not a bark
        auto* person = static_cast<NsInstance*>(game.type(ACTORNPC)->CreateObject());
        GCPtr<ScriptObject> keepsPerson(person);
        person->m_instance = instance;
        game.call(ACTORNPC, 30, static_cast<ScriptObject*>(person), nullptr, DataValue{.int32Value = 1});
        person->m_instance = nullptr;
    }

    { // controllers
        auto& scripted = game.type(ACTORNPC)->blob->m_functions[0]; // the script overrides that of actor
        const Function original = scripted;
        static Game* current;
        static int created;
        static uint32_t kind;
        current = &game, created = 0, kind = AICONTROLLER;
        scripted.flags |= Function::NATIVE;
        scripted.prototype->callType = 0;
        scripted.prototype->args.m_ptr = nullptr; // it takes none
        scripted.nativeFunc = [](void*, int32_t, DataValue*, void* result) {
            ++created;
            *static_cast<GCObject**>(result) = kind ? current->type(kind)->CreateObject() : nullptr;
        };
        auto actorOf = [&](uint32_t type) {
            auto* actor = static_cast<NsInstance*>(game.type(type)->CreateObject());
            actor->m_instance = instance;
            return actor;
        };
        auto controllerOf = [&](GCPtr<ScriptObject>& actor) {
            GCObject* found = nullptr;
            game.call(ACTOR, 9, actor.Get(), &found);
            return static_cast<ScriptObject*>(found);
        };
        const Vector3 before = instance->position;
        {
            GCPtr<ScriptObject> actor(actorOf(ACTORNPC));
            GarbageCollector::s_instance->Collect(); // what earlier tests left
            const int32_t objects = GarbageCollector::s_instance->NumObjects();
            ScriptObject* controller = controllerOf(actor);
            CHECK(controller && controllerOf(actor) == controller && created == 1);
            GarbageCollector::s_instance->Collect(); // its actor keeps it
            CHECK(GarbageCollector::s_instance->NumObjects() == objects + 1 && controllerOf(actor) == controller);
            GCObject* back = nullptr;
            game.call(CONTROLLER, 11, controller, &back);
            CHECK(back == actor.Get());

            auto& state = *static_cast<NsController*>(controller);
            game.call(CONTROLLER, 2, controller, nullptr, DataValue{.int32Value = 0});
            CHECK(!state.enabled);
            game.call(CONTROLLER, 2, controller, nullptr, DataValue{.int32Value = 1});
            CHECK(state.enabled && !game.ask(CONTROLLER, 0, controller) && !game.ask(CONTROLLER, 3, controller));
            int32_t handle = 0;
            game.call(CONTROLLER, 12, controller, &handle);
            CHECK(handle == -1);

            uint32_t event[2]{5};
            steered.clear();
            game.call(CONTROLLER, 19, controller);
            game.call(CONTROLLER, 30, controller, nullptr, DataValue{.nativeValue = event});
            event[0] = ~0u;
            game.call(CONTROLLER, 30, controller, nullptr, DataValue{.nativeValue = event});
            game.call(CONTROLLER, 30, controller);
            game.call(AICONTROLLER, 2, controller);
            CHECK(steered == "stop77 say77:5 end77 ");
            uint32_t ai = 9;
            game.call(AICONTROLLER, 1, controller, &ai);
            CHECK(ai == uint32_t(AiState::Alert));
            ai = 9;
            game.call(ACTORNPC, 12, actor.Get(), &ai);
            CHECK(ai == uint32_t(AiState::Alert));
            {
                uint32_t sits[2]{0x123}, other[2]{0x124}, now = 0;
                DataValue begin[2]{};
                begin[0].nativeValue = sits, begin[1].floatValue = 2;
                auto* start = game.type(AICONTROLLER)->blob->m_functions[5].nativeFunc;
                game.call(AICONTROLLER, 8, controller, &now);
                CHECK(now == ~0u && !game.ask(AICONTROLLER, 9, controller));
                start(controller, 2, begin, nullptr);
                game.call(AICONTROLLER, 8, controller, &now);
                CHECK(now == 0x123 && game.ask(AICONTROLLER, 9, controller));
                auto is = [&](void* value) { uint8_t result = 7; game.call(AICONTROLLER, 45, controller, &result, DataValue{.nativeValue = value}); return result; };
                CHECK(is(sits) == 1 && is(other) == 0 && is(nullptr) == 0);
                begin[0].nativeValue = nullptr;
                start(controller, 2, begin, nullptr);
                CHECK(is(sits) == 1);
                occupation = ~0u;
            }

            uint8_t at[16 * slotScale]{}, turned[16 * slotScale]{};
            const float numbers[] = {1, 2, 3}, yaw = 1.5f, bad = NAN;
            for (int i = 0; i < 3; ++i) std::memcpy(at + i * 4 * slotScale, &numbers[i], 4);
            std::memcpy(turned + 8 * slotScale, &yaw, 4);
            DataValue both[2]{};
            both[0].nativeValue = at, both[1].nativeValue = turned;
            auto* placeAt = game.type(CONTROLLER)->blob->m_functions[28].nativeFunc;
            placeAt(controller, 2, both, nullptr);
            CHECK(instance->position.x == 1 && instance->position.z == 3 && placedRotation.z == 1.5f && !placedRotation.x);
            std::memcpy(at, &bad, 4);
            placeAt(controller, 2, both, nullptr);
            both[0].nativeValue = nullptr;
            placeAt(controller, 2, both, nullptr);
            CHECK(instance->position.x == 1);

            instance->rotation = Euler {0, 0, 0.5f};
            instance->position = Vector3 {7, 8, 9};
            Value anchor(game.native(ANCHOR));
            GCPtr<ScriptObject> host(actorOf(INSTANCE));
            game.call(INSTANCE, 7, host.Get(), anchor);
            game.call(CONTROLLER, 27, controller, nullptr, DataValue{.nativeValue = anchor});
            CHECK(instance->position.x == 7 && std::fabs(placedRotation.z - 0.5f) < 1e-5f);
            instances.erase(77); // what it is on is gone
            placedRotation.z = 4;
            game.call(CONTROLLER, 27, controller, nullptr, DataValue{.nativeValue = anchor});
            Value nowhere(game.native(ANCHOR));
            game.call(CONTROLLER, 27, controller, nullptr, DataValue{.nativeValue = nowhere});
            CHECK(placedRotation.z == 4);
            instances[77] = instance;

            static_cast<NsInstance*>(actor.Get())->m_instance = static_cast<NsInstance*>(host.Get())->m_instance = nullptr; // and then the actor
            steered.clear();
            for (uint32_t i : {19u, 27u}) game.call(CONTROLLER, i, controller, nullptr, DataValue{.nativeValue = anchor});
            game.call(AICONTROLLER, 3, controller), game.call(AICONTROLLER, 1, controller, &ai);
            CHECK(steered.empty() && ai == 0xC);
            actor = nullptr, host = nullptr;
            GarbageCollector::s_instance->Collect(); // both go, though they know each other
            CHECK(GarbageCollector::s_instance->NumObjects() == objects - 1);
        }
        for (uint32_t other : {0u, uint32_t(ACTORNPC)}) { // none, or something else
            kind = other, created = 0;
            GCPtr<ScriptObject> actor(actorOf(ACTORNPC));
            CHECK(!controllerOf(actor) && !controllerOf(actor) && created == 1);
            static_cast<NsInstance*>(actor.Get())->m_instance = nullptr;
        }
        instance->position = before;
        instance->rotation = Euler {};
        scripted = original;

        // By name, from a script that is an object of its own
        CHECK(!CONTROLLER_Create("a") && !CONTROLLER_Create(nullptr));
        auto& factory = game.type(FACTORY)->blob->m_functions[0];
        factory.flags |= Function::NATIVE;
        factory.prototype->callType = 0;
        factory.nativeFunc = [](void*, int32_t count, DataValue* args, void* result) {
            CHECK(count == 1);
            *static_cast<GCObject**>(result) = std::strcmp(args[0].stringValue, "known") ? nullptr : current->type(AICONTROLLER)->CreateObject();
        };
        g_resolveSections[8] = &game.handlers.scripts;
        manager.scriptingType = FACTORY;
        CHECK(!CONTROLLER_Create("unknown"));
        GCPtr<ScriptObject> made(CONTROLLER_Create("known"));
        CHECK(made && made.Get()->GetType() == game.type(AICONTROLLER));
        manager.scriptingType = 0;
        GAME_Reset();
        CHECK(!CONTROLLER_Create("known"));
        g_resolveSections[8] = nullptr;

        // What the player sees
        void* self = made.Get();
        auto group = [&](uint32_t method, uint32_t value) {
            uint32_t words[2]{value}, now = 99;
            game.call(PLAYERCONTROLLER, method, self, nullptr, DataValue{.nativeValue = words});
            game.call(PLAYERCONTROLLER, 7, self, &now);
            return now;
        };
        CHECK(GAME_GetHudGroup() == 1 && group(9, 0) == 1 && !GAME_IsHudHidden()); // the first one stays
        CHECK(group(8, 0) == 0 && GAME_IsHudHidden() && !GAME_GetHudHides() && group(9, 0) == 1 && !GAME_IsHudHidden());
        CHECK(group(8, 5) == 5 && group(6, 3) == 3 && GAME_GetHudGroups().size() == 1);
        CHECK(group(9, 0) == 0 && GAME_IsHudHidden() && group(9, 0) == 0); // another one does not stay
        game.call(PLAYERCONTROLLER, 4, self);
        CHECK(GAME_IsPlayerHidden());
        game.call(PLAYERCONTROLLER, 5, self);
        CHECK(!GAME_IsPlayerHidden());
        float pitch = 0;
        game.call(PLAYERCONTROLLER, 1, self, nullptr, DataValue{.floatValue = NAN});
        CHECK(!GAME_TakeTilt(pitch));
        game.call(PLAYERCONTROLLER, 1, self, nullptr, DataValue{.floatValue = -90});
        CHECK(GAME_TakeTilt(pitch) && std::fabs(pitch + 1.5707964f) < 1e-5f && !GAME_TakeTilt(pitch));
        game.call(PLAYERCONTROLLER, 4, self);
        GAME_Reset();
        CHECK(!GAME_IsPlayerHidden() && GAME_GetHudGroup() == 1);
        uint32_t one[2]{1}, same[2]{1}, two[2]{2};
        CHECK(game.ask(HUDGROUP, 0, one, same) && !game.ask(HUDGROUP, 0, one, two));
    }

    { // the state of the whole game
        PlayerMove place;
        LevelChange change{};
        CHECK(!GAME_IsHudHidden() && !GAME_IsPlayerLocked() && !GAME_TakeMove(place) && !GAME_TakeLevelChange(change));
        GAME_ShowHud(); // not below zero
        GAME_HideHud(), GAME_HideHud(), GAME_ShowHud();
        CHECK(GAME_IsHudHidden());
        GAME_ShowHud();
        CHECK(!GAME_IsHudHidden());
        GAME_MovePlayer(5), GAME_MovePlayer(6);
        CHECK(GAME_TakeMove(place) && place.instance == 6 && !GAME_TakeMove(place));
        const float feet[3] {1, 2, 3};
        GAME_MovePlayer(5), GAME_PlacePlayer(feet, .5f);
        CHECK(GAME_IsMovePending() && GAME_TakeMove(place) && !place.instance && place.feet[0] == 1 && place.feet[2] == 3 && place.yaw == .5f);
        CHECK(!GAME_IsMovePending());
        GAME_PlacePlayer(feet, .5f), GAME_MovePlayer(5);
        CHECK(GAME_TakeMove(place) && place.instance == 5);
        GAME_ChangeLevel({14, 7});
        CHECK(GAME_TakeLevelChange(change) && change.unit == 14 && change.spawnPoint == 7 && !GAME_TakeLevelChange(change));

        CHECK(!GAME_IsFading() && !GAME_GetFade());
        GAME_Fade(true, 2.f);
        CHECK(GAME_IsFading() && !GAME_GetFade());
        GAME_UpdateFade(0.5f);
        CHECK(GAME_GetFade() == 0.25f);
        GAME_UpdateFade(0.f); // paused
        CHECK(GAME_GetFade() == 0.25f);
        GAME_Fade(false, 1.f); // back from there
        GAME_UpdateFade(0.5f);
        CHECK(GAME_IsFading() && GAME_GetFade() == 0.125f);
        GAME_UpdateFade(9.f);
        CHECK(!GAME_IsFading() && !GAME_GetFade());
        GAME_Fade(true, 0.f);
        CHECK(!GAME_IsFading() && GAME_GetFade() == 1.f);
        GAME_Fade(false, NAN);
        CHECK(!GAME_IsFading() && !GAME_GetFade());
        GAME_Fade(true, 0.f);

        CHECK(!GAME_GetGlobals()); // no script
        manager.globalsType = USER;
        CHECK(!GAME_GetGlobals());
        g_resolveSections[8] = &game.handlers.scripts;
        ScriptObject* globals = GAME_GetGlobals();
        CHECK(globals && GAME_GetGlobals() == globals);

        SetAudioBusGain(AudioBus::Dialog, 0.5f);
        SetAudioMuted(true);
        GAME_HideHud(), GAME_LockPlayer(true), GAME_MovePlayer(5), GAME_ChangeLevel({14, 7});
        CHECK(GAME_IsPlayerLocked() && audioMuted);
        GAME_Reset();
        CHECK(!GAME_IsFading() && !GAME_GetFade() && !GAME_IsHudHidden() && !GAME_IsPlayerLocked() && !audioMuted && !GAME_TakeMove(place) && !GAME_TakeLevelChange(change));
        SetAudioBusGain(AudioBus::Dialog, 1.f);
        manager.globalsType = 0;
        CHECK(!GAME_GetGlobals());
        g_resolveSections[8] = nullptr;
    }

    { // an actor has not died
        uint8_t result = 9;
        game.call(ACTOR, 110, self, &result);
        CHECK(result == 0);
    }

    { // instance 17 and anchors
        uint8_t reference[8 * slotScale]{};
        game.call(INSTANCE, 17, empty, reference);
        CHECK(!reference[0]);
        game.call(INSTANCE, 17, self, reference);
        CHECK(reference[0] == 77);

        game.call(INSTANCE, 11, empty, nullptr);
        CHECK(removed.empty());
        game.call(INSTANCE, 11, self, nullptr);
        CHECK(removed == "u77 77 ");

        Value at(game.native(ANCHOR)), segment(game.native(ANCHOR)), marker(game.native(ANCHOR)), copy(game.native(ANCHOR));
        CHECK((position(game, at) == Vec{0, 0, 0}));
        game.call(INSTANCE, 7, empty, at);
        CHECK((position(game, at) == Vec{0, 0, 0}));
        game.call(INSTANCE, 7, self, at);
        CHECK((position(game, at) == Vec{10, 20, 30}));
        DataValue number{};
        number.intValue = 1;
        game.call(INSTANCE, 8, self, segment, number);
        CHECK((position(game, segment) == Vec{100, 200, 300}));
        number.intValue = 2; // there is no such segment
        game.call(INSTANCE, 8, self, copy, number);
        CHECK((position(game, copy) == Vec{10, 20, 30}));
        number.intValue = 3;
        game.call(INSTANCE, 9, self, marker, number);
        CHECK((position(game, marker) == Vec{100, 201, 300}));
        CHECK((position(game, at, 2, marker) == Vec{90, 181, 270}));

        game.native(ANCHOR).CopyValue(copy, at);
        instance->position.x = 11;
        CHECK((position(game, copy) == Vec{11, 20, 30}));
        instances.clear();
        CHECK((position(game, copy) == Vec{0, 0, 0}) && (position(game, marker) == Vec{0, 0, 0}));
        instances[77] = instance;
        game.native(ANCHOR).CopyValue(copy, copy);
        game.call(INSTANCE, 7, self, at); // replaces
        CHECK((position(game, copy) == Vec{11, 20, 30}));
    }

    { // smartscript
        auto number = [&](void* value) {
            int32_t result = 77;
            game.call(SMART, 19, value, &result);
            return result;
        };
        auto set = [&](void* value, bool isBool, int32_t to) {
            DataValue argument{};
            if (isBool) argument.int8Value = uint8_t(to);
            else argument.int32Value = to;
            game.call(SMART, isBool ? 2 : 5, value, nullptr, argument);
        };
        {
            Values v(game), other(game);
            CHECK(game.ask(SMART, 16, v[SHARED1]) && number(v[SHARED1]) == 0 && number(v[NUMBER]) == -5 && !game.ask(SMART, 16, v[NUMBER]));
            set(v[SHARED1], true, 0);
            CHECK(!game.ask(SMART, 16, v[SHARED2]) && !game.ask(SMART, 16, other[SHARED1])); // everywhere
            set(v[SHARED2], true, 1);
            CHECK(game.ask(SMART, 16, other[SHARED1]));
            set(v[NUMBER], false, 40);
            CHECK(number(other[NUMBER]) == 40);
            set(v[FIXED], false, 40);
            CHECK(number(v[FIXED]) == 9);
            CHECK(number(v[OWN]) == 12);
            set(v[OWN], false, 13);
            CHECK(number(v[OWN]) == 13 && number(other[OWN]) == 12);
            set(v[OWN], true, 1); // becomes a bool
            CHECK(number(v[OWN]) == 0 && game.ask(SMART, 16, v[OWN]));
            CHECK(number(v[EXPRESSION]) == 0 && !game.ask(SMART, 16, v[EXPRESSION])); // not implemented, reported once
            set(v[EXPRESSION], false, 3);
            CHECK(number(v[EXPRESSION]) == 0);
            CHECK(number(v[NOSMART]) == 0 && !game.ask(SMART, 16, v[NOSMART]));
            CHECK(!game.ask(SMART, 8, v[NOSMART]) && game.ask(SMART, 8, v[NUMBER]) && game.ask(SMART, 8, v[OWN]));
            auto real = [&](void* value) { float result = 77; game.call(SMART, 18, value, &result); return result; };
            DataValue half{};
            half.floatValue = 0.5f;
            CHECK(real(v[NUMBER]) == 0 && real(v[NOSMART]) == 0);
            game.call(SMART, 4, v[NOSMART], nullptr, half);
            CHECK(real(v[NOSMART]) == 0.5f && number(v[NOSMART]) == 0);
            CHECK(SMART_Follow(v[NOSMART])() == 0.5f && !SMART_Follow(nullptr) && !SMART_Follow(v[EXPRESSION]));
            {
                CHECK(SMART_Follow(v[NUMBER])() == 0); // not a loaded resource here
                Part part{7, 41, std::vector<char>(0x2C)};
                part.put(0x1C, 7u << 24), part.put(0x28, 6), part.local(0x20, 0x28);
                Handlers handlers;
                handlers.list[7] = &dtpHandler;
                SectionRecord record;
                CHECK(handlers.load(record, {part}));
                alignas(8) uint8_t init[sizeof(NativeSmartInit) + 0x14]{};
#ifdef ICARUS_NATIVE_RESOURCES
                std::memcpy(init, getDtp<NativeSmartInit>(41), sizeof(NativeSmartInit));
#else
                void* loaded = DTPDataSection::getPointer(41);
                std::memcpy(init, &loaded, sizeof loaded);
#endif
                Value shared(game.native(SMART));
                game.native(SMART).InitValue(shared, init);
                const auto follows = SMART_Follow(shared);
                CHECK(follows() == 6);
                set(shared, false, 43);
                CHECK(follows() == 43 && GetGameInt(41) == 43);
                set(shared, true, 1);
                CHECK(follows() == 1);

                uint32_t variable[2]{0x31};
                DataValue both[2]{};
                both[0].nativeValue = variable, both[1].nativeValue = v[NUMBER];
                auto* follow = game.type(INSTANCE)->blob->m_functions[55].nativeFunc;
                follow(self, 2, both, nullptr); // without animations
                CHECK(!followedValue);
                uint64_t animations[sizeof(AnimComponentV2) / 8 + 1]{}; // never looked at
                instance->animComponentV2 = reinterpret_cast<AnimComponentV2*>(animations);
                follow(self, 2, both, nullptr);
                CHECK(followedVariable == 0x31 && followedValue);
                both[1].nativeValue = nullptr;
                follow(self, 2, both, nullptr);
                CHECK(!followedValue);
                instance->animComponentV2 = nullptr;
            }
            Value made(game.native(SMART));
            SMART_ReturnFloat(nullptr, 1, &half, made);
            CHECK(real(made) == 0.5f && game.ask(SMART, 8, made));
            set(v[NOSMART], false, 3);
            CHECK(number(v[NOSMART]) == 3);
            Value copy(game.native(SMART));
            game.native(SMART).CopyValue(copy, v[NUMBER]);
            set(copy, false, 41);
            CHECK(number(v[NUMBER]) == 41);
            for (uint32_t i = SHARED1; i <= NOSMART; ++i) game.call(SMART, 1, v[i]);
        }
        Values later(game); // the variable outlives the scripts
        CHECK(number(later[NUMBER]) == 41 && number(later[OWN]) == 12);
    }

    { // values that outlive their script
        auto read = [&](void* value, uint32_t type = STICKYINT, uint32_t method = 2) {
            int32_t result = 77;
            game.call(type, method, value, &result);
            return result;
        };
        auto set = [&](void* value, uint32_t type, uint32_t to) {
            DataValue argument{};
            if (type == STICKYBOOL) argument.int8Value = uint8_t(to);
            else argument.int32Value = int32_t(to);
            game.call(type, 0, value, nullptr, argument);
        };
        StreamUnit unit{};
        unit.StreamUnitID = 77; // like the instance
        auto* unitObject = new NsUnit(game.type(INSTANCE));
        auto* sameInstance = static_cast<NsInstance*>(game.type(INSTANCE)->CreateObject());
        GCPtr<ScriptObject> keepsUnit(unitObject), keepsSame(sameInstance),
            plain(new ScriptObject(game.type(ACTOR))), samePlain(new ScriptObject(game.type(ACTOR))), otherPlain(new ScriptObject(game.type(VOLUME)));
        {
            Values v(game, sameInstance), ofUnit(game, unitObject);
            sameInstance->m_instance = instance, unitObject->m_unit = &unit; // after the values were made
            CHECK(!game.ask(STICKYBOOL, 1, v[DONE]) && !game.ask(STICKYBOOL, 2, v[DONE]) && read(v[STEPS]) == 0 && read(v[HEIGHT], STICKYFLOAT) == 0);
            set(v[STEPS], STICKYINT, uint32_t(-6)), set(v[DONE], STICKYBOOL, 2), set(v[HEIGHT], STICKYFLOAT, bits(1.5f)); // same name, other types
            CHECK(read(v[STEPS]) == -6 && read(v[STEPS], STICKYINT, 1) == -6 && read(v[OTHERSTEPS]) == 0);
            CHECK(game.ask(STICKYBOOL, 1, v[DONE]) && game.ask(STICKYBOOL, 2, v[DONE]) && read(v[HEIGHT], STICKYFLOAT) == int32_t(bits(1.5f)));
            CHECK(read(ofUnit[STEPS]) == 0);
            set(ofUnit[STEPS], STICKYINT, 4);
            CHECK(read(v[STEPS]) == -6 && read(ofUnit[STEPS]) == 4);
            CHECK(game.ask(STICKYINT, 3, v[STEPS], v[STEPS]) && !game.ask(STICKYINT, 3, v[STEPS], v[OTHERSTEPS]) && !game.ask(STICKYINT, 3, v[STEPS], ofUnit[STEPS]));
        }
        {
            Values v(game, object), a(game, plain.Get()), b(game, samePlain.Get()), c(game, otherPlain.Get());
            CHECK(read(v[STEPS]) == -6 && game.ask(STICKYBOOL, 2, v[DONE])); // another script of this instance, later
            set(a[STEPS], STICKYINT, 9);
            CHECK(read(b[STEPS]) == 9 && read(c[STEPS]) == 0 && read(v[STEPS]) == -6); // by type
        }
        { // copies refer to the same one, also when the script they came from is gone
            Value copy(game.native(STICKYINT)), none(game.native(STICKYINT));
            {
                Values v(game, object);
                game.native(STICKYINT).CopyValue(copy, v[STEPS]);
            }
            CHECK(read(copy) == -6);
            set(copy, STICKYINT, 3);
            Values v(game, object);
            CHECK(read(v[STEPS]) == 3);
            set(none, STICKYINT, 1); // belongs to nothing, reported
            CHECK(read(none) == 0 && !game.ask(STICKYINT, 3, none, none));
        }
        {
            Values v(game, nobody.Get()); // no instance
            set(v[STEPS], STICKYINT, 1);
            CHECK(read(v[STEPS]) == 0);
        }
        Values v(game, object);
        const auto restore = SaveStickyValues();
        const int32_t steps = read(v[STEPS]);
        set(v[STEPS], STICKYINT, 50), set(v[OTHERSTEPS], STICKYINT, 51);
        restore();
        CHECK(steps && read(v[STEPS]) == steps && read(v[OTHERSTEPS]) == 0 && game.ask(STICKYBOOL, 2, v[DONE]));
        ResetStickyValues();
        CHECK(read(v[STEPS]) == 0 && !game.ask(STICKYBOOL, 2, v[DONE]) && read(v[HEIGHT], STICKYFLOAT) == 0);
        set(v[STEPS], STICKYINT, 2);
        CHECK(read(v[STEPS]) == 2);
        sameInstance->m_instance = nullptr, unitObject->m_unit = nullptr;
    }

    { // visibility
        InstanceDrawable drawable(instance);
        DataValue on{}, off{};
        on.int8Value = 1;
        game.call(INSTANCE, 15, self, nullptr, off); // not drawn at all
        game.call(INSTANCE, 15, empty, nullptr, off);
        CHECK(!noDraw);
        instance->instanceDrawable = &drawable;
        game.call(INSTANCE, 15, self, nullptr, off);
        CHECK(noDraw);
        game.call(INSTANCE, 15, self, nullptr, on);
        CHECK(!noDraw && game.ask(INSTANCE, 16, self));
        game.call(INSTANCE, 13, self, nullptr, on);
        CHECK(noDraw && game.ask(INSTANCE, 16, self)); // that is the other setting
        game.call(INSTANCE, 15, self, nullptr, on);
        game.call(INSTANCE, 15, self, nullptr, off);
        CHECK(!game.ask(INSTANCE, 16, self));
        game.call(INSTANCE, 15, self, nullptr, on);
        instance->instanceDrawable = nullptr;
    }

    { // actors. Only the player has pickups
        uint32_t pickup[slotScale]{}, item[4 * slotScale]{};
        pickup[0] = 0xAAAA0009;
        item[1 * slotScale] = 0xAAAA0009, item[2 * slotScale] = 5 | 0xBBBB0000; // the count is 16 bits
        auto act = [&](uint32_t method, void* value, int32_t count, bool second = false) {
            DataValue args[3]{};
            args[0].nativeValue = value;
            args[1].intValue = count;
            args[2].int8Value = second;
            auto* function = game.type(ACTOR)->blob->m_functions[method].nativeFunc;
            CHECK(function);
            uint8_t result = 7;
            function(self, 3, args, &result);
            return int(result);
        };
        act(64, pickup, 3); // there is no player
        CHECK(act(63, pickup, 1) == 0);
        PlayerPair::init();
        auto& player = *PlayerPair::s_pair->getPlayer();
        act(64, pickup, 3); // somebody else
        CHECK(act(63, pickup, 1) == 0 && player.pickups.Count(pickup[0]) == 0);
        player.instance = instance;
        CHECK(act(63, pickup, 1) == 0 && act(63, pickup, 0) == 1);
        act(64, pickup, 3);
        CHECK(act(63, pickup, 3) == 1 && act(63, pickup, 4) == 0 && act(63, pickup, 1, true) == 0);
        act(68, item, 0);
        CHECK(player.pickups.Count(pickup[0]) == 8);
        act(65, pickup, 2);
        CHECK(player.pickups.Count(pickup[0]) == 6);
        act(64, pickup, INT32_MAX), act(64, pickup, -1), act(65, pickup, -1);
        CHECK(player.pickups.Count(pickup[0]) == 6);
        act(65, pickup, 50);
        CHECK(act(63, pickup, 1) == 0);
        for (uint32_t i : {63, 64, 65, 68}) CHECK(act(i, nullptr, 1) == 7); // like retail
        CHECK(act(111, nullptr, 0) == 1 && act(92, nullptr, 0) == 0 && act(93, nullptr, 0) == 0);
        { // health, which the player does not have yet
            uint32_t damageType[slotScale]{};
            auto health = [&](uint32_t method, DataValue first = {}, DataValue second = {}) {
                DataValue args[2]{first, second};
                uint8_t result = 7;
                game.type(ACTOR)->blob->m_functions[method].nativeFunc(self, 2, args, &result);
                return int(result);
            };
            DataValue yes{}, no{}, some{}, kind{};
            yes.int8Value = 1, some.floatValue = 30, kind.nativeValue = damageType;
            CHECK(health(105, some, kind) == 7 && health(104, kind) == 7 && health(106, yes) == 7);
            CHECK(health(107) == 1 && health(109) == 1 && health(110) == 0 && health(111) == 1 && health(113) == 0);
            auto lastType = [&] {
                uint32_t result[2]{9, 9};
                game.type(ACTOR)->blob->m_functions[117].nativeFunc(self, 0, nullptr, result);
                return result[0];
            };
            auto isReady = [&] {
                uint8_t result = 7;
                game.type(ACTORPLAYER)->blob->m_functions[48].nativeFunc(self, 0, nullptr, &result);
                return int(result);
            };
            CHECK(lastType() == 0 && isReady() == 1 && health(112) == 0);
            HealthData data;
            data.max = 100;
            player.health.Setup(data, true);
            CHECK(health(107) == 0 && health(109) == 0 && health(110) == 0 && health(111) == 1 && health(113) == 0);
            health(105, some, kind), health(105, some); // without a type as well
            CHECK(player.health.Total() == 40 && lastType() == 0);
            damageType[0] = 1, health(105, some, kind);
            CHECK(player.health.Total() == 10 && lastType() == 1 && isReady() == 1);
            damageType[0] = 0, player.health.Heal(30);
            health(106, yes), health(105, some, kind);
            CHECK(health(107) == 1 && player.health.Total() == 40);
            health(106, no), health(108, yes), health(104, kind);
            CHECK(health(107) == 0 && health(109) == 1 && health(111) == 1);
            health(108, no), health(104, kind);
            CHECK(health(110) == 1 && health(111) == 0 && health(113) == 0 && isReady() == 0);
            player.health.Setup(data, true);

            // Energy and healing by scripts
            auto run = [&](uint32_t method, DataValue argument = {}) {
                uint32_t word = 0xCCCCCC00;
                game.type(ACTORPLAYER)->blob->m_functions[method].nativeFunc(self, 1, &argument, &word);
                return word;
            };
            auto asFloat = [&](uint32_t method) { const uint32_t word = run(method); float f; std::memcpy(&f, &word, 4); return f; };
            auto asBool = [&](uint32_t method, DataValue argument = {}) { return (run(method, argument) & 0xFF) != 0; };
            const float full = player.health.Total();
            player.health.Damage(20, 0);
            run(17, DataValue{.floatValue = 15});
            CHECK(player.health.Total() == full - 5);
            run(17, DataValue{.floatValue = 500});
            CHECK(player.health.Total() == full);
            CHECK(asFloat(4) == 0 && asFloat(8) == 100 && asFloat(9) == 5 && asFloat(10) == 50 && run(11) == 2 && asFloat(12) == 3);
            run(16);
            CHECK(asFloat(4) == 100 && run(5) == 1 && std::fabs(asFloat(6) - 50) < .01f && !asBool(7));
            CHECK(asBool(13, DataValue{.floatValue = 60}) && !asBool(13, DataValue{.floatValue = 60}) && asFloat(4) == 40);
            run(15, DataValue{.floatValue = asFloat(10) - asFloat(6)}); // what the scripts of pickups do
            CHECK(asFloat(4) == 50);
            run(14);
            CHECK(asFloat(4) == 0 && asBool(7));
            PLAYER_Update(6), PLAYER_Update(1);
            const float back = asFloat(4);
            CHECK(back > 0);
            run(40, DataValue{.int8Value = 1}), PLAYER_Update(1);
            CHECK(asFloat(4) == back);
            run(40, DataValue{.int8Value = 0}), PLAYER_Update(1);
            CHECK(asFloat(4) > back);

            // Augmentations that fail
            UpgradeInitialValue values[] {{kEnergyRechargeRate, 0}};
            PlayerEffect effects[] {{1, 2.f, 0x101}, {5, -1.f, 0}};
            UpgradeInfo info {};
            info.numOverrides = 1, info.overrides = values, info.numEffects = 2, info.effects = effects;
            auto playerInfo = std::make_unique<GlobalPlayerInfo>();
            playerInfo->upgradeInfo = &info;
            playerInfo->fallInputMap = 51, playerInfo->pacificFallInputMap = 52;
            globalPlayerInfo = playerInfo.get();
            {
                AugmentationSystem augmentations;
                CHECK(!asBool(25));
                run(23, DataValue{.floatValue = 1});
                CHECK(asBool(25) && asFloat(12) == 0);
                PLAYER_Update(.5f);
                CHECK(asBool(25));
                PLAYER_Update(.6f);
                CHECK(!asBool(25) && asFloat(12) == 3);
                run(23, DataValue{.floatValue = NAN}), run(23, DataValue{.floatValue = -1});
                CHECK(!asBool(25));
                run(22), run(23, DataValue{.floatValue = 1}), PLAYER_Update(50);
                CHECK(asBool(25)); // until it is taken back
                run(24);
                CHECK(!asBool(25) && asFloat(12) == 3);
                run(26, DataValue{.int32Value = 1});
                CHECK(GAME_GetHudGroup() == 14 && asBool(25));
                run(26, DataValue{.int32Value = 77}); // unknown
                run(26, DataValue{.int32Value = 5}); // instead of the first one
                CHECK(GAME_GetHudGroup() == 20 && GAME_GetHudGroups().size() == 2);
                PLAYER_Update(3);
                CHECK(GAME_GetHudGroup() == 20 && !asBool(25));
                run(26, DataValue{.int32Value = 1}), PLAYER_Update(3);
                CHECK(GAME_GetHudGroup() == 1 && GAME_GetHudGroups().size() == 1);
                player.failure = {};
            }

            // What the keys do
            uint32_t map[2 * slotScale] {};
            map[slotScale] = 77;
            run(49, DataValue{.nativeValue = map}), run(49);
            CHECK(GAME_GetControls().inputMap == 77 && !GAME_GetControls().fallInputMap);
            run(51, DataValue{.int8Value = 1});
            CHECK(GAME_GetControls().fallInputMap == 51 && GAME_GetControls().inputMap == 77);
            run(51, DataValue{.int8Value = 0});
            CHECK(!GAME_GetControls().fallInputMap);
            GAME_SetControls({77, 0, 0, true});
            run(51, DataValue{.int8Value = 1});
            CHECK(GAME_GetControls().fallInputMap == 52);
            GAME_SetControls({});
            run(39);
            CHECK(GAME_IsPlayerLocked());
            run(37);
            CHECK(!GAME_IsPlayerLocked());
            globalPlayerInfo = nullptr;

            player.energy.Add(5, EnergyValues());
            player.TakeEquipment();
            CHECK(!player.health.IsSetUp() && !player.energy.Get());
        }
        { // people start as the level says
            Object object {};
            CharacterData character;
            character.health.max = 100;
            dtp::IntroDataNpc intro {};
            intro.type = dtp::IntroDataNpc::kType;
            alignas(Instance) char memory[sizeof(Instance)] {}; // without its constructor, which needs a level
            auto& person = *reinterpret_cast<Instance*>(memory);
            person.object = &object;
            person.introData = &intro;
            person.objectFamilyId = 0x53;
            auto start = [&](uint32_t flags, float amount) {
                intro.flags = flags, intro.health = amount;
                HEALTH_InitNpc(&person, nullptr);
                HealthSystem copy;
                const HealthSystem* health = HEALTH_Of(&person);
                if (health) copy = *health;
                delete person.userDataComponent;
                person.userDataComponent = nullptr;
                return copy;
            };
            CHECK(!start(0, 5).IsSetUp()); // no data
            object.character = &character;
            CHECK(start(0, 5).Total() == 100 && !start(0, 5).invulnerable && !start(0, 5).immortal);
            CHECK(start(4, 5).Total() == 5 && start(4, 0).IsDead() && start(4, -3).IsDead() && start(1, 5).invulnerable && start(2, 5).immortal);
            intro.type = 0x400; // of something else
            CHECK(start(7, 5).Total() == 100 && !start(7, 5).invulnerable);
            HEALTH_InitNpc(&person, nullptr);
            InstanceManager::s_instances.push_back(&person);
            HEALTH_Damage(&person, 30, 0);
            HEALTH_Update(1);
            CHECK(HEALTH_Of(&person)->Total() == 70 && !fallen);
            HEALTH_Kill(&person, 7);
            CHECK(HEALTH_Of(&person)->IsUnconscious() && !HEALTH_Of(nullptr) && fallen == &person);
            InstanceManager::s_instances.pop_back();
            delete person.userDataComponent;
            person.userDataComponent = nullptr;
        }
        NativeAction key{"Trigger_Commentary"}, other{"crouch"}; // the only action of the player that is known
        NativeActionInit keyInit{&key}, otherInit{&other}, noInit{};
        void *is[3] = {&keyInit}, *isOther[3] = {&otherInit}, *isNone[3] = {&noInit}, *isEmpty[3] = {};
        CHECK(act(93, is, 0) == 0);
        player.triggersCommentary = true;
        CHECK(act(93, is, 0) == 1 && act(92, is, 0) == 0 && act(93, isOther, 0) == 0 && act(93, isNone, 0) == 0 && act(93, isEmpty, 0) == 0);
        player.instance = nullptr; // somebody else
        CHECK(act(93, is, 0) == 0);
        player.instance = instance, player.triggersCommentary = false;
        { // a script takes the weapon out, if there is one that works
            NativeAction draw{"Weapon_Draw"};
            NativeActionInit drawInit{&draw};
            void* isDraw[3] = {&drawInit};
            player.pickups = {};
            player.pickups.Add(8562, 20); // rounds alone
            CHECK(act(26, isDraw, 0) == 0 && !player.weapon.drawn && !player.CarriedWeapon());
            player.pickups.Add(10569, 1);
            CHECK(act(26, isOther, 0) == 0 && act(26, isNone, 0) == 0 && act(26, nullptr, 0) == 0 && !player.weapon.drawn);
            player.instance = nullptr;
            CHECK(act(26, isDraw, 0) == 0 && !player.weapon.drawn);
            player.instance = instance;
            CHECK(act(26, isDraw, 0) == 1 && player.weapon.drawn && act(26, isDraw, 0) == 1 && player.weapon.drawn && player.weaponPickup == 10569);

            game.type(ACTORPLAYER)->blob->m_functions[60].nativeFunc(self, 0, nullptr, nullptr);
            CHECK(!player.weapon.drawn && player.weaponPickup == 10569 && act(26, isDraw, 0) == 1 && player.weapon.drawn);

            CHECK(act(28, nullptr, 0) == 1 && !player.weapon.drawn && act(28, nullptr, 0) == 0);
            player.instance = nullptr;
            CHECK(act(28, nullptr, 0) == 0);
            player.instance = instance;
            CHECK(act(26, isDraw, 0) == 1);

            auto endless = [&](bool value) {
                DataValue args[1]{};
                args[0].int8Value = value;
                game.type(ACTORPLAYER)->blob->m_functions[43].nativeFunc(self, 1, args, nullptr);
                return player.endlessAmmunition;
            };
            CHECK(endless(true) && !endless(false) && endless(true));
            player.TakeEquipment();
            CHECK(!player.endlessAmmunition && !player.weapon.drawn && !player.CarriedWeapon());
        }
        {
            auto fell = [&] { float height = 7; game.call(ACTOR, 137, self, &height); return height; };
            player.fallHeight = 250;
            CHECK(fell() == 250);
            player.instance = nullptr;
            CHECK(fell() == 0);
            player.instance = instance, player.fallHeight = 0;
            DataValue on{}, off{};
            on.int8Value = 1;
            CHECK(!game.ask(ACTOR, 78, self) && game.ask(ACTOR, 146, self));
            game.call(ACTOR, 79, self, nullptr, on);
            CHECK(game.ask(ACTOR, 78, self));
            game.call(ACTOR, 79, self, nullptr, off);
            CHECK(!game.ask(ACTOR, 78, self));

            dtp::IntroDataNpc intro {};
            intro.type = dtp::IntroDataNpc::kType, intro.numItems = 2;
            auto* const before = instance->introData;
            const auto family = instance->objectFamilyId;
            instance->introData = &intro;
            CHECK(!game.ask(ACTORNPC, 32, self) && !game.ask(ACTORNPC, 32, empty)); // something else
            instance->objectFamilyId = 0x53;
            CHECK(game.ask(ACTORNPC, 32, self) && !game.ask(ACTORNPC, 31, self));
            intro.numItems = 0;
            CHECK(!game.ask(ACTORNPC, 32, self));
            instance->introData = nullptr;
            CHECK(!game.ask(ACTORNPC, 32, self));
            instance->introData = before, instance->objectFamilyId = family;
        }
        GCObject* controller = nullptr;
        game.call(ACTOR, 9, self, &controller);
        CHECK(!controller);
        { // the units that are loaded hear about the player
            static std::vector<GCObject*> told;
            auto& entered = game.type(UNIT)->blob->m_functions[9];
            entered.flags |= Function::NATIVE;
            entered.prototype->callType = 0;
            entered.nativeFunc = [](void*, int32_t count, DataValue* args, void*) {
                CHECK(count == 1);
                told.push_back(args[0].object);
                StreamTracker[4].scriptObject = nullptr; // a script can unload a unit
            };
            auto tell = [&] { told.clear(); game.call(GLOBALS, 3, self); return told.size(); };
            Level loaded {};
            CHECK(tell() == 0); // no units
            for (int i : {2, 4, 6, 7, 8}) StreamTracker[i].used = 1, StreamTracker[i].level = &loaded;
            StreamTracker[6].level = nullptr; // still loading
            for (int i : {2, 4, 6}) StreamTracker[i].scriptObject = new NsUnit(game.type(UNIT));
            StreamTracker[7].scriptObject = new NsUnit(game.type(ACTOR)); // no unit script
            const GCPtr<NsInstance> was(instance->m_scriptObject.Get());
            GCPtr<ScriptObject> playerScript(new NsInstance(game.type(ACTORPLAYER)));
            instance->m_scriptObject = static_cast<NsInstance*>(playerScript.Get());
            CHECK(tell() == 1 && told[0] == playerScript.Get());
            StreamTracker[4].scriptObject = new NsUnit(game.type(UNIT));
            CHECK(tell() == 1);
            player.instance = nullptr;
            StreamTracker[4].scriptObject = new NsUnit(game.type(UNIT));
            CHECK(tell() == 0); // nobody to tell about
            instance->m_scriptObject = was.Get();
            for (int i : {2, 4, 6, 7, 8}) StreamTracker[i].scriptObject = nullptr, StreamTracker[i].level = nullptr, StreamTracker[i].used = 0;
        }
        player.instance = nullptr;
        PlayerPair::uninit_a();
    }

    { // the functions for using an uber object, which have no arguments
        ScriptType* type = game.type(UBEROBJECT);
        auto* functions = &type->blob->m_functions[0];
        CHECK(FindUberObjectUsed(type) == functions + 18 && FindUberObjectCanUse(type) == functions + 19 && !FindUberObjectReaction(type));
        CHECK(!FindUberObjectUsed(game.type(INSTANCE)) && !FindUberObjectCanUse(game.type(USER)));

        // The setting from the level, which only two kinds of data have
        auto place = std::make_unique<Instance>();
        GCPtr<NsInstance> script = static_cast<NsInstance*>(type->CreateObject());
        dtp::IntroDataUberObject data {};
        auto setting = [&] { return game.ask(UBEROBJECT, 15, static_cast<ScriptObject*>(script.Get())); };
        CHECK(!setting());
        script->m_instance = place.get();
        place->introData = nullptr;
        CHECK(!setting());
        place->introData = &data;
        for (uint32_t kind : {0x11u, 0x41Bu, 0x12u})
            for (uint8_t value : {0, 1, 0x80}) {
                data.type = kind, data.byte58 = value;
                CHECK(setting() == (value && kind != 0x12));
            }

        // Anchors at markers of a section
        auto section = [&](uint32_t index, int32_t marker, void* result) {
            uint64_t id[2] = {index};
            DataValue arguments[2]{};
            arguments[0].nativeValue = id;
            arguments[1].intValue = marker;
            type->blob->m_functions[2].nativeFunc(static_cast<ScriptObject*>(script.Get()), 2, arguments, result);
        };
        Value at(game.native(ANCHOR));
        section(4, 3, at);
        CHECK(!static_cast<const AnchorValue*>(static_cast<void*>(at))->anchor); // no uber object
        withSections = place.get();
        section(4, 3, at);
        CHECK((position(game, at) == Vec{100, 201, 300}));
        section(4, 999, at); // no such marker
        CHECK((position(game, at) == Vec{instance->position.x, instance->position.y, instance->position.z}));
        section(5, 3, at); // no such section
        CHECK(static_cast<const AnchorValue*>(static_cast<void*>(at))->anchor && (position(game, at) == Vec{0, 0, 0}));
        withSections = nullptr;
        script->m_instance = nullptr;
    }

    { // music
        Values v(game);
        Value empty(game.native(MUSIC)), copy(game.native(MUSIC));
        auto run = [&](uint32_t method, void* value, float a, float b = 0) {
            DataValue seconds[2]{};
            seconds[0].floatValue = a, seconds[1].floatValue = b;
            auto* function = game.type(MUSIC)->blob->m_functions[method].nativeFunc;
            CHECK(function);
            songs.clear();
            function(value, 2, seconds, nullptr);
            return songs;
        };
        CHECK(run(2, v[SONG1], 1, .5f) == "calm@2 30 15;" && run(2, v[SONG2], 0) == "fight@3 0 0;" && run(3, v[SONG1], 2) == "stop 2 60;");
        CHECK(run(2, empty, 1) == "" && run(3, empty, 1) == "" && run(2, v[SILENCE], 1) == "");
        CHECK(!game.type(MUSIC)->blob->m_functions[1].nativeFunc); // missing
        CHECK(game.ask(MUSIC, 0, v[SONG1], v[SONG1]) && !game.ask(MUSIC, 0, v[SONG1], v[SONG2]) && !game.ask(MUSIC, 0, empty, v[SONG1]));
        CHECK(game.ask(MUSIC, 0, empty, v[SILENCE]));
        game.native(MUSIC).CopyValue(copy, v[SONG1]);
        game.native(MUSIC).CopyValue(copy, copy);
        CHECK(game.ask(MUSIC, 0, v[SONG1], copy));
        game.native(MUSIC).CopyValue(v[SONG1], v[SONG2]);
        CHECK(run(2, copy, 0) == "calm@2 0 0;" && run(2, v[SONG1], 0) == "fight@3 0 0;");
        game.native(MUSIC).CopyValue(copy, empty);
        CHECK(game.ask(MUSIC, 0, copy, empty));
    }

    { // conversations keep the address of their record, see natives.cpp
        Values v(game);
        auto init = [&](uint32_t member) { const NativeConversationInit* at; std::memcpy(&at, v[member], sizeof at); return at; };
        CHECK(init(TALK)->kind == NativeConversationInit::INSTANCE && init(TALK)->target[0] == 501);
        CHECK(init(LINE)->kind == NativeConversationInit::LINE && init(LINE)->target[0] == 502 && init(LINE)->target[1] == 3);
        CHECK(!init(NOTALK));
    }

    { // modelmarker
        Values v(game);
        Value anchor(game.native(ANCHOR)), copy(game.native(MODELMARKER));
        DataValue on{}, marker{};
        auto place = [&](void* value) {
            marker.nativeValue = value;
            game.call(INSTANCE, 10, self, anchor, marker);
            return position(game, anchor);
        };
        CHECK(game.ask(MODELMARKER, 0, v[ADDED], v[MOVED]) && !game.ask(MODELMARKER, 0, v[ADDED], v[HOSTED]) && !game.ask(MODELMARKER, 0, v[NOTHING], v[MOVED]));
        game.native(MODELMARKER).CopyValue(copy, v[ADDED]);
        on.object = self;
        for (int i = 0; i < 2; ++i) { // the second time does nothing
            game.call(MODELMARKER, 1, v[HOSTED], nullptr, on);
            game.call(MODELMARKER, 1, v[UNKNOWN], nullptr, on);
            game.call(MODELMARKER, 1, v[ADDED], nullptr, on);
            game.call(MODELMARKER, 1, v[MOVED], nullptr, on);
        }
        CHECK((place(v[HOSTED]) == Vec{100, 200, 302}));
        CHECK((place(v[UNKNOWN]) == Vec{11, 20, 30}) && (place(v[NOTHING]) == Vec{11, 20, 30})); // at the instance
        CHECK((place(v[ADDED]) == Vec{98, 201, 303}));
        CHECK((place(v[MOVED]) == Vec{4, 5, 6}));
        CHECK(!game.ask(MODELMARKER, 0, v[ADDED], v[MOVED])); // numbers 13 and 14 follow the largest one of the model
        int32_t segment = -5;
        const HMarker* added = instance->markers.Get(models, 3, 1, 13, segment);
        CHECK(added && segment == 1 && added->id == 0xFFFF && std::fabs(added->rotation[0] - 3.14159265f) < 1e-6f);
        CHECK(instance->markers.Get(models, 3, 0, 13, segment) == added); // other models are searched as well
        CHECK(instance->markers.Get(models, 3, 1, 14, segment) == instance->markers.Get(models, 3, 1, 200, segment) && segment == -1);
        CHECK(!instance->markers.Get(models, 3, 1, 201, segment) && !instance->markers.Get(models, 3, 1, 90, segment));
        HMarker first{};
        CHECK(instance->markers.Add(&other, 0, first) == 1); // counts by model

        game.call(MODELMARKER, 1, copy, nullptr, on); // was copied before, so it adds one more
        CHECK((place(copy) == Vec{98, 201, 303}) && instance->markers.Get(models, 3, 1, 15, segment));
        on.object = nullptr;
        game.call(MODELMARKER, 1, v[NOTHING], nullptr, on);
    }

    { // clocks, which call a function of the script
        static std::string seen;
        static std::function<void(void*)> reaction;
        auto& handler = game.type(COREBASE)->blob->m_functions[28];
        handler.flags |= Function::NATIVE;
        handler.prototype->callType = 0;
        handler.nativeFunc = [](void*, int32_t count, DataValue* args, void*) {
            CHECK(count == 1);
            reaction(args[0].nativeValue);
        };
        GCPtr<ScriptObject> owner(new ScriptObject(game.type(COREBASE)));
        void *timer, *ticker;
        reaction = [&](void* which) {
            CHECK(game.ask(CLOCK, 8, timer, which) != game.ask(CLOCK, 8, ticker, which));
            seen += game.ask(CLOCK, 8, timer, which) ? "timer " : "ticker ";
        };
        auto go = [&](float seconds) { seen.clear(); UpdateScriptClocks(seconds); return seen; };
        auto read = [&](uint32_t method, void* clock) { float result = -1; game.call(CLOCK, method, clock, &result); return result; };
        auto limit = [&](void* clock, float seconds) { DataValue value{}; value.floatValue = seconds; game.call(CLOCK, 7, clock, nullptr, value); };
        Value copy(game.native(CLOCK));
        {
            Values v(game, owner.Get());
            timer = v[TIMER], ticker = v[TICKER];
            CHECK(!game.ask(CLOCK, 4, timer) && game.ask(CLOCK, 4, ticker) && read(6, timer) == 0 && read(6, ticker) == 1);
            CHECK(go(0.5f) == "" && go(0) == "" && go(0.75f) == "ticker " && read(5, ticker) == 0.25f && read(5, timer) == 0);
            CHECK(go(2.75f) == "ticker " && go(0.25f) == "ticker "); // at most once per frame
            game.call(CLOCK, 1, ticker);
            CHECK(go(5) == "" && !game.ask(CLOCK, 4, ticker));

            // As the script of a lab door does when everybody left
            game.call(CLOCK, 1, timer);
            limit(timer, 3);
            game.call(CLOCK, 0, timer);
            CHECK(go(2) == "" && go(0.5f) == "" && go(0.5f) == "timer " && go(5) == "" && read(5, timer) == 8 && game.ask(CLOCK, 4, timer));
            game.call(CLOCK, 0, timer); // it still runs
            CHECK(go(1) == "" && read(5, timer) == 9);
            limit(timer, 10); // a new one counts again
            CHECK(go(1) == "timer " && go(1) == "");
            game.call(CLOCK, 1, timer);
            game.call(CLOCK, 0, timer);
            CHECK(read(5, timer) == 0 && go(4) == "");
            game.call(CLOCK, 2, timer); // pause
            CHECK(go(20) == "" && !game.ask(CLOCK, 4, timer) && read(5, timer) == 4);
            game.call(CLOCK, 3, timer);
            CHECK(go(5) == "" && go(1) == "timer ");
            game.call(CLOCK, 1, timer);
            game.call(CLOCK, 3, timer); // only after a pause
            CHECK(!game.ask(CLOCK, 4, timer));
            game.call(CLOCK, 2, timer);
            game.call(CLOCK, 0, timer);
            CHECK(read(5, timer) == 0);

            CHECK(!game.ask(CLOCK, 8, timer, copy));
            game.native(CLOCK).CopyValue(copy, timer);
            game.native(CLOCK).CopyValue(copy, copy);
            CHECK(game.ask(CLOCK, 8, timer, copy) && game.ask(CLOCK, 4, copy) && go(10) == "timer ");
            limit(copy, 1);
            reaction = [&](void*) { Value other(game.native(CLOCK)); game.native(CLOCK).CopyValue(timer, other); seen += "dropped "; };
            CHECK(go(1) == "dropped " && game.ask(CLOCK, 4, copy) && !game.ask(CLOCK, 4, timer));
        }
        limit(copy, 1);
        CHECK(go(100) == "" && game.ask(CLOCK, 4, copy)); // nobody to tell anymore
    }

    { // tutorials, which two volumes offer here
        auto offer = [&](void* tutorial, uint32_t id) {
            uint32_t value[2 * slotScale]{id};
            value[slotScale] = 0xAAEAAE00; // belongs to something else
            DataValue data{};
            data.nativeValue = value;
            game.call(TUTORIAL, 2, tutorial, nullptr, data);
            game.call(TUTORIAL, 0, tutorial);
        };
        {
            Value first(game.native(TUTORIAL)), second(game.native(TUTORIAL));
            game.call(TUTORIAL, 0, first); // without data
            game.call(TUTORIAL, 2, first);
            CHECK(!TUTORIAL_Get());
            offer(first, 300);
            CHECK(TUTORIAL_Get() == 300);
            {
                Values v(game);
                DataValue data{};
                data.nativeValue = v[OFFER]; // from its record in the script
                game.call(TUTORIAL, 2, first, nullptr, data);
                game.call(TUTORIAL, 0, first);
                CHECK(TUTORIAL_Get() == 302);
            }
            offer(first, 300);
            offer(second, 301);
            CHECK(TUTORIAL_Get() == 301);
            game.call(TUTORIAL, 1, first); // left the first volume inside the second one
            CHECK(TUTORIAL_Get() == 301);
            game.call(TUTORIAL, 1, second);
            CHECK(!TUTORIAL_Get());
            game.call(TUTORIAL, 0, first);
            CHECK(TUTORIAL_Get() == 300);
            TUTORIAL_Done();
            CHECK(!TUTORIAL_Get());
            game.call(TUTORIAL, 0, second);
        }
        CHECK(!TUTORIAL_Get()); // its script is gone
    }

    { // actor sensors, which call a function of the script
        static std::string seen;
        static std::function<void()> reaction;
        static void* sensor; // the value that events have to share
        static Game* current;
        current = &game;
        auto& handler = game.type(GAMEBASE)->blob->m_functions[60];
        handler.flags |= Function::NATIVE;
        handler.prototype->callType = 0; // shipped ones start a sequence
        handler.nativeFunc = [](void*, int32_t count, DataValue* args, void*) {
            CHECK(count == 4 && (!sensor || current->ask(ACTORSENSOR, 4, sensor, args[0].nativeValue)));
            seen += std::to_string(*static_cast<uint32_t*>(args[1].nativeValue)) + (args[3].int8Value ? '+' : '-') + std::to_string(args[2].intValue) + ' ';
            if (reaction) reaction();
        };
        auto *owner = new ScriptObject(game.type(GAMEBASE));
        GCPtr<ScriptObject> keepsOwner(owner);
        auto actor = [&](uint32_t id, uint32_t type) {
            auto* result = new Instance();
            result->introUniqueID = id;
            result->m_scriptObject = new NsInstance(game.type(type));
            instances[id] = result;
            InstanceManager::s_instances.push_back(result);
            return result;
        };
        Instance *player = actor(1, ACTOR), *npc = actor(2, ACTOR), *thing = actor(3, INSTANCE);
        npc->position = thing->position = Vector3 {1000, 0, 0};
        instance->position = Vector3 {100, 0, 0};
        instance->rotation = Euler {};
        Value at(game.native(ANCHOR));
        game.call(INSTANCE, 7, self, at);
        DataValue yes{}, no{};
        yes.int8Value = 1;
        auto run = [&](Vector3 place, Instance* who) { // sensors look every second time
            seen.clear();
            for (int i = 0; i < 2; ++i) UpdateScriptSensors(who, place, 1 / 60.0f);
            return seen;
        };
        auto go = [&](float x, float y, float z) { return run(Vector3 {x, y, z}, player); };
        {
            Values v(game, owner);
            sensor = v[SENSOR];
            auto& init = const_cast<ActorSensorInit&>(**reinterpret_cast<const ActorSensorInit* const*>(v.fields[SENSOR].init));
            CHECK(init.player && init.livingNpcs && !init.bodies && init.range == 10 && init.radius == 4 && init.vertical && init.enabled);
            CHECK(go(100, 0, 0) == ""); // no anchor yet
            game.call(ACTORSENSOR, 2, sensor, nullptr, DataValue{.nativeValue = at});

            CHECK(go(110.5f, 0, 0) == "" && go(110, 0, 0) == "1+1 " && go(100, 5, 5) == "" && go(100, 8, 8) == "1-0 ");
            npc->position.x = thing->position.x = 95; // things are no actors
            CHECK(go(0, 0, 0) == "2+1 " && go(100, 0, 0) == "1+2 ");
            game.call(ACTORSENSOR, 6, sensor);
            CHECK(seen == "1+2 2-1 ");
            npc->position.x = 1000;
            CHECK(go(0, 0, 0) == "1-0 ");
            instance->position.x = 0; // the anchor moves
            CHECK(go(0, 0, 0) == "1+1 ");
            instance->position.x = 100;
            CHECK(go(0, 0, 0) == "1-0 ");

            init.shape = ActorSensorInit::CYLINDER; // 10 high with a radius of 4, from the anchor up
            CHECK(go(103, 0, -1) == "" && go(103, 0, 0) == "1+1 " && go(103, 2, 10) == "" && go(103, 3, 5) == "1-0 " && go(100, 0, 11) == "");
            init.vertical = 0; // along the x axis of the anchor
            CHECK(go(99, 0, 0) == "" && go(110, 0, 4) == "1+1 " && go(110, 3, 3) == "1-0 ");
            instance->rotation.z = 1.5707964f;
            CHECK(go(105, 0, 0) == "" && go(100, 5, 0) == "1+1 " && go(100, -5, 0) == "1-0 ");
            init.shape = ActorSensorInit::HALF_CYLINDER; // only in front
            CHECK(go(102, -1, 5) == "" && go(102, 1, 5) == "1+1 " && go(102, 1, -1) == "1-0 ");
            instance->rotation.z = 0;

            // Doors are for NPCs that walk through them. This one is 5 wide and goes along the y axis of the anchor
            init.doorWidth = 5;
            auto walk = [&](Vector3 from, Vector3 to) {
                npc->oldPosition = from;
                npc->position = to;
                return go(0, 0, 0);
            };
            CHECK(walk({102, 0, 1}, {102, 0, 1}) == "" && walk({102.01f, 0, 1}, {102, 0, 1}) == ""); // stands
            CHECK(walk({102, -1, 1}, {102, 0, 1}) == "" && walk({103, 2, 1}, {102, 3, 1}) == ""); // along it, past it
            CHECK(walk({900, 0, 1}, {102, 0, 1}) == ""); // was put there
            npc->wasPlaced = true; // also when that looks slow, as in a long frame
            CHECK(walk({103, 0, 1}, {102, 0, 1}) == "");
            npc->wasPlaced = false;
            CHECK(walk({110, 0, 1}, {109, 0, 1}) == ""); // still far away
            CHECK(walk({103, 0, 1}, {102, 0, 1}) == "2+1 " && walk({102, 0, 1}, {102, 0, 1}) == ""); // waits in it
            CHECK(walk({102, 0, 1}, {99, 0, 1}) == "2-0 "); // behind the anchor
            CHECK(walk({101, 0, 1}, {102, 0, 1}) == "2+1 " && walk({102, 0, 1}, {120, 0, 1}) == "2-0 "); // also away from it
            instance->rotation.z = 1.5707964f;
            CHECK(walk({101, 2, 1}, {100, 2, 1}) == "" && walk({100, 3, 1}, {100, 2, 1}) == "2+1 ");
            instance->rotation.z = 0;
            npc->position.x = 1000;
            CHECK(go(0, 0, 0) == "2-0 ");
            init.shape = ActorSensorInit::CYLINDER;
            CHECK(walk({103, 0, 1}, {102, 0, 1}) == "2+1 ");
            npc->oldPosition = npc->position = Vector3 {1000, 0, 0};
            CHECK(go(0, 0, 0) == "2-0 ");
            init.shape = ActorSensorInit::HALF_CYLINDER;
            npc->oldPosition = npc->position = Vector3 {101, 0, 1};
            CHECK(go(0, 0, 0) == "" && go(102, 0, 1) == "1+1 " && go(0, 0, 0) == "1-0 "); // the player can stand
            init.doorWidth = 0;
            CHECK(go(0, 0, 0) == "2+1 ");
            instances.erase(2); // removed instances are not sensed, and nothing can be said about them
            CHECK(go(0, 0, 0) == "");
            instances[2] = npc;
            npc->position.x = 1000;
            init.shape = ActorSensorInit::SPHERE;
            CHECK(go(100, 0, 0) == "1+1 ");

            CHECK(go(0, 0, 0) == "1-0 ");
            {   // the player is reported with any script of an instance, as spawn points can have their own
                thing->position.x = 1000;
                CHECK(run(Vector3 {100, 0, 0}, thing) == "3+1 " && run(Vector3 {}, thing) == "3-0 ");
            }
            {   // Cones and beams along the x axis of the anchor, with walls and things in the way
                static constexpr float meter = 316.05f;
                instance->position = Vector3 {0, 0, meter};
                init.range = 10 * meter;
                npc->position.x = 1000 * meter;
                init.shape = ActorSensorInit::CONE;
                init.radius = 30;
                CHECK(go(5 * meter, 0, 0) == "1+1 " && go(-5 * meter, 0, 0) == "1-0 " && go(11 * meter, 0, 0) == "");
                CHECK(go(5 * meter, 4 * meter, 0) == "" && go(5 * meter, 2 * meter, 0) == "1+1 " && go(5 * meter, 0, -4 * meter) == "1-0 ");
                instance->rotation.z = 1.5707964f;
                CHECK(go(5 * meter, 0, 0) == "" && go(0, 5 * meter, 0) == "1+1 " && go(0, -5 * meter, 0) == "1-0 ");
                instance->rotation.z = 0;

                float vertices[][3] = {{0, -999, -999}, {0, 999, -999}, {0, 0, 1999}};
                CollisionFace face {{0, 1, 2}, 0, CollisionFace::BLOCKS};
                CollisionNode node {{-1, -999, -999}, {1, 999, 1999}, 0, 1};
                CollisionMesh mesh {{-1, -999, -999}, {1, 999, 1999}, vertices, &face, &node, 1, 1, 3, 0, 0, 1, 1};
                CollisionMeshInstance wall {};
                wall.position.x = 3 * meter;
                wall.min = mesh.min, wall.max = mesh.max, wall.mesh = &mesh;
                ::Terrain terrain {};
                terrain.numMeshInstances = 1, terrain.meshInstances = &wall;
                Level level {};
                level.terrain = &terrain;
                StreamTracker[3].level = &level;
                CHECK(go(5 * meter, 0, 0) == "1+1 " && go(0, 0, 0) == "1-0 "); // not loaded
                StreamTracker[3].used = 1;
                CHECK(go(5 * meter, 0, 0) == "" && go(2 * meter, 0, 0) == "1+1 " && go(5 * meter, 0, 0) == "1-0 ");
                CollisionHit hit;
                const Vector start {0, 0, 0, 0}, end {5 * meter, 0, 0, 0};
                CHECK(!COLLISION_Line(start, end, {}, hit) && COLLISION_Line(end, start, {}, hit) && !hit.instance && hit.face == &face);
                StreamTracker[3].used = 0;
                go(0, 0, 0);

                // A turned door, 2 m wide. It is along y in its own space and moves with its segment
                HBox box {{20, 2 * meter, 2 * meter}, {0, meter, meter}, {0, 0, 0, 1}, {0x1100}};
                HCapsule capsule {{0, 0, 0}, {0, 0, 0, 1}, {0x1100}, 0, 40, 500};
                HSphere sphere {{0x1100}, 0, 60, {5, 0, 100}};
                HInfo info {};
                info.numBoxes = 1, info.boxes = &box;
                Segment segments[2] {};
                segments[1].hInfo = &info;
                dtp::Model model {}, *before = models[thing->meshComponent.m_currentBaseModel];
                model.oldNumSegments = 2, model.oldSegmentList = segments;
                models[thing->meshComponent.m_currentBaseModel] = &model;
                dtp::ObjectBaseData data {};
                Object object {};
                object.dtpData = &data;
                data.dword0 = 0x48;
                alignas(InstanceDrawable) char drawable[sizeof(InstanceDrawable)] {};
                Matrix matrices[2] {identity4x4, identity4x4};
                matrices[1].m[3][0] = 3 * meter, matrices[1].m[3][1] = -meter;
                thing->object = &object;
                thing->instanceDrawable = reinterpret_cast<InstanceDrawable*>(drawable);
                thing->transformComponent.m_matrix = matrices;
                auto look = [&](CollisionQuery query = {}, float height = meter) {
                    COLLISION_InstancesMoved();
                    CollisionHit hit;
                    const bool found = COLLISION_Line(Vector {0, 0, height, 0}, Vector {6 * meter, 0, height, 0}, query, hit);
                    CHECK(!found || hit.instance == 3);
                    return found ? hit.fraction * 6 * meter : 0.f;
                };
                auto is = [](float a, float b) { return std::fabs(a - b) < 0.5f; };
                CHECK(is(look(), 3 * meter - 10) && !look({}, 2.1f * meter) && is(look({CollisionQuery::MOVEMENT}), 3 * meter - 10));
                CHECK(go(5 * meter, 0, 0) == "" && go(2 * meter, 0, 0) == "1+1 ");
                Value reference(game.native(ANCHOR));
                uint32_t id = 3;
                game.call(ACTORSENSOR, 5, sensor, nullptr, DataValue {.nativeValue = &id}); // does not hide anybody
                CHECK(go(5 * meter, 0, 0) == "");
                id = 0;
                game.call(ACTORSENSOR, 5, sensor, nullptr, DataValue {.nativeValue = &id});
                CHECK(go(5 * meter, 0, 0) == "1-0 ");
                {   // but what carries the sensor does not block its view, and others still do
                    Value mounted(game.native(ANCHOR));
                    const Anchor on {3};
                    static_cast<AnchorValue*>(static_cast<void*>(mounted))->Set(&on);
                    const Vector3 place = thing->position;
                    thing->position = Vector3 {0, 0, meter};
                    game.call(ACTORSENSOR, 2, sensor, nullptr, DataValue {.nativeValue = mounted});
                    CHECK(go(5 * meter, 0, 0) == "1+1 " && go(-5 * meter, 0, 0) == "1-0 ");
                    StreamTracker[3].used = 1;
                    CHECK(go(5 * meter, 0, 0) == "");
                    StreamTracker[3].used = 0;
                    thing->position = place;
                    game.call(ACTORSENSOR, 2, sensor, nullptr, DataValue {.nativeValue = at});
                    CHECK(go(5 * meter, 0, 0) == "");
                }

                id = 3;
                CHECK(!look({CollisionQuery::SIGHT, &id, 1}));
                noDraw = true;
                CHECK(!look());
                noDraw = false, segments[1].flags = 8;
                CHECK(!look());
                segments[1].flags = 0, box.shape.rank = 8;
                CHECK(is(look(), 3 * meter - 10) && !look({CollisionQuery::MOVEMENT})); // only stops lines
                box.shape.rank = 0, data.dword0 = 0x40;
                CHECK(look() && look({CollisionQuery::BEAM}) && !look({CollisionQuery::MOVEMENT}));
                data.dword0 = 8;
                CHECK(!look() && !look({CollisionQuery::BEAM}) && look({CollisionQuery::MOVEMENT}));
                data.dword0 = 0x48, box.byte42 = 1;
                CHECK(look() && !look({CollisionQuery::BEAM}) && look({CollisionQuery::MOVEMENT}));
                box.byte42 = 0;

                const CollideBody body {0.3f * meter, 1.75f * meter};
                auto walk = [&] {
                    COLLISION_InstancesMoved();
                    return COLLISION_Move(body, Vector {0, 0, 0, 0}, Vector {6 * meter, 0, 0, 0}).x;
                };
                CHECK(is(walk(), 2.7f * meter - 10));
                std::swap(matrices[1].m[0][0], matrices[1].m[0][1]), std::swap(matrices[1].m[1][0], matrices[1].m[1][1]); // opened
                matrices[1].m[1][0] = -1;
                CHECK(!look() && is(walk(), 6 * meter));
                CHECK(go(5 * meter, 0, 0) == "1+1 ");
                box.rotation[2] = box.rotation[3] = 0.70710678f; // turned back by its own rotation
                box.position[0] = meter, box.position[1] = 0;
                CHECK(is(look(), 3 * meter - 10));

                info = {};
                info.numCapsules = 1, info.capsules = &capsule;
                matrices[1] = identity4x4;
                matrices[1].m[3][0] = 3 * meter, matrices[1].m[3][2] = meter;
                CHECK(is(look(), 3 * meter - 40) && is(look({}, meter + 249), 3 * meter - 40) && !look({}, meter + 291));
                CHECK(is(walk(), 2.7f * meter - 40));
                for (uint32_t i = 0; i < 3; ++i) matrices[1].m[i][i] = 2;
                CHECK(is(look(), 3 * meter - 80) && look({}, meter + 540));
                info = {};
                info.numSpheres = 1, info.spheres = &sphere;
                CHECK(is(look({}, meter + 200), 3 * meter + 10 - 120) && !look());
                matrices[1] = {};
                CHECK(!look({}, meter + 200));
                info = {};
                info.numBoxes = 1, info.boxes = &box;
                box = {{20, 2 * meter, 2 * meter}, {0, 0, meter}, {0, 0, 0, 1}, {0x1100}};
                matrices[1] = identity4x4;
                matrices[1].m[3][0] = 3 * meter;

                COLLISION_InstancesMoved();
                go(0, 0, -50 * meter);
                init.shape = ActorSensorInit::BEAM;
                CHECK(go(2 * meter, 0, 0) == "1+1 " && go(2 * meter, meter, 0) == "1-0 " && go(5 * meter, 0, 0) == "");
                box.byte42 = 1;
                COLLISION_InstancesMoved();
                CHECK(go(5 * meter, 0, 0) == "1+1 " && go(5 * meter, 0, 2 * meter) == "1-0 " && go(11 * meter, 0, 0) == "");

                models[thing->meshComponent.m_currentBaseModel] = before;
                thing->object = nullptr, thing->instanceDrawable = nullptr, thing->transformComponent.m_matrix = nullptr;
                COLLISION_InstancesMoved();
                instance->position = Vector3 {100, 0, 0};
                init.shape = ActorSensorInit::SPHERE;
                init.range = 10, init.radius = 4;
                npc->position.x = 1000;
                CHECK(go(100, 0, 0) == "1+1 ");
            }

            // Turned off. The number stays one too high, like in retail
            seen.clear();
            game.call(ACTORSENSOR, 0, sensor, nullptr, no);
            CHECK(seen == "1-1 " && !game.ask(ACTORSENSOR, 1, sensor) && go(100, 0, 0) == "");
            game.call(ACTORSENSOR, 0, sensor, nullptr, yes);
            CHECK(game.ask(ACTORSENSOR, 1, sensor) && go(100, 0, 0) == "1+2 " && go(0, 0, 0) == "1-1 ");

            init.reportsEntering = 0;
            CHECK(go(100, 0, 0) == "" && go(0, 0, 0) == "1-1 ");
            init.reportsEntering = 1, init.reportsLeaving = 0;
            CHECK(go(100, 0, 0) == "1+2 " && go(0, 0, 0) == "");
            init.reportsLeaving = 1, init.player = 0;
            CHECK(go(100, 0, 0) == "");
            init.player = 1;
            game.call(ACTORSENSOR, 3, sensor, nullptr, yes); // only trespassers
            CHECK(go(100, 0, 0) == "");
            game.call(ACTORSENSOR, 3, sensor, nullptr, no);
            init.once = 1;
            CHECK(go(100, 0, 0) == "1+2 " && !game.ask(ACTORSENSOR, 1, sensor) && go(0, 0, 0) == "");
            init.once = 0;
            game.call(ACTORSENSOR, 0, sensor, nullptr, yes);
            CHECK(go(0, 0, 0) == "1-1 " && run(Vector3 {100, 0, 0}, nullptr) == "");

            Value copy(game.native(ACTORSENSOR)), other(game.native(ACTORSENSOR));
            CHECK(!game.ask(ACTORSENSOR, 4, sensor, copy) && !game.ask(ACTORSENSOR, 1, copy));
            game.native(ACTORSENSOR).CopyValue(copy, sensor);
            game.native(ACTORSENSOR).CopyValue(copy, copy);
            CHECK(game.ask(ACTORSENSOR, 4, sensor, copy) && game.ask(ACTORSENSOR, 1, copy));
            reaction = [&] { game.call(ACTORSENSOR, 0, copy, nullptr, no); };
            CHECK(go(100, 0, 0) == "1+2 1-2 " && !game.ask(ACTORSENSOR, 1, sensor));
            game.call(ACTORSENSOR, 0, copy, nullptr, yes);
            reaction = [&, original = v[SENSOR]] { game.native(ACTORSENSOR).CopyValue(original, other); reaction = nullptr; }; // drops it
            sensor = nullptr;
            CHECK(go(100, 0, 0) == "1+3 " && go(0, 0, 0) == "" && game.ask(ACTORSENSOR, 1, copy)); // the copy has no owner
            game.call(ACTORSENSOR, 6, copy);
            game.call(ACTORSENSOR, 0, copy, nullptr, no);
            game.call(ACTORSENSOR, 6, other);
            CHECK(go(100, 0, 0) == "");
        }
        {
            Values v(game, owner);
            game.call(ACTORSENSOR, 2, v[SENSOR], nullptr, DataValue{.nativeValue = at});
            owner->Stop();
            CHECK(go(100, 0, 0) == "");
            owner->Start();
            CHECK(go(100, 0, 0) == "1+1 ");
        }
        CHECK(go(0, 0, 0) == ""); // gone with its script

        // Trigger volumes
        auto* functions = &game.type(VOLUME)->blob->m_functions[0];
        for (uint32_t i = 10; i < 16; ++i) functions[i].flags |= Function::NATIVE, functions[i].prototype->callType = 0;
        static ScriptObject* visitor;
        auto log = [](char what, DataValue* args) { CHECK(!visitor || args[0].object == visitor); seen += what + std::to_string(args[1].intValue) + ' '; };
        static auto tell = log;
        functions[10].nativeFunc = [](void*, int32_t, DataValue* a, void*) { tell('E', a); };
        functions[11].nativeFunc = [](void*, int32_t, DataValue* a, void*) { tell('L', a); };
        functions[12].nativeFunc = [](void*, int32_t, DataValue* a, void*) { tell('I', a); };
        functions[13].nativeFunc = [](void*, int32_t, DataValue* a, void*) { tell('e', a); };
        functions[14].nativeFunc = [](void*, int32_t, DataValue* a, void*) { tell('l', a); };
        functions[15].nativeFunc = [](void*, int32_t, DataValue* a, void*) { tell('i', a); };
        dtp::ObjectBaseData plain{}, special{};
        special.dword0 = 0x100;
        Object plainObject{}, specialObject{};
        plainObject.dtpData = &plain, specialObject.dtpData = &special;
        player->object = npc->object = &plainObject;
        thing->object = &specialObject;
        Instance *place = actor(4, VOLUME);
        place->object = &plainObject;
        place->m_scriptObject = static_cast<NsInstance*>(game.type(VOLUME)->CreateObject());
        place->m_scriptObject->m_instance = place;
        for (auto* i : {player, npc, thing}) i->m_scriptObject->m_instance = i;
        { // skipped, so that the script goes on
            GCPtr<ScriptObject> killer(game.type(KILLVOLUME)->CreateObject());
            CHECK(killer);
            game.call(KILLVOLUME, 0, killer.Get());
        }
        TriggerVolumeExtraData data{};
        data.shape = TriggerVolumeExtraData::BOX;
        data.halfSize[0] = 10, data.halfSize[1] = 20, data.halfSize[2] = 300, data.radius = 250;
        place->introData = &data;
        ScriptObject* volume = place->m_scriptObject.Get();
        npc->position = thing->position = Vector3 {1000, 0, 0};
        for (auto* i : {player, npc, thing, place}) i->oldPosition = i->position;
        auto walk = [&](float x, float y, float z) { seen.clear(); UpdateTriggerVolumes(player, Vector3 {x, y, z}); return seen; };
        visitor = player->m_scriptObject.Get();
        CHECK(walk(0, 0, 0) == ""); // another family has other data
        place->objectFamilyId = TriggerVolumeExtraData::family;
        player->isNew = true;
        CHECK(walk(0, 0, 0) == "E1 I1 " && walk(0, 19, 0) == "I0 " && walk(0, 21, 0) == "L0 " && walk(0, 22, 0) == "" && walk(9, 0, 99) == "E0 I0 ");
        CHECK(walk(9, 0, 101) == "L0 "); // it is about a point above the feet
        place->rotation.z = 1.5707964f;
        CHECK(walk(19, 0, 0) == "E0 I0 " && walk(0, 19, 0) == "L0 " && walk(500, 0, 0) == "");
        place->position.x = 500; // it moves as well
        CHECK(walk(500, 0, 0) == "E0 I0 ");
        data.shape = TriggerVolumeExtraData::SPHERE;
        CHECK(walk(500, 149, 0) == "I0 " && walk(500, 150, 0) == "L0 ");
        data.shape = 3;
        CHECK(walk(500, 0, 0) == "");
        data.shape = TriggerVolumeExtraData::SPHERE;
        CHECK(walk(500, 0, 0) == "I0 ");

        CHECK(game.ask(VOLUME, 3, volume) && game.ask(VOLUME, 5, volume) && !game.ask(VOLUME, 7, volume) && !game.ask(VOLUME, 9, volume));
        game.call(VOLUME, 2, volume, nullptr, no);
        CHECK(walk(500, 0, 0) == "" && !game.ask(VOLUME, 3, volume));
        const auto volumes = SaveTriggerVolumes();
        game.call(VOLUME, 2, volume, nullptr, yes);
        RestoreTriggerVolumes(volumes);
        CHECK(volumes.size() == 1 && !game.ask(VOLUME, 3, volume) && game.ask(VOLUME, 5, volume));
        CHECK(!GAME_IsCheckpointRequested());
        game.call(VOLUME, 16, volume);
        CHECK(GAME_IsCheckpointRequested());
        GAME_CheckpointTaken();
        CHECK(!GAME_IsCheckpointRequested());
        game.call(VOLUME, 2, volume, nullptr, yes);
        game.call(VOLUME, 4, volume, nullptr, no);
        CHECK(walk(500, 0, 0) == "");

        DataValue who{};
        who.object = visitor = npc->m_scriptObject.Get();
        game.call(VOLUME, 0, volume); // nobody
        for (int i = 0; i < 2; ++i) game.call(VOLUME, 0, volume, nullptr, who);
        npc->position.x = 500;
        CHECK(walk(500, 0, 0) == "e0 i0 " && walk(500, 0, 0) == "i0 ");
        npc->isNew = true;
        CHECK(walk(500, 0, 0) == "e1 i1 ");
        npc->position.x = 1000;
        CHECK(walk(500, 0, 0) == "l0 ");
        npc->position.x = 500;
        game.call(VOLUME, 1, volume, nullptr, who);
        CHECK(walk(500, 0, 0) == "");

        { // what a fire does
            Object burning {};
            CharacterData character;
            character.health.max = 100;
            burning.character = &character;
            npc->object = &burning, npc->objectFamilyId = 0x53;
            HEALTH_InitNpc(npc, nullptr);
            auto burn = [&](DataValue& value) { game.call(VOLUME, 18, volume, nullptr, value); return HEALTH_Of(npc)->Total(); };
            gameTrackerX.seconds = 0.5f;
            CHECK(burn(who) == 100); // without harm
            data.peopleDamage = 20, data.playerDamage = 1000, data.damageType = 5;
            CHECK(burn(who) == 90 && burn(who) == 80);
            DataValue nobody{}, things{};
            things.object = thing->m_scriptObject.Get();
            CHECK(burn(nobody) == 80 && burn(things) == 80);
            gameTrackerX.seconds = 0;
            CHECK(burn(who) == 80); // paused
            gameTrackerX.seconds = 0.5f;
            PlayerPair::init();
            auto& burned = *PlayerPair::s_pair->getPlayer();
            burned.instance = npc; // counts as the player now
            burned.energy.Add(50, EnergyValues());
            data.playerDamage = 0, data.playerEnergy = 20;
            for (int i = 0; i < 2; ++i) game.call(VOLUME, 18, volume, nullptr, who);
            CHECK(burned.energy.Get() == 10);
            burned.instance = nullptr;
            PlayerPair::uninit_a();
            gameTrackerX.seconds = 0;
            place->introData = nullptr;
            burn(who);
            place->introData = &data;
            delete npc->userDataComponent;
            npc->userDataComponent = nullptr;
            npc->object = &plainObject, npc->objectFamilyId = 0;
        }
        game.call(VOLUME, 6, volume, nullptr, yes); // all that are made for it
        visitor = thing->m_scriptObject.Get();
        thing->position.x = 500;
        CHECK(walk(500, 0, 0) == "e0 i0 " && walk(500, 40000, 0) == "" && walk(500, 0, 0) == "i0 ");
        game.call(VOLUME, 6, volume, nullptr, no);

        game.call(VOLUME, 4, volume, nullptr, yes); // a script removes the volume, the second event does not happen
        visitor = player->m_scriptObject.Get();
        thing->position.x = 1000;
        walk(0, 0, 0);
        game.call(VOLUME, 6, volume, nullptr, yes); // the player is not one of the others
        who.object = visitor;
        game.call(VOLUME, 0, volume, nullptr, who);
        player->object = &specialObject;
        player->position.x = 500;
        CHECK(walk(500, 0, 0) == "E0 I0 " && walk(500, 0, 0) == "I0 ");
        player->object = &plainObject;
        game.call(VOLUME, 1, volume, nullptr, who);
        game.call(VOLUME, 6, volume, nullptr, no);
        walk(0, 0, 0);
        functions[10].nativeFunc = [](void* self, int32_t, DataValue* a, void*) { tell('E', a); static_cast<NsInstance*>(static_cast<ScriptObject*>(self))->m_instance = nullptr; };
        CHECK(walk(500, 0, 0) == "E0 " && walk(500, 0, 0) == "");

        { // planes
            auto* crossed = &game.type(PLANE)->blob->m_functions[0];
            for (uint32_t i : {8, 9}) crossed[i].flags |= Function::NATIVE, crossed[i].prototype->callType = 0;
            crossed[8].nativeFunc = [](void*, int32_t, DataValue* a, void*) { CHECK(a[0].object == visitor); seen += "X "; };
            crossed[9].nativeFunc = [](void*, int32_t, DataValue* a, void*) { CHECK(a[0].object == visitor); seen += "x "; };
            place->m_scriptObject = static_cast<NsInstance*>(game.type(PLANE)->CreateObject());
            ScriptObject* plane = place->m_scriptObject.Get();
            place->m_scriptObject->m_instance = place;
            place->position = place->oldPosition = Vector3 {0, 0, 200};
            place->objectFamilyId = 0;
            place->rotation.z = 0;
            data = {};
            data.halfSize[0] = 100, data.halfSize[1] = 7, data.halfSize[2] = 50; // across y
            npc->position = npc->oldPosition = thing->position = thing->oldPosition = Vector3 {0, -900, 0};
            player->isNew = npc->isNew = thing->isNew = false;
            visitor = player->m_scriptObject.Get();
            walk(0, -10, 0);
            CHECK(seen == "" && walk(0, 10, 0) == "X " && walk(0, 20, 0) == "" && walk(0, -10, 0) == "X " && walk(150, -10, 0) == "");
            CHECK(walk(150, 10, 0) == "" && walk(99, 10, 0) == "" && walk(99, -10, 0) == "X "); // beside it
            CHECK(walk(0, -10, 60) == "" && walk(0, 10, 60) == "" && walk(0, 10, -49) == "" && walk(0, -10, -49) == "X "); // above it
            data.oneSided = 1;
            std::string ways = walk(0, 10, 0);
            CHECK((ways + walk(0, -10, 0)) == "X " && (ways + walk(0, 10, 0) + walk(0, -10, 0)) == ways + "X "); // the same way each time
            data.oneSided = 0;
            place->position.y = -20; // like in retail, it does not notice whom it passes itself
            CHECK(walk(0, -10, 0) == "" && walk(0, -10, 0) == "");
            place->position.y = 0, walk(0, -10, 0);
            player->isNew = true; // put there
            CHECK(walk(0, 10, 0) == "");
            place->rotation.z = 1.5707964f;
            walk(-10, -10, 0);
            CHECK(walk(-10, 10, 0) == "" && walk(10, 0, 0) == "X ");
            place->rotation.z = 0;
            walk(0, -10, 0);

            CHECK(game.ask(PLANE, 1, plane) && game.ask(PLANE, 3, plane) && !game.ask(PLANE, 5, plane) && !game.ask(PLANE, 6, plane));
            game.call(PLANE, 7, plane, nullptr, yes);
            CHECK(game.ask(PLANE, 6, plane));
            game.call(PLANE, 2, plane, nullptr, no);
            CHECK(!game.ask(PLANE, 3, plane) && walk(0, 10, 0) == "");
            game.call(PLANE, 4, plane, nullptr, yes);
            visitor = thing->m_scriptObject.Get();
            thing->position.y = 10; // from -900, and it is no person
            CHECK(game.ask(PLANE, 5, plane) && walk(0, 10, 0) == "");
            thing->position = Vector3 {0, 10, 200}, walk(0, 10, 0);
            thing->position.y = -10;
            CHECK(walk(0, 10, 0) == "x ");
            game.call(PLANE, 0, plane, nullptr, no);
            thing->position.y = 10;
            CHECK(!game.ask(PLANE, 1, plane) && walk(0, 10, 0) == "");
            game.call(PLANE, 0, plane, nullptr, yes);
            data.halfSize[0] = NAN;
            thing->position.y = -10;
            CHECK(walk(0, 10, 0) == "");
            visitor = nullptr;
        }
        { // bodies
            GCPtr<ScriptObject> body(game.type(DEADBODY)->CreateObject());
            auto* script = static_cast<NsInstance*>(body.Get());
            CHECK(!game.ask(DEADBODY, 0, script) && !game.ask(DEADBODY, 1, script));
            dtp::LootItem item {};
            dtp::IntroDataDeadBody lies {dtp::IntroDataDeadBody::kType, 1, &item};
            npc->introData = &lies;
            script->m_instance = npc;
            CHECK(!game.ask(DEADBODY, 1, script)); // another family
            npc->objectFamilyId = dtp::IntroDataDeadBody::family;
            CHECK(!game.ask(DEADBODY, 0, script) && game.ask(DEADBODY, 1, script));
            lies.type = 0;
            CHECK(!game.ask(DEADBODY, 1, script));
            lies.type = dtp::IntroDataDeadBody::kType, lies.numItems = 0;
            CHECK(!game.ask(DEADBODY, 1, script));
            npc->introData = nullptr;
            CHECK(!game.ask(DEADBODY, 1, script));
            npc->objectFamilyId = 0;
            script->m_instance = nullptr;
        }
        InstanceManager::s_instances.clear();
        for (auto* i : {player, npc, thing, place}) {
            i->m_scriptObject = static_cast<NsInstance*>(nullptr);
            instances.erase(i->introUniqueID);
        }
        keepsOwner = nullptr;
        GarbageCollector::s_instance->Collect(); // the volumes leave the list
        CHECK(walk(500, 0, 0) == "");
        instance->position = Vector3 {11, 20, 30};
    }

    { // sound
        auto wait = [&](uint32_t method, void* sound, void* argument = nullptr) {
            std::unique_ptr<NativeSequence> sequence;
            DataValue a{};
            a.nativeValue = argument;
            game.call(SOUND, method, sound, &sequence, a);
            return sequence;
        };
        auto playing = [&](void* sound) { return game.ask(SOUND, 8, sound); };
        uint32_t atOnce[2] = {4};
        DataValue end{};
        end.nativeValue = atOnce;
        Value at(game.native(ANCHOR)), nowhere(game.native(ANCHOR)), silent(game.native(SOUND));
        game.call(INSTANCE, 7, self, at);
        CHECK(!wait(2, silent) && !wait(6, silent) && !playing(silent)); // without a sound
        game.call(SOUND, 5, silent, nullptr, end);
        game.call(SOUND, 10, silent);
        {
            Values v(game);
            CHECK(v.sound(SOUND1).m_refCount == 1);
            CHECK(!wait(1, v[SOUND1], nowhere) && !playing(v[SOUND1]) && !wait(1, v[SOUND1]));
            auto first = wait(1, v[SOUND1], at);
            CHECK(first && playing(v[SOUND1]) && first->IsActive() && !playing(v[SOUND2]));
            auto joined = wait(2, v[SOUND1]); // does not start again
            SOUND_Update(1);
            CHECK(first->IsActive() && joined->IsActive() && wait(6, v[SOUND1]));
            SOUND_Update(1);
            CHECK(!first->IsActive() && !joined->IsActive() && !playing(v[SOUND1]) && !wait(6, v[SOUND1]));
            UpdateScriptSounds();

            // A copy shares the sound, not only the record
            Value copy(game.native(SOUND));
            CHECK(!game.ask(SOUND, 0, v[SOUND1], copy));
            game.native(SOUND).CopyValue(copy, v[SOUND1]);
            CHECK(game.ask(SOUND, 0, v[SOUND1], copy) && v.sound(SOUND1).m_refCount == 1);
            game.call(SOUND, 4, copy);
            CHECK(playing(v[SOUND1]));
            game.call(SOUND, 5, v[SOUND1], nullptr, end);
            SOUND_Update(0);
            CHECK(!playing(copy));

            // Another object with the same script
            {
                Values w(game);
                CHECK(&w.sound(SOUND1) == &v.sound(SOUND1) && v.sound(SOUND1).m_refCount == 2);
                game.call(SOUND, 4, w[SOUND1]);
                game.call(SOUND, 4, v[SOUND2]);
                first = wait(6, w[SOUND1]);
                CHECK(playing(w[SOUND1]) && !playing(v[SOUND1]));
            } // its sound ends in its own way, which takes until the next update
            CHECK(v.sound(SOUND1).m_refCount == 1 && first->IsActive());
            SOUND_Update(0);
            CHECK(!first->IsActive() && playing(v[SOUND2]));

            first = wait(1, v[SOUND2], at);
            game.native(SOUND).CopyValue(silent, v[SOUND2]);
            game.call(SOUND, 10, v[SOUND1]);
        } // the last one ends immediately, because what it plays can go now
        CHECK(!playing(silent));
        game.call(SOUND, 4, silent); // refers to nothing anymore
        CHECK(!playing(silent));
        UpdateScriptSounds();
    }

    { // cinematic, as if none could be loaded
        Values v(game);
        Value none(game.native(CINEMATIC)), copy(game.native(CINEMATIC));
        uint8_t result = 7;
        DataValue yes{}, no{};
        yes.int8Value = 1;
        for (uint32_t i : {0, 2, 3, 4, 10, 11}) CHECK(!game.ask(CINEMATIC, i, v[CINEMATIC1]) && !game.ask(CINEMATIC, i, none));
        game.call(CINEMATIC, 1, v[CINEMATIC1], &result, no); CHECK(result == 0);
        game.call(CINEMATIC, 1, v[CINEMATIC1], &result, yes); CHECK(result == 1);
        game.call(CINEMATIC, 1, none, &result, yes); CHECK(result == 0);
        for (uint32_t i : {6, 7, 8}) game.call(CINEMATIC, i, v[CINEMATIC1]);
        game.call(CINEMATIC, 9, v[CINEMATIC1], nullptr, DataValue{});
        game.native(CINEMATIC).CopyValue(copy, v[CINEMATIC2]);
        CHECK(game.ask(CINEMATIC, 5, copy, v[CINEMATIC2]) && !game.ask(CINEMATIC, 5, copy, v[CINEMATIC1]) && !game.ask(CINEMATIC, 5, none, copy));
        for (uint32_t i : {12, 13, 14, 15}) {
            std::unique_ptr<NativeSequence> sequence;
            game.call(CINEMATIC, i, v[CINEMATIC1], &sequence);
            sequence->Process(4.5f);
            CHECK(sequence->IsActive());
            sequence->Process(0.5f);
            CHECK(!sequence->IsActive());
        }

        struct Host : CinematicHost {
            bool Open(CinematicId, uint32_t& frames) override { frames = 61; return true; }
            void Started(CinematicId) override {}
            bool UnitLoaded(uint16_t) override { return true; }
            void Happened(CinematicId, uint32_t, uint32_t) override {}
        } host;
        Cinematics cinematics(host);
        g_cinematics = &cinematics;
        const auto state = [&] { return int(game.ask(CINEMATIC, 2, v[CINEMATIC1])) + game.ask(CINEMATIC, 3, v[CINEMATIC1]) + game.ask(CINEMATIC, 4, v[CINEMATIC1]); };
        const auto wait = [&](uint32_t i, float frames) {
            std::unique_ptr<NativeSequence> sequence;
            DataValue arg{};
            arg.floatValue = frames;
            game.call(CINEMATIC, i, v[CINEMATIC1], &sequence, arg);
            return sequence;
        };
        game.call(CINEMATIC, 1, v[CINEMATIC1], &result, no); CHECK(result == 0 && state() == 0);
        CHECK(game.ask(CINEMATIC, 0, v[CINEMATIC1]) && state() == 2 && !game.ask(CINEMATIC, 2, v[CINEMATIC2]));
        game.call(CINEMATIC, 6, v[CINEMATIC1]); CHECK(state() == 2); // only stops one that plays
        game.call(CINEMATIC, 1, v[CINEMATIC1], &result, no); CHECK(result == 1 && state() == 2);
        auto start = wait(12, 0), after = wait(13, 30), before = wait(14, 16), end = wait(15, 0);
        const auto waiting = [&](float seconds) {
            int count = 0;
            for (auto* s : {&start, &after, &before, &end}) {
                if ((*s)->IsActive()) (*s)->Process(seconds);
                count += (*s)->IsActive();
            }
            return count;
        };
        CHECK(waiting(1) == 4);
        cinematics.Update(0); CHECK(state() == 3 && waiting(0) == 3 && !start->IsActive());
        cinematics.Update(1); CHECK(waiting(1) == 2 && !after->IsActive());
        cinematics.Update(.5f); CHECK(waiting(9) == 1 && !before->IsActive()); // no limit once it plays
        game.call(CINEMATIC, 6, v[CINEMATIC1]); CHECK(state() == 0 && waiting(0) == 0);
        game.ask(CINEMATIC, 0, v[CINEMATIC1]); game.call(CINEMATIC, 7, v[CINEMATIC1]); CHECK(state() == 0);
        g_cinematics = nullptr;
    }

    { // a sound follows its anchor
        dtp::SoundPlex plex{dtp::SoundPlex::SoundPlexSelector_Silence};
        float seconds = 3;
        plex.m_data = &seconds;
        dtp::ScriptSound record{plex, 1, 0};
        uint64_t value[1]{};
        auto& type = game.native(SOUND);
        type.InitValue(value, &record);
        Value at(game.native(ANCHOR));
        game.call(INSTANCE, 7, self, at);
        DataValue a{};
        a.nativeValue = at;
        game.call(SOUND, 3, value, nullptr, a);
        CHECK(gSoundPlexCollection.Find(&record.m_plex)->controls3d.position[0] == 11);
        instance->position.x = 12;
        UpdateScriptSounds();
        auto* owner = gSoundPlexCollection.Find(&record.m_plex);
        CHECK(owner->controls3d.position[0] == 12 && owner->controls3d.playbackType == 0x101);
        type.DestroyValue(value);
        CHECK(!gSoundPlexCollection.Find(&record.m_plex) && !record.m_refCount);
        instance->position.x = 13;
        UpdateScriptSounds();
    }
    object->m_instance = nullptr;
    keeps = nullptr;
    nobody = nullptr;
    GarbageCollector::s_instance->Collect();
    std::printf("%zu-bit game values passed\n", sizeof(void*) * 8);
}
