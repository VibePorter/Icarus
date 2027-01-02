#include "render.h"
#include "cdcNative/game/NsInstance.h"
#include "cdcScript/GarbageCollector.h"
#include "cdcObjects/ObjectManager.h"
#include "cdcResource/ResolveObject.h"
#include "cdcWorld/CollisionData.h"
#include "cdcWorld/CollisionWorld.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/InstanceDrawable.h"
#include "cdcWorld/InstanceManager.h"
#include "cdcWorld/Object.h"
#include "cdcWorld/StreamUnit.h"
#include "cdcWorld/stream.h"
#include <cmath>
#include <functional>
#include <map>
#include <memory>

// Collision of instances: people, robots, corpses, convex hulls, and things that move, vanish or overlap.
// The instances are stand-ins without a level, their data is loaded from synthetic files.

std::vector<Instance*> InstanceManager::s_instances;
StreamUnit StreamTracker[80];
static std::map<const MeshComponent*, dtp::Model*> models;
Instance* Instance::Find(uint32_t id) {
    for (Instance* i : InstanceManager::s_instances) if (uint32_t(i->introUniqueID) == id) return i;
    return nullptr;
}
uint32_t Instance::GetNumModels() { return models.count(&meshComponent) ? 1 : 0; }
Instance::~Instance() {}
InstanceDrawable::InstanceDrawable(Instance* i) : m_instance(i) {}
InstanceDrawable::~InstanceDrawable() {}
bool InstanceDrawable::QueryNoDraw() const { return flags & 1; }
void InstanceDrawable::GetBoundingVolume(BasicCullingVolume*) {}
void InstanceDrawable::draw(Matrix*, float) {}
bool InstanceDrawable::GetBoundingSphere(Vector*, float*) { return false; }
bool InstanceDrawable::GetBoundingBox(Vector*, Vector*) { return false; }
UserDataComponent* UserDataComponent::CreateIfNeeded(Instance*) { std::abort(); }
char pathPrefix[36]{};
namespace cdc {
dtp::Model* MeshComponent::GetBaseModel() { return models.at(this); }
ObjectTracker objects[604];
static std::map<uint32_t, ResolveObject*> files;
ResolveObject::ResolveObject(const char* path, decltype(m_it) it) : path(path), m_it(it) {}
ResolveObject::~ResolveObject() {}
}

static bool is(float a, float b, float e = 0.5f) { return std::fabs(a - b) < e; }
static uint32_t bits(float f) { uint32_t u; std::memcpy(&u, &f, 4); return u; }

// A file with one section
struct File {
    GenericSection generic;
    ResolveSection* handlers[16] = {&generic};
    std::vector<char> bytes;
    ResolveObject resolved{"", files.end()};
    char* base;
    explicit File(const Part& part) : bytes(build({part})) {
        drm::Plan plan;
        CHECK(drm::decode(bytes.data(), bytes.size(), plan));
        resolved.m_pRecord = std::make_unique<SectionRecord>();
        CHECK(resolved.m_pRecord->load<storage>(plan, bytes.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));
        base = static_cast<char*>(resolved.m_pRecord->get(0)->base());
    }
    const SectionRecord& record() const { return *resolved.m_pRecord; }
};

struct Writer {
    Part part{0, 1, {}};
    uint32_t add(const std::vector<uint32_t>& words) {
        const auto at = uint32_t(part.bytes.size());
        part.bytes.resize(at + words.size() * 4);
        for (size_t i = 0; i < words.size(); ++i) part.put(at + uint32_t(i) * 4, words[i]);
        return at;
    }
    uint32_t node(uint32_t kind, const std::vector<float>& values, int32_t a = -1, int32_t b = -1, uint32_t count = ~0u) {
        std::vector<uint32_t> words{0, 0, kind | (count == ~0u ? uint32_t(values.size()) : count) << 16, 0};
        for (float v : values) words.push_back(bits(v));
        const auto at = add(words);
        if (a >= 0) part.local(at, uint32_t(a));
        if (b >= 0) part.local(at + 4, uint32_t(b));
        return at;
    }
};

constexpr float meter = walkMetre;
enum : uint32_t { BLOCKS_ALL = 0x48 };

// An instance with one segment that moves
struct Thing {
    static inline uint32_t numThings;
    Instance* instance = new Instance();
    Object object{};
    dtp::ObjectBaseData data{};
    HInfo info{};
    Segment segments[2]{};
    dtp::Model model{};
    Matrix matrices[2] = {identity4x4, identity4x4};
    InstanceDrawable drawable{instance};
    explicit Thing(uint16_t family, uint32_t flags = BLOCKS_ALL, File* file = nullptr) {
        data.dword0 = flags;
        object.dtpData = &data;
        object.trackerID = uint16_t(++numThings);
        objects[object.trackerID].resolveObject = file ? &file->resolved : nullptr;
        if (file) data.TuneDataPtr = file->base;
        instance->introUniqueID = int32_t(1000 + numThings);
        instance->objectFamilyId = family;
        instance->object = &object;
        instance->instanceDrawable = &drawable;
        instance->transformComponent.m_matrix = matrices;
        segments[1].hInfo = &info;
        model.oldNumSegments = 2, model.oldSegmentList = segments;
        models[&instance->meshComponent] = &model;
        InstanceManager::s_instances.push_back(instance);
        COLLISION_InstancesMoved();
    }
    Thing(const Thing&) = delete;
    ~Thing() { remove(); }
    void remove() {
        if (!instance) return;
        auto& all = InstanceManager::s_instances;
        all.erase(std::find(all.begin(), all.end(), instance));
        models.erase(&instance->meshComponent);
        instance->instanceDrawable = nullptr, instance->transformComponent.m_matrix = nullptr;
        delete instance;
        instance = nullptr;
        COLLISION_InstancesMoved();
    }
    uint32_t id() const { return uint32_t(instance->introUniqueID); }
    void move(float x, float y, float z) {
        instance->position = Vector3 {x, y, z};
        matrices[1].m[3][0] = x, matrices[1].m[3][1] = y, matrices[1].m[3][2] = z;
        COLLISION_InstancesMoved();
    }
    void turn(float angle) {
        auto& m = matrices[1].m;
        m[0][0] = m[1][1] = std::cos(angle), m[0][1] = std::sin(angle), m[1][0] = -m[0][1];
        COLLISION_InstancesMoved();
    }
    void hide(bool hidden) { drawable.flags = hidden; COLLISION_InstancesMoved(); }
};

// How far a line along x gets, and who stopped it
static float look(float height, CollisionQuery::Purpose purpose = CollisionQuery::SIGHT, uint32_t expected = 0, float y = 0) {
    CollisionHit hit;
    const bool found = COLLISION_Line({0, y, height, 0}, {10 * meter, y, height, 0}, {purpose}, hit);
    CHECK(!found || !expected || hit.instance == expected);
    return found ? hit.fraction * 10 * meter : 0.f;
}
static float walk() { return COLLISION_Move(walkStanding.body, {0, 0, walkStanding.clearance, 0}, {10 * meter, 0, 0, 0}).x; }

static HBox box(float x, float y, float z, uint8_t rank = 0) { return {{x, y, z}, {0, 0, z / 2}, {0, 0, 0, 1}, {0x1100, rank}}; }

static Part traits(const std::vector<uint32_t>& list, uint32_t count) {
    Writer w;
    w.add({0x00530001, 0xB00B, 0, count});
    const auto at = w.add(list);
    if (!list.empty()) w.part.local(8, at);
    return w.part;
}

static void people() {
    File human(traits({1, 8}, 2)), robot(traits({1, 5}, 2));
    const float r = walkStanding.body.radius, stops = 5 * meter - 2 * r;
    {
        Thing person(0x53, BLOCKS_ALL, &human);
        HBox chest = box(40, 600, 60, 4);
        chest.position[2] = 1.2f * meter;
        person.info.numBoxes = 1, person.info.boxes = &chest;
        person.move(5 * meter, 0, 0);
        // Bodies meet the upright shape, and lines only the parts of the body
        CHECK(is(walk(), stops) && is(look(1.2f * meter, CollisionQuery::SIGHT, person.id()), 5 * meter - 20) && !look(0.6f * meter));
        CHECK(is(look(1.2f * meter, CollisionQuery::BEAM), 5 * meter - 20) && !look(0.6f * meter, CollisionQuery::MOVEMENT, 0, 2 * r));
        CHECK(is(look(meter, CollisionQuery::MOVEMENT, person.id()), 5 * meter - r) && !look(1.2f * meter, CollisionQuery::MOVEMENT, 0, 250));
        const uint32_t id = person.id();
        CollisionHit hit;
        CHECK(!COLLISION_Line({0, 0, 1.2f * meter, 0}, {10 * meter, 0, 1.2f * meter, 0}, {CollisionQuery::SIGHT, &id, 1}, hit) && hit.fraction == 1);
        chest.byte42 = 1;
        COLLISION_InstancesMoved();
        CHECK(look(1.2f * meter) && !look(1.2f * meter, CollisionQuery::BEAM));
        chest.byte42 = 0, chest.shape.rank = 0;
        COLLISION_InstancesMoved();
        CHECK(is(walk(), stops) && !look(1.2f * meter, CollisionQuery::MOVEMENT, 0, 250)); // parts of humans never stop bodies
        person.data.dword0 = 0;
        COLLISION_InstancesMoved();
        CHECK(is(walk(), stops) && !look(1.2f * meter)); // the upright one does not depend on the object

        // Spheres of characters are missed, those of things are not
        HSphere head {{0x1100, 9}, 0, 60, {0, 0, 500}};
        person.data.dword0 = BLOCKS_ALL;
        person.info = {};
        person.info.numSpheres = 1, person.info.spheres = &head;
        COLLISION_InstancesMoved();
        CHECK(!look(500));

        // They walk away, hide, and vanish
        person.move(3 * meter, 0, 0);
        CHECK(is(walk(), stops - 2 * meter));
        person.move(3 * meter, 0, 3 * meter);
        CHECK(is(walk(), 10 * meter));
        person.move(3 * meter, 0, 0);
        person.hide(true);
        CHECK(is(walk(), 10 * meter));
        person.hide(false);
        CHECK(is(walk(), stops - 2 * meter));
        person.move(NAN, 0, 0);
        CHECK(is(walk(), 10 * meter));
        person.move(3 * meter, 0, 0);
        models.erase(&person.instance->meshComponent); // no model
        COLLISION_InstancesMoved();
        CHECK(is(walk(), stops - 2 * meter));
        models[&person.instance->meshComponent] = &person.model;
        person.remove();
        CHECK(is(walk(), 10 * meter));
    }
    {   // the shapes of robots stop bodies too
        Thing guard(0x53, BLOCKS_ALL, &robot);
        HBox parts[] = {box(1000, 1000, 400), box(2000, 2000, 400, 4)};
        guard.info.numBoxes = 2, guard.info.boxes = parts;
        guard.move(6 * meter, 0, 0);
        CHECK(COLLISION_IsRobot(guard.object) && is(walk(), 6 * meter - 500 - r) && is(look(meter), 6 * meter - 1000));
        guard.data.dword0 = 0x40;
        COLLISION_InstancesMoved();
        CHECK(is(walk(), 6 * meter - 2 * r));
        // Traits from damaged files, or without one
        for (const Part& part : {traits({1, 5}, 3), traits({1, 5}, 0xFFFFFFFF), traits({5}, 0x40000001), traits({}, 0), traits({}, 2), traits({1, 5}, 1)}) {
            File bad(part);
            objects[guard.object.trackerID].resolveObject = &bad.resolved;
            guard.data.TuneDataPtr = bad.base;
            CHECK(!COLLISION_IsRobot(guard.object));
        }
        objects[guard.object.trackerID].resolveObject = &robot.resolved;
        CHECK(!COLLISION_IsRobot(guard.object)); // the data is not in that file
        guard.data.TuneDataPtr = nullptr;
        CHECK(!COLLISION_IsRobot(guard.object));
        objects[guard.object.trackerID].resolveObject = nullptr;
        CHECK(!COLLISION_IsRobot(guard.object));
        guard.object.trackerID = 604;
        CHECK(!COLLISION_IsRobot(guard.object));
        guard.object.trackerID = 1;
    }
    {   // the player does not stop himself, but is seen
        Thing player(3);
        HBox chest = box(40, 600, 600);
        player.info.numBoxes = 1, player.info.boxes = &chest;
        player.move(5 * meter, 0, 0);
        CHECK(is(walk(), 10 * meter) && is(look(meter), 5 * meter - 20));
    }
    {   // two in one place: out to the side
        Thing person(0x53);
        person.move(5 * meter, 0, 0);
        const CollideBody& body = walkStanding.body;
        const Vector inside {5 * meter, 0, walkStanding.clearance, 0};
        CHECK(!COLLISION_Fits(body, inside));
        const Vector out = COLLISION_Move(body, inside, {});
        CHECK(is(std::hypot(out.x - inside.x, out.y), 2 * r) && is(out.z, inside.z) && COLLISION_Fits(body, out));
        CHECK(is(COLLISION_Move(body, {5 * meter + 30, 0, walkStanding.clearance, 0}, {}).x, 5 * meter + 2 * r));
        Thing other(0x53); // and between two of them
        other.move(5 * meter + 3 * r, 0, 0);
        const Vector between = COLLISION_Move(body, {5 * meter + 1.5f * r, 1, walkStanding.clearance, 0}, {0, 3 * meter, 0, 0});
        CHECK(between.y > 2 * meter);
    }
}

// What a line for cover goes round
static void boxes() {
    Thing crate(0x20);
    HBox parts[] = {box(200, 400, 300), box(1000, 1000, 1000, 4)}; // the second one stops nobody
    HSphere knob {{0x1100, 0}, 0, 50, {0, 0, 300}};
    crate.info.numBoxes = 2, crate.info.boxes = parts;
    crate.info.numSpheres = 1, crate.info.spheres = &knob;
    crate.turn(0.5f);
    crate.move(1000, 2000, 30);
    CollideShape out;
    CHECK(COLLISION_Box(*crate.instance, out));
    CHECK(is(out.half[0], 100) && is(out.half[1], 200) && is(out.half[2], 175));
    CHECK(is(out.center.x, 1000) && is(out.center.y, 2000) && is(out.center.z, 205));
    CHECK(is(out.axes[0].x, std::cos(0.5f)) && is(out.axes[0].y, std::sin(0.5f)) && out.radius == 0);
    crate.hide(true);
    CHECK(!COLLISION_Box(*crate.instance, out));
    crate.hide(false);
    crate.data.dword0 = 0x40;
    COLLISION_InstancesMoved();
    CHECK(!COLLISION_Box(*crate.instance, out));
    Thing person(0x53); // the upright body belongs to no segment
    CHECK(!COLLISION_Box(*person.instance, out));
}

static void corpses() {
    Writer w;
    const auto solid = w.add({0x40C, 0, 0, 1}), soft = w.add({0x40C, 0, 0, 0xFFFFFF00}), other = w.add({0x40D, 0, 0, 1}), end = w.add({0x40C, 0, 0});
    File level(w.part);
    HBox parts[] = {box(200, 2000, 600), box(400, 2000, 600, 2)};
    Thing body(0x55, 0x6D);
    body.info.numBoxes = 2, body.info.boxes = parts;
    body.move(5 * meter, 0, 0);
    StreamTracker[7].used = 1, StreamTracker[7].resolveObject = &level.resolved;
    auto stops = [&](void* data) {
        body.instance->introData = data;
        COLLISION_InstancesMoved();
        CHECK(is(look(meter, CollisionQuery::SIGHT, body.id()), 5 * meter - 200)); // seen in any case
        const float at = walk();
        CHECK(is(at, 10 * meter) || is(at, 5 * meter - 100 - walkStanding.body.radius));
        return at < 9 * meter;
    };
    CHECK(stops(level.base + solid) && !stops(level.base + soft) && !stops(level.base + other) && !stops(level.base + end) && !stops(nullptr) && !stops(&body));
    StreamTracker[7].used = 0; // unloaded
    CHECK(!stops(level.base + solid));
    StreamTracker[7].resolveObject = nullptr;
}

static void floorOwners() {
    Thing platform(2), rounded(2);
    HBox floor = box(2 * meter, 2 * meter, 40);
    HCapsule cap{};
    cap.rotation[3] = 1;
    cap.shape.flags = 0x1100;
    cap.radius = 100;
    cap.length = 100;
    platform.info.numBoxes = 1, platform.info.boxes = &floor;
    rounded.info.numCapsules = 1, rounded.info.capsules = &cap;
    rounded.move(3 * meter, 0, 0);
    CollisionHit hit;
    CHECK(COLLISION_Floor({0, 0, 200, 0}, 300, hit) && hit.instance == platform.id() && hit.segment == 1);
    hit = {};
    CHECK(COLLISION_Floor({3 * meter, 0, 200, 0}, 300, hit) && hit.instance == rounded.id() && hit.segment == 1);
    hit = {};
    CHECK(!COLLISION_Floor({6 * meter, 0, 200, 0}, 300, hit) && hit.instance == 0);
    CollisionBodyGeometry geometry;
    COLLISION_BodyGeometry({-meter,-meter,-meter,0},{4*meter,meter,meter,0},
                           {CollisionQuery::MOVEMENT},geometry);
    CHECK(!geometry.triangles.empty() && !geometry.shapes.empty());
    for (const auto& triangle : geometry.triangles) CHECK(triangle.instance == platform.id());
    for (const auto& shape : geometry.shapes) CHECK(shape.instance == rounded.id());
    const auto saved = geometry.triangles.front().face.vertices[0];
    const uint32_t ignored = platform.id();
    CollisionBodyGeometry excluded;
    COLLISION_BodyGeometry({-meter,-meter,-meter,0},{4*meter,meter,meter,0},
                           {CollisionQuery::MOVEMENT,&ignored,1},excluded);
    CHECK(excluded.triangles.empty() && !excluded.shapes.empty());
    CHECK(geometry.triangles.front().face.vertices[0].x == saved.x);
    COLLISION_BodyGeometry({1,1,1,0},{-1,-1,-1,0},{CollisionQuery::MOVEMENT},excluded);
    CHECK(excluded.triangles.empty() && excluded.shapes.empty());
}

static void hulls() {
    const float inf = INFINITY;
    Writer w;
    const auto boxNode = w.node(1, {0, 0, 100, 0, 0, 0, 200, 300, 100});
    const auto turned = w.node(1, {10, 0, 0, 0, 0, 1.5707964f, 200, 300, 100}), tipped = w.node(1, {0, 0, 0, 0, 1.5707964f, 0, 200, 300, 100}),
        rolled = w.node(1, {0, 0, 0, 1.5707964f, 0, 0, 200, 300, 100});
    const auto low = w.node(3, {0, 0, 0, 0, 0, 0, 400}), high = w.node(3, {0, 0, 500, 0, 0, 0, 100});
    const auto cone = w.node(6, {50, 0, 0, 0, 0, 0}, int32_t(low), int32_t(high)), nested = w.node(6, {0, 0, 0, 0, 0, 0}, int32_t(cone), int32_t(boxNode));
    const uint32_t bad[] = {w.node(0, {0, 0, 0, 5}), w.node(2, {0, 0, 0, 0, 0, 0, 1, 1}), w.node(0xFFFF, {0, 0, 0, 0, 0, 0, 1, 1, 1}),
        w.node(1, {0, 0, 0, 0, 0, 0, 1, 1}), w.node(1, {0, 0, 0, 0, 0, 0, NAN, 1, 1}), w.node(3, {inf, 0, 0, 0, 0, 0, 1}),
        w.node(6, {0, 0, 0, 0, 0, 0}), w.node(6, {0, 0, 0, 0, 0, 0}, int32_t(low))};
    const auto loop = w.node(6, {0, 0, 0, 0, 0, 0});
    w.part.local(loop, loop), w.part.local(loop + 4, loop);
    // Records of 0x70 bytes at the place 100 0 0
    auto record = [&](int32_t geometry) {
        std::vector<uint32_t> words(0x70 / 4);
        words[0] = bits(100), words[7] = bits(1), words[0x54 / 4] = 0x1100;
        const auto at = w.add(words);
        if (geometry >= 0) w.part.local(at + 0x68, uint32_t(geometry));
        return at;
    };
    const auto boxHull = record(int32_t(boxNode)), nestedHull = record(int32_t(nested)), flatHull = record(int32_t(low)), nullHull = record(-1), loopHull = record(int32_t(loop));
    const auto cut = w.node(1, {0, 0}, -1, -1, 9);
    File file(w.part);

    std::vector<Vector> points;
    auto parse = [&](uint32_t at) { return COLLISION_HullPoints(file.record(), reinterpret_cast<uintptr_t>(file.base) + at, points); };
    auto extent = [&](float x, float y, float z) {
        CollideBounds b;
        for (const Vector& p : points) b.add(p);
        return is(b.max.x - b.min.x, 2 * x) && is(b.max.y - b.min.y, 2 * y) && is(b.max.z - b.min.z, 2 * z);
    };
    CHECK(parse(boxNode) && points.size() == 8 && extent(200, 300, 100) && parse(turned) && extent(300, 200, 100));
    CHECK(parse(tipped) && extent(100, 300, 200) && parse(rolled) && extent(200, 100, 300));
    CHECK(parse(cone) && points.size() == 48 && extent(400, 400, 250) && parse(nested) && points.size() == 56);
    for (uint32_t at : bad) CHECK(!parse(at) && points.empty());
    CHECK(!parse(loop) && !parse(cut) && !parse(uint32_t(w.part.bytes.size())) && !parse(boxNode + 2) && !parse(uint32_t(w.part.bytes.size()) - 8));
    CHECK(!COLLISION_HullPoints(file.record(), 0, points));

    Thing valve(2, BLOCKS_ALL, &file);
    auto use = [&](uint32_t at) {
        valve.info.numHulls = 1, valve.info.hulls = reinterpret_cast<HHull*>(file.base + at);
        COLLISION_InstancesMoved();
    };
    use(boxHull);
    valve.move(5 * meter, 0, 0);
    const float front = 5 * meter + 100 - 200, r = walkStanding.body.radius;
    CHECK(is(look(100, CollisionQuery::SIGHT, valve.id()), front) && !look(201) && is(walk(), front - r));
    valve.turn(1.5707964f); // around the segment, which also turns the place of the hull
    CHECK(is(look(100, CollisionQuery::BEAM), 5 * meter - 300) && !look(100, CollisionQuery::SIGHT, 0, 301) && look(100, CollisionQuery::SIGHT, 0, 299));
    valve.turn(0);
    valve.matrices[1].m[0][0] = 2; // scaled
    COLLISION_InstancesMoved();
    CHECK(is(look(100), 5 * meter + 200 - 400));
    valve.matrices[1].m[0][0] = -1; // mirrored, still solid from outside
    COLLISION_InstancesMoved();
    CHECK(is(look(100), 5 * meter - 300) && is(walk(), 5 * meter - 300 - r));
    valve.matrices[1].m[0][0] = 1;
    use(nestedHull);
    CHECK(is(look(1), 5 * meter + 150 - 400, 4) && is(look(499), 5 * meter + 150 - 100, 4) && is(look(250), 5 * meter + 150 - 250, 4) && !look(501));
    auto& flags = const_cast<HHull&>(*valve.info.hulls);
    flags.byte66 = 1;
    COLLISION_InstancesMoved();
    CHECK(look(100) && !look(100, CollisionQuery::BEAM));
    flags.byte66 = 0, flags.shape.rank = 3;
    COLLISION_InstancesMoved();
    CHECK(look(100) && is(walk(), 10 * meter));
    flags.shape.rank = 0;
    valve.hide(true);
    CHECK(!look(100) && is(walk(), 10 * meter));
    valve.hide(false);
    CHECK(look(100));
    for (uint32_t at : {flatHull, nullHull, loopHull}) {
        use(at);
        CHECK(!look(100) && !look(0) && is(walk(), 10 * meter));
    }
    use(boxHull);
    objects[valve.object.trackerID].resolveObject = nullptr; // the file is unloaded
    COLLISION_InstancesMoved();
    CHECK(!look(100));
    objects[valve.object.trackerID].resolveObject = &file.resolved;
    COLLISION_InstancesMoved();
    CHECK(is(look(100), front));
    const uint32_t wider = bits(300.f);
    std::memcpy(file.base + boxNode + 0x10 + 6 * 4, &wider, sizeof wider);
    COLLISION_InstancesMoved(); // geometry changed while the hull record stayed the same
    CHECK(is(look(100), front - 100));
    valve.remove();
    CHECK(!look(100));
}

// Rides on things, and what they do to somebody in their way
static void moving() {
    CollisionWalkSpace space;
    Walker walker;
    Thing lift(2);
    HBox floor = box(4 * meter, 4 * meter, 0.2f * meter);
    lift.info.numBoxes = 1, lift.info.boxes = &floor;
    const float top = 0.2f * meter, frame = 1 / 60.f;
    auto start = [&](float x, float y) {
        lift.turn(0);
        lift.move(0, 0, 0);
        walker.place({x, y, top + 10, 0});
        for (int i = 0; i < 20; ++i) walker.update(space, {}, frame);
        CHECK(walker.grounded && is(walker.position.z, top));
    };
    start(100, 0);
    for (int i = 1; i <= 120; ++i) { // up, and faster than anybody falls down again
        lift.move(0, 0, i <= 60 ? i * 30.f : (120 - i) * 60.f);
        walker.update(space, {}, frame);
        if (i == 60) CHECK(is(walker.position.z, 1800 + top));
        if (i <= 60) CHECK(walker.grounded && is(walker.position.z, i * 30.f + top));
        if (i > 60) CHECK(walker.grounded);
        if (i == 60) lift.move(0, 0, 3600), walker.place({100, 0, 3600 + top, 0}), walker.update(space, {}, frame);
    }
    CHECK(is(walker.position.z, top) && is(walker.position.x, 100));

    start(100, 0); // sideways, and turned around the middle
    for (int i = 1; i <= 60; ++i) lift.move(i * 20.f, 0, 0), walker.update(space, {}, frame);
    CHECK(is(walker.position.x, 1300, 2) && is(walker.position.y, 0) && walker.grounded);
    start(200, 0);
    for (int i = 1; i <= 90; ++i) lift.turn(i * 0.017453292f), walker.update(space, {}, frame);
    CHECK(is(walker.position.x, 0, 4) && is(walker.position.y, 200, 4));
    start(0, 0); // walks on it at the same time
    for (int i = 1; i <= 20; ++i) lift.move(0, i * 10.f, 0), walker.update(space, {{1, 0, 0, 0}}, frame);
    CHECK(walker.position.x > 200 && is(walker.position.y, 200, 2));

    start(0, 0); // jumps to another place: at most 5 m/s to the side, like retail
    lift.move(300, 0, 0);
    walker.update(space, {}, frame);
    CHECK(is(walker.position.x, 1580.278f / 60) && walker.grounded);
    start(0, 0);
    lift.matrices[1].m[0][0] = lift.matrices[1].m[1][1] = 0; // squashed: it has no shape anymore
    COLLISION_InstancesMoved();
    for (int i = 0; i < 5; ++i) walker.update(space, {}, frame);
    CHECK(!walker.grounded && std::isfinite(walker.position.x));
    for (const bool removed : {false, true}) { // gone from below the feet
        start(0, 0);
        if (removed) lift.remove(); else lift.hide(true);
        for (int i = 0; i < 5; ++i) walker.update(space, {}, frame);
        CHECK(!walker.grounded && walker.position.z < top && is(walker.position.x, 0));
        if (!removed) lift.hide(false);
    }

    // On a cart that takes him along to a wall, which holds him back
    Thing cart(2), wall(2), ground(2);
    HBox wallBox = box(100, 4 * meter, 4 * meter), groundBox = box(60 * meter, 60 * meter, 0.2f * meter);
    cart.info.numBoxes = 1, cart.info.boxes = &floor;
    wall.info.numBoxes = 1, wall.info.boxes = &wallBox;
    ground.info.numBoxes = 1, ground.info.boxes = &groundBox;
    ground.move(0, 0, -1.2f * meter);
    wall.move(3 * meter, 0, top + 20);
    walker.place({0, 0, top + 10, 0});
    for (int i = 0; i < 20; ++i) walker.update(space, {}, frame);
    for (int i = 1; i <= 200; ++i) cart.move(i * 10.f, 0, 0), walker.update(space, {}, frame);
    CHECK(is(walker.position.x, 3 * meter - 50 - walkStanding.body.radius, 2) && walker.grounded);

    // A leaf that swings through the place of somebody takes him along, and does not get him through the wall behind
    cart.remove();
    wall.move(3 * meter, 0, -meter);
    Thing door(2);
    HBox leaf {{2 * meter, 0.1f * meter, 2.2f * meter}, {meter, 0, 1.1f * meter}, {0, 0, 0, 1}, {0x1100}};
    door.info.numBoxes = 1, door.info.boxes = &leaf;
    door.move(0, 0, -meter);
    walker.place({400, 200, -meter + 5, 0});
    for (int i = 0; i < 20; ++i) walker.update(space, {}, frame);
    CHECK(walker.grounded && is(walker.position.y, 200));
    for (int i = 0; i <= 90; ++i) {
        door.turn(i * 0.017453292f);
        walker.update(space, {}, frame);
        CHECK(walker.position.x < 3 * meter - 50 - walkStanding.body.radius + 2);
        // In front of the leaf, or let through by it if there is no room
        const float a = i * 0.017453292f, side = walker.position.y * std::cos(a) - walker.position.x * std::sin(a);
        CHECK(side > 0.05f * meter + walkStanding.body.radius - 3);
    }
    CHECK(walker.position.x < 0 && walker.grounded);
    door.remove();

    // A press that comes down makes him crouch, and lets him up again
    Thing press(2);
    HBox plate = box(4 * meter, 4 * meter, meter);
    press.info.numBoxes = 1, press.info.boxes = &plate;
    walker.place({-2 * meter, 0, -meter + 5, 0});
    for (int i = 0; i < 100; ++i) press.move(-2 * meter, 0, std::max(3 * meter - i * 20.f, 0.2f * meter)), walker.update(space, {}, frame);
    CHECK(walker.crouched && walker.grounded && is(walker.position.z, -meter));
    for (int i = 0; i < 60; ++i) walker.update(space, {{-1, 0, 0, 0}}, frame);
    CHECK(!walker.crouched && walker.position.x < -4 * meter);
}

int main() {
    GarbageCollector::Create();
    people();
    boxes();
    corpses();
    floorOwners();
    hulls();
    moving();
    std::puts("Collision of instances passed");
}
