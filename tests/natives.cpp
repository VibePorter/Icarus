#include "render.h"
#include "cdcFile/FileHelpers.h"
#include "cdcNative/game/NsInstance.h"
#include "cdcResource/DTPDataSection.h"
#include "cdcResource/GenericSection.h"
#include "cdcScript/GarbageCollector.h"
#include "cdcScript/ScriptExec.h"
#include "cdcScript/ScriptStorage.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/Intro.h"
#include "cdcWorld/stream.h"
#include "game/DX3Player.h"
#include "game/ObjectiveManager.h"
#include "game/script/game/NativeMethods.h"

// Script methods that need the player, run on the engine's objectives and missions. There is no
// level here, so nothing is found in it.
std::vector<uint32_t> objectiveDatabase;
char* cdc::FSHelper_ReadFile(const char*) { return nullptr; }
const char* localstr_get(uint32_t) { return nullptr; }
Instance* Instance::Find(uint32_t) { return nullptr; }
dtp::Intro* IntroManager::FindIntroUniqueID(int32_t, int32_t*) { return nullptr; }
StreamUnit* STREAM_GetStreamUnitWithID(int32_t) { return nullptr; }
UserDataComponent* UserDataComponent::CreateIfNeeded(Instance*) { std::abort(); }

enum : uint32_t { MAIN = 1, SIDE = 2, FIRST = 3, SECOND = 4, SIDEFIRST = 5, MISSING = 99 };

static Part objective(uint32_t id, uint32_t mission) {
    Part part{7, id, std::vector<char>(0x34)};
    part.put(0x08, mission);
    return part;
}

static Part mission(uint32_t id, uint8_t flags) {
    Part part{7, id, std::vector<char>(8)};
    part.bytes[4] = char(flags);
    return part;
}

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
    // Without a player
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
    {
        SectionRecord record;
        auto file = build({mission(MAIN, 0), mission(SIDE, 1), objective(FIRST, MAIN), objective(SECOND, MAIN), objective(SIDEFIRST, SIDE)});
        drm::Plan plan;
        CHECK(drm::decode(file.data(), file.size(), plan));
        CHECK(record.load<storage>(plan, file.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));

        CHECK(state("objective", FIRST) == 0 && state("mission", MAIN) == 0);
        call("objective", 2, FIRST); // starts the mission too
        CHECK(state("objective", FIRST) == 1 && state("mission", MAIN) == 1 && state("objective", SECOND) == 0);
        call("objective", 4, FIRST);
        CHECK(state("objective", FIRST) == 3 && state("mission", MAIN) == 1); // the second one is open
        call("objective", 2, FIRST);
        CHECK(state("objective", FIRST) == 3); // completed ones do not start again
        call("objective", 3, FIRST);
        CHECK(state("objective", FIRST) == 3);
        call("objective", 7, FIRST); // unless forced
        CHECK(state("objective", FIRST) == 2);
        call("objective", 4, SECOND);
        CHECK(state("objective", SECOND) == 3 && state("mission", MAIN) == 3);

        call("mission", 8, SIDE);
        call("objective", 2, SIDEFIRST);
        CHECK(state("mission", SIDE) == 1 && state("objective", SIDEFIRST) == 1);
        call("mission", 9, SIDE); // forced, also with an open objective
        CHECK(state("mission", SIDE) == 3 && state("objective", SIDEFIRST) == 1);
        call("mission", 10, SIDE);
        CHECK(state("mission", SIDE) == 4);
        call("mission", 12, SIDE); // cancels its objectives
        CHECK(state("mission", SIDE) == 2 && state("objective", SIDEFIRST) == 2);
        call("mission", 11, SIDE);
        CHECK(state("mission", SIDE) == -1); // deleted
        call("objective", 6, SIDEFIRST);
        CHECK(state("objective", SIDEFIRST) == 2);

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
