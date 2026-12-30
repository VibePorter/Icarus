#include "render.h"
#include "cdcObjects/ObjectManager.h"
#include "cdcWorld/GameTracker.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/InstanceDrawable.h"
#include "cdcWorld/InstanceManager.h"
#include "cdcWorld/InstanceProcess.h"
#include "cdcWorld/InstncG2.h"
#include <algorithm>
#include <cmath>
#include <string>

// The timed updates of objects. Instances and families are stand-ins, their order, removal and movement are real.

using namespace cdc;

static std::string seen;
static uint32_t placed;
static uint32_t nextId = 1;
GameTracker gameTrackerX;
Instance::~Instance() {}
Instance* Instance::Find(uint32_t id) {
    for (Instance* i : InstanceManager::s_instances) if (uint32_t(i->introUniqueID) == id) return i;
    return nullptr;
}
void Instance::ReallyRemoveInstance() {
    seen += "x" + std::to_string(introUniqueID) + " ";
    auto& all = InstanceManager::s_instances;
    all.erase(std::find(all.begin(), all.end(), this));
    delete this;
}

namespace cdc {
ObjectManager* g_objectManager;
ObjectManager::ObjectManager() {
    preInit = [](Instance*, GameTracker*) { seen += "pre "; };
    postInit = [](Instance*, GameTracker*) { seen += "post "; };
    uninit = [](Instance*, GameTracker*) { seen += "gone "; };
}
void G2Instance_SetTransformsToIdentity(Instance*) { seen += "place "; }
void G2Instance_Place(Instance* instance, Vector3 const& position, Euler const&) {
    CHECK(&position == &instance->position);
    ++placed;
}
}

static Instance* create(uint16_t family, bool act = true) {
    Instance* instance = InstanceManager::CreateInstance2();
    instance->introUniqueID = nextId++;
    instance->objectFamilyId = family;
    instance->position = Vector3 {0, 0, 0};
    instance->rotation = Euler {};
    auto& component = instance->GetObjectComponent();
    component.SetInstance(instance);
    if (act) component.SetProcessFunctions();
    component.InstanceInit(act);
    return instance;
}

static void note(const char* what, Instance* instance) { seen += what + std::to_string(instance->introUniqueID) + " "; }
static std::string process(float seconds) {
    seen.clear();
    gameTrackerX.seconds = seconds;
    INSTANCE_ProcessAll(&gameTrackerX);
    return seen;
}

static Vector3 fly(float seconds, int frames) {
    static Matrix matrix;
    Instance* thing = create(99);
    thing->GetTransformComponent().m_matrix = &matrix;
    thing->ballisticComponent.m_vel = {4, 0, 35, 0};
    thing->ballisticComponent.m_accl = {0, 0, -2.5f, 0};
    placed = 0;
    gameTrackerX.seconds = seconds;
    for (int i = 0; i < frames; ++i) INSTANCE_MoveAll(&gameTrackerX);
    CHECK(placed == (seconds > 0 ? uint32_t(frames) : 0));
    const Vector3 result = thing->position;
    thing->ReallyRemoveInstance();
    return result;
}

int main() {
    ObjectManager manager;
    g_objectManager = &manager;
    manager.m_familyMap[2] = {
        [](Instance* i, GameTracker* g) { CHECK(g == &gameTrackerX); note("i", i); },
        [](Instance* i, GameTracker*) { note("u", i); },
        [](Instance* i, GameTracker* g) { CHECK(g->seconds == 0.5f || !g->seconds); note("p", i); },
        nullptr,
        [](Instance* i, GameTracker*) { note("a", i); }};
    manager.m_familyMap[3] = {}; // registered without functions, as most are

    // The family is looked up, its init runs between the two of the game
    Instance* first = create(2);
    CHECK(seen == "pre place i1 post " && first->GetObjectComponent().m_familyId == 2);
    seen.clear();
    create(3); create(99); // the second one is not registered
    CHECK(seen == "pre place post pre place post ");
    seen.clear();
    Instance* passive = create(2, false); // such as an instance that only shows something
    CHECK(seen == "pre place post " && !passive->GetObjectComponent().m_family.process);
    create(2);
    CHECK(process(0.5f) == "p1 p5 ");
    CHECK(process(0) == "p1 p5 "); // retail calls them then as well
    seen.clear();
    INSTANCE_AdditionalCollideAll(&gameTrackerX);
    CHECK(seen.empty()); // but not these
    gameTrackerX.seconds = 0.5f;
    INSTANCE_AdditionalCollideAll(&gameTrackerX);
    CHECK(seen == "a1 a5 ");
    seen.clear();
    first->GetObjectComponent().InstanceUninit(true);
    CHECK(seen == "u1 gone ");

    // Objects that remove themselves or others, also twice, and create new ones
    manager.m_familyMap[4].process = [](Instance* i, GameTracker*) {
        note("k", i);
        INSTANCE_PlainDeath(i);
        if (Instance* other = Instance::Find(5)) INSTANCE_PlainDeath(other);
        if (Instance* other = Instance::Find(1)) INSTANCE_PlainDeath(other);
        for (int n = 0; n < 100; ++n) create(3); // the list has to move
        create(2);
    };
    create(4); create(4); create(2);
    seen = process(0.5f);
    for (size_t at; (at = seen.find("pre place post ")) != std::string::npos;) seen.erase(at, 15);
    CHECK(seen == "p1 p5 k6 pre place i109 post k7 pre place i210 post p8 x6 x5 x1 x7 ");
    CHECK(process(0.5f) == "p8 p109 p210 ");
    // An id of an instance that is gone when its turn comes, such as after an unload
    Instance* late = Instance::Find(8);
    INSTANCE_PlainDeath(late);
    late->ReallyRemoveInstance();
    CHECK(process(0.5f) == "p109 p210 ");

    // The same way in the same time at each frame rate
    const Vector3 once = fly(1 / 15.f, 15), often = fly(1 / 240.f, 240), usual = fly(1 / 60.f, 60);
    CHECK(std::fabs(once.x - 120) < 0.01f && std::fabs(once.z - (35 * 30 - 1.25f * 900)) < 0.1f && !once.y);
    for (const Vector3& p : {often, usual}) CHECK(std::fabs(p.x - once.x) < 0.05f && std::fabs(p.z - once.z) < 0.1f);
    // A long frame counts as 1/15 s, and nothing moves while the game stands still
    CHECK(fly(0.25f, 1).x == fly(1 / 15.f, 1).x && fly(0, 3).x == 0);
    // Objects at rest and those without a model stay
    placed = 0;
    gameTrackerX.seconds = 0.01f;
    INSTANCE_MoveAll(&gameTrackerX);
    CHECK(!placed);
    Instance* bare = create(99);
    bare->ballisticComponent.m_vel = {1, 0, 0, 0};
    INSTANCE_MoveAll(&gameTrackerX);
    CHECK(!bare->position.x);

    while (!InstanceManager::s_instances.empty()) InstanceManager::s_instances.back()->ReallyRemoveInstance();
    std::puts("object updates passed");
}
