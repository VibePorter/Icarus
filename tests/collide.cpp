#include "cdcCollide/Walk.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); std::abort(); } } while (0)

// Lines and moving bodies against synthetic meshes and shapes. The tree is compared with a test of
// all faces.
using namespace cdc;

static std::mt19937 rng(7);
static float random(float a, float b) { return a + (b - a) * float(rng() / 4294967296.0); }
static Vector randomPoint(float r) { return {random(-r, r), random(-r, r), random(-r, r), 0}; }
static bool near(float a, float b, float e = 1e-3f) { return std::fabs(a - b) <= e; }
static bool near(VectorArg a, VectorArg b, float e = 1e-3f) { return near(a.x, b.x, e) && near(a.y, b.y, e) && near(a.z, b.z, e); }

struct TestMesh {
    std::vector<std::array<float, 3>> vertices;
    std::vector<CollisionFace> faces;
    std::vector<CollisionNode> nodes;
    CollisionMesh mesh{};
    CollisionMeshInstance instance{};

    void face(Vector a, Vector b, Vector c, uint8_t mask = 3, uint8_t flags = 0) {
        CollisionFace f{};
        const Vector* v[] = {&a, &b, &c};
        for (int i = 0; i < 3; ++i) {
            f.vertices[i] = uint16_t(vertices.size());
            vertices.push_back({v[i]->x, v[i]->y, v[i]->z});
        }
        f.mask = mask;
        f.flags = flags;
        faces.push_back(f);
    }
    void quad(Vector a, Vector b, Vector c, Vector d, uint8_t mask = 3) { face(a, b, c, mask); face(a, c, d, mask); }

    void node(uint32_t first, uint32_t count, uint16_t& depth, uint16_t level = 1) {
        const size_t at = nodes.size();
        depth = std::max(depth, level);
        CollisionNode n{};
        for (int i = 0; i < 3; ++i) {
            n.min[i] = INFINITY, n.max[i] = -INFINITY;
            for (uint32_t j = first; j < first + count; ++j)
                for (uint16_t v : faces[j].vertices) n.min[i] = std::min(n.min[i], vertices[v][i]), n.max[i] = std::max(n.max[i], vertices[v][i]);
        }
        nodes.push_back(n);
        if (count <= 3) {
            nodes[at].index = uint16_t(first);
            nodes[at].numFaces = uint8_t(count);
            return;
        }
        int axis = 0;
        for (int i = 1; i < 3; ++i) if (n.max[i] - n.min[i] > n.max[axis] - n.min[axis]) axis = i;
        std::nth_element(faces.begin() + first, faces.begin() + first + count / 2, faces.begin() + first + count,
            [&](const CollisionFace& a, const CollisionFace& b) { return vertices[a.vertices[0]][axis] < vertices[b.vertices[0]][axis]; });
        node(first, count / 2, depth, level + 1);
        nodes[at].index = uint16_t(nodes.size() - at);
        node(first + count / 2, count - count / 2, depth, level + 1);
    }

    CollisionMeshInstance& build(Vector position = {}) {
        nodes.clear();
        node(0, uint32_t(faces.size()), mesh.depth);
        mesh.vertices = reinterpret_cast<const float(*)[3]>(vertices.data());
        mesh.faces = faces.data();
        mesh.nodes = nodes.data();
        mesh.numVertices = uint32_t(vertices.size());
        mesh.numFaces = uint32_t(faces.size());
        mesh.numNodes = uint32_t(nodes.size());
        mesh.vertexFormat = 1;
        instance.position = position;
        instance.min = mesh.min = {nodes[0].min[0], nodes[0].min[1], nodes[0].min[2], 0};
        instance.max = mesh.max = {nodes[0].max[0], nodes[0].max[1], nodes[0].max[2], 0};
        instance.mesh = &mesh;
        return instance;
    }
};

// One wall at x = 0 that stops what comes from positive x
static void wall(TestMesh& m, float size = 10, uint8_t mask = 3) {
    m.quad({0, -size, -size, 0}, {0, size, -size, 0}, {0, size, size, 0}, {0, -size, size, 0}, mask);
}

static CollideHit line(const CollisionMeshInstance& mesh, Vector from, Vector to, uint8_t mask = 1) {
    CollideHit hit;
    const bool found = CollideLine(mesh, {}, from, to, mask, hit);
    CHECK(found == (hit.face != nullptr));
    return hit;
}

static void lines() {
    TestMesh m;
    wall(m);
    auto& w = m.build();
    CollideHit hit = line(w, {4, 1, 2, 0}, {-4, 1, 2, 0});
    CHECK(hit.face && near(hit.fraction, 0.5f) && near(hit.normal, {1, 0, 0, 0}));
    CHECK(!line(w, {-4, 1, 2, 0}, {4, 1, 2, 0}).face);                        // from behind
    CHECK(!line(w, {4, 1, 2, 0}, {1, 1, 2, 0}).face && !line(w, {4, 11, 2, 0}, {-4, 11, 2, 0}).face);
    CHECK(!line(w, {4, 1, 2, 0}, {4, 5, 5, 0}).face && !line(w, {4, 1, 2, 0}, {4, 1, 2, 0}).face); // along it, and no line
    CHECK(line(w, {0, 1, 2, 0}, {-1, 1, 2, 0}).fraction == 0);                // starts on it
    CHECK(line(w, {4, 3, 3, 0}, {-4, 3, 3, 0}).face);                         // the edge of both faces
    CHECK(line(w, {4, 1, 2, 0}, {-4, 1, 2, 0}, 2).face && !line(w, {4, 1, 2, 0}, {-4, 1, 2, 0}, 4).face);
    w.position = {100, 0, 0, 0};
    CHECK(!line(w, {4, 1, 2, 0}, {-4, 1, 2, 0}).face && near(line(w, {104, 1, 2, 0}, {96, 1, 2, 0}).fraction, 0.5f));
    hit = {};
    hit.fraction = 0.4f;                                                      // something else is closer
    CHECK(!CollideLine(w, {}, {104, 1, 2, 0}, {96, 1, 2, 0}, 1, hit) && hit.fraction == 0.4f);
    // The position is relative to the origin of the level
    const Vector origin{4000, -500, 60, 0};
    hit = {};
    CHECK(!CollideLine(w, origin, {104, 1, 2, 0}, {96, 1, 2, 0}, 1, hit));
    CHECK(CollideLine(w, origin, {4104, -499, 62, 0}, {4096, -499, 62, 0}, 1, hit) && near(hit.fraction, 0.5f) && near(hit.normal, {1, 0, 0, 0}));
    m.faces[0].flags = 0x18;
    m.faces[0].surface = 7;
    std::vector<CollideTriangle> found;
    CollideGather(w, origin, {90, -10, -10, 0}, {110, 10, 10, 0}, 1, found);
    CHECK(found.empty());
    CollideGather(w, origin, {4090, -510, 50, 0}, {4110, -490, 70, 0}, 1, found);
    CHECK(found.size() == 2 && near(found[0].vertices[0], {4100, -510, 50, 0}));
    CHECK(found[0].flags == 0x18 && found[0].surface == 7);
    w.flags = 2;                                                              // not supported
    CHECK(!line(w, {104, 1, 2, 0}, {96, 1, 2, 0}).face);

    TestMesh passes;
    passes.face({0, -9, -9, 0}, {0, 9, -9, 0}, {0, 0, 9, 0}, 3, CollisionFace::NO_LINES);
    CHECK(!line(passes.build(), {4, 0, 0, 0}, {-4, 0, 0, 0}).face);
    TestMesh empty;
    empty.instance.mesh = &empty.mesh;
    CHECK(!line(empty.instance, {4, 0, 0, 0}, {-4, 0, 0, 0}).face);
    empty.instance.mesh = nullptr;
    CHECK(!line(empty.instance, {4, 0, 0, 0}, {-4, 0, 0, 0}).face);
}

static void trees() {
    TestMesh m;
    for (int i = 0; i < 3000; ++i) {
        const Vector p = randomPoint(100);
        const Vector a = randomPoint(8), b = randomPoint(8);
        m.face(p, {p.x + a.x, p.y + a.y, p.z + a.z, 0}, {p.x + b.x, p.y + b.y, p.z + b.z, 0}, uint8_t(rng() % 4));
    }
    auto& instance = m.build({5, -3, 2, 0});
    CHECK(m.mesh.depth > 8);
    // The same faces in one leaf each, without a tree over them
    int hits = 0;
    for (int i = 0; i < 2000; ++i) {
        const Vector from = randomPoint(110), to = randomPoint(110);
        const CollideHit hit = line(instance, from, to);
        CollideHit best;
        for (const CollisionFace& f : m.faces) {
            CollisionNode one{{-INFINITY, -INFINITY, -INFINITY}, {INFINITY, INFINITY, INFINITY}, 0, 1};
            CollisionMesh single = m.mesh;
            single.faces = &f;
            single.nodes = &one;
            single.numFaces = single.numNodes = 1;
            CollisionMeshInstance alone = instance;
            alone.mesh = &single;
            CollideLine(alone, {}, from, to, 1, best);
        }
        CHECK(hit.face == best.face && hit.fraction == best.fraction);
        CHECK(!hit.face || (near(hit.normal.x * hit.normal.x + hit.normal.y * hit.normal.y + hit.normal.z * hit.normal.z, 1) &&
            hit.normal.x * (to.x - from.x) + hit.normal.y * (to.y - from.y) + hit.normal.z * (to.z - from.z) < 0));
        hits += hit.face != nullptr;
    }
    CHECK(hits > 200 && hits < 1990);

    // What is near a box
    for (int i = 0; i < 200; ++i) {
        const Vector p = randomPoint(100), min{p.x - 9, p.y - 9, p.z - 9, 0}, max{p.x + 9, p.y + 9, p.z + 9, 0};
        std::vector<CollideTriangle> found;
        CollideGather(instance, {}, min, max, 1, found);
        size_t expected = 0;
        for (const CollisionFace& f : m.faces) {
            bool in = f.mask & 1;
            for (int a = 0; a < 3; ++a) {
                float low = INFINITY, high = -INFINITY;
                for (uint16_t v : f.vertices) low = std::min(low, m.vertices[v][a]), high = std::max(high, m.vertices[v][a]);
                in &= low <= max.vec128[a] - instance.position.vec128[a] && high >= min.vec128[a] - instance.position.vec128[a];
            }
            expected += in;
        }
        CHECK(found.size() == expected);
    }

    // Damaged trees and faces must not lead outside of the arrays
    const auto nodes = m.nodes;
    const auto faces = m.faces;
    std::vector<CollideTriangle> found;
    for (int i = 0; i < 300; ++i) {
        m.nodes = nodes;
        m.faces = faces;
        for (int j = 0; j < 40; ++j) {
            m.nodes[rng() % std::min<size_t>(nodes.size(), 1 + i)].index = uint16_t(rng());
            m.nodes[rng() % nodes.size()].numFaces = uint8_t(rng());
            m.nodes[rng() % nodes.size()].max[rng() % 3] = NAN;
            m.faces[rng() % faces.size()].vertices[rng() % 3] = uint16_t(rng());
        }
        m.mesh.nodes = m.nodes.data();
        m.mesh.faces = m.faces.data();
        line(instance, randomPoint(110), randomPoint(110));
        found.clear();
        CollideGather(instance, {}, {-20, -20, -20, 0}, {20, 20, 20, 0}, 3, found);
    }
    CollisionNode chain[200]{}; // deeper than the stack, all of it in the way
    for (auto& n : chain) { for (int a = 0; a < 3; ++a) n.min[a] = -200, n.max[a] = 200; n.index = 2; }
    m.mesh.nodes = chain;
    m.mesh.numNodes = 200;
    line(instance, {50, 0, 0, 0}, {-50, 0, 0, 0});
    for (auto& n : chain) n.index = 0; // its own child
    CHECK(!line(instance, {50, 0, 0, 0}, {-50, 0, 0, 0}).face);
}

static CollideShape shape(Vector center, float yaw, Vector half, float radius = 0) {
    const float c = std::cos(yaw), s = std::sin(yaw);
    return {center, {{c, s, 0, 0}, {-s, c, 0, 0}, {0, 0, 1, 0}}, {half.x, half.y, half.z}, radius};
}

static float distanceTo(const CollideShape& s, VectorArg p) { // negative if inside
    float d[3], square = 0, deepest = -INFINITY;
    for (int i = 0; i < 3; ++i) {
        d[i] = 0;
        for (int j = 0; j < 3; ++j) d[i] += (p.vec128[j] - s.center.vec128[j]) * s.axes[i].vec128[j];
        const float out = std::fabs(d[i]) - (s.radius > 0 && i < 2 ? 0 : s.half[i]);
        square += std::max(out, 0.f) * std::max(out, 0.f);
        deepest = std::max(deepest, out);
    }
    return s.radius > 0 ? std::sqrt(square) - s.radius : square > 0 ? std::sqrt(square) : deepest;
}

static void shapes() {
    CollideHit hit;
    // So long that the sides of the triangle cannot be told any more: no hit, as in retail
    const CollideTriangle floor{{{0, 0, 0, 0}, {1, 0, 0, 0}, {1, 1, 0, 0}}};
    CHECK(CollideLine(floor, {.5f, .25f, 10, 0}, {.5f, .25f, -10, 0}, hit) && near(hit.fraction, .5f));
    hit = {};
    CHECK(!CollideLine(floor, {.5f, .25f, 10, 0}, {3e38f, 3e38f, -3e38f, 0}, hit) && hit.fraction == 1);
    const CollideShape box = shape({10, 0, 0, 0}, 1.5707964f, {1, 2, 3, 0}); // turned, so 2 along x
    CHECK(CollideLine(box, {0, 0, 0, 0}, {20, 0, 0, 0}, hit) && near(hit.fraction, 0.4f) && near(hit.normal, {-1, 0, 0, 0}));
    hit.fraction = 0.3f; // something else is closer
    CHECK(!CollideLine(box, {0, 0, 0, 0}, {20, 0, 0, 0}, hit) && hit.fraction == 0.3f);
    hit = {};
    CHECK(!CollideLine(box, {10, 0, 0, 0}, {20, 0, 0, 0}, hit) && !CollideLine(box, {0, 1.1f, 0, 0}, {20, 1.1f, 0, 0}, hit));
    CHECK(!CollideLine(box, {0, 0, 0, 0}, {-20, 0, 0, 0}, hit) && !CollideLine(box, {0, 0, 0, 0}, {7.9f, 0, 0, 0}, hit) && hit.fraction == 1);
    const CollideShape pillar = shape({10, 0, 0, 0}, 0, {0, 0, 3, 0}, 1);
    CHECK(CollideLine(pillar, {0, 0, 2, 0}, {20, 0, 2, 0}, hit) && near(hit.fraction, 0.45f) && near(hit.normal, {-1, 0, 0, 0}));
    hit = {};
    CHECK(CollideLine(pillar, {10, 0, 10, 0}, {10, 0, 0, 0}, hit) && near(hit.fraction, 0.6f) && near(hit.normal, {0, 0, 1, 0}));
    hit = {};
    CHECK(!CollideLine(pillar, {0, 0, 4.1f, 0}, {20, 0, 4.1f, 0}, hit) && !CollideLine(pillar, {10, 0, 2, 0}, {30, 0, 2, 0}, hit));

    int hits = 0;
    for (int i = 0; i < 4000; ++i) { // compared with small steps along the line
        const CollideShape s = shape(randomPoint(3), random(0, 6), {random(.5f, 3), random(.5f, 3), random(0, 3), 0}, i % 2 ? random(.5f, 2) : 0);
        const Vector from = randomPoint(10), to = randomPoint(5);
        if (distanceTo(s, from) <= 0.01f) continue;
        hit = {};
        const bool found = CollideLine(s, from, to, hit);
        auto at = [&](float t) { return Vector{from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t, from.z + (to.z - from.z) * t, 0}; };
        if (found) CHECK(near(distanceTo(s, at(hit.fraction)), 0, 0.01f));
        for (int j = 0; j <= 100; ++j) CHECK(j * 0.01f > hit.fraction || distanceTo(s, at(j * 0.01f)) > -0.01f);
        hits += found;
    }
    CHECK(hits > 400);

    CHECK(CollideNear(box, {7, -1, -1, 0}, {8.1f, 1, 1, 0}) && !CollideNear(box, {5, -1, -1, 0}, {7.9f, 1, 1, 0}));
    CHECK(CollideNear(pillar, {0, 0, 0, 0}, {9.1f, 1, 9, 0}) && !CollideNear(pillar, {0, 0, 4.1f, 0}, {9.1f, 1, 9, 0}));

    for (bool mirrored : {false, true}) { // the front of all sides of a box is outside
        CollideShape b = box;
        if (mirrored) b.axes[0] = {-b.axes[0].x, -b.axes[0].y, -b.axes[0].z, 0};
        std::vector<CollideTriangle> sides;
        CollideAddBox(b, sides);
        CHECK(sides.size() == 12);
        TestMesh m;
        for (auto& t : sides) m.face(t.vertices[0], t.vertices[1], t.vertices[2]);
        m.build();
        for (int i = 0; i < 500; ++i) {
            Vector from = randomPoint(10), to = randomPoint(3);
            from.x += 10, to.x += 10;
            if (distanceTo(b, from) <= 0.01f) continue;
            CollideHit a, c;
            CollideLine(b, from, to, a);
            CollideLine(m.instance, {}, from, to, 1, c);
            CHECK(near(a.fraction, c.fraction));
        }
    }
}

constexpr CollideBody body{1, 6};
struct Room {
    std::vector<CollideTriangle> triangles;
    std::vector<CollideShape> capsules;
    void add(TestMesh& m) { CollideGather(m.build(), {}, {-1e6f, -1e6f, -1e6f, 0}, {1e6f, 1e6f, 1e6f, 0}, 1, triangles); }
    Vector move(Vector from, Vector delta) const { return CollideMove(body, from, delta, triangles, capsules); }
};

static void moves() {
    Room room;
    CHECK(near(room.move({1, 2, 3, 0}, {4, 5, 6, 0}), {5, 7, 9, 0}));
    CHECK(near(room.move({}, {1000, 0, 0, 0}), {256, 0, 0, 0})); // the limit
    CHECK(near(room.move({1, 2, 3, 0}, {NAN, 0, 0, 0}), {1, 2, 3, 0}) && near(room.move({1, 2, 3, 0}, {INFINITY, 0, 0, 0}), {1, 2, 3, 0}));
    CHECK(near(CollideMove({0, 1}, {1, 2, 3, 0}, {4, 0, 0, 0}, {}, {}), {1, 2, 3, 0}));

    TestMesh m;
    wall(m, 100);
    room.add(m);
    CHECK(near(room.move({5, 0, 0, 0}, {-3, 0, 0, 0}), {2, 0, 0, 0}));
    CHECK(near(room.move({5, 0, 0, 0}, {-30, 0, 0, 0}), {1, 0, 0, 0}));    // stops at the wall
    CHECK(near(room.move({5, 0, 0, 0}, {-30, 20, 0, 0}), {1, 20, 0, 0}));  // slides along
    CHECK(near(room.move({5, 0, 0, 0}, {-250, 0, 0, 0}), {1, 0, 0, 0}));   // does not jump over it
    CHECK(near(room.move({-5, 0, 0, 0}, {30, 0, 0, 0}), {25.5f, 0, 0, 0}, 0.51f)); // from behind, it helps along
    CHECK(near(room.move({0.6f, 0, 0, 0}, {}), {1, 0, 0, 0}));             // pushed out
    CHECK(near(room.move({5, 0, 0, 0}, {-3, 0, 0, 0}), {2, 0, 0, 0}));

    {   // a body whose middle lies exactly in a face, as at the hinge of a door, does not fit but gets out to the front
        Room door;
        CollideAddBox(shape({0, 0, 0, 0}, 0, {4, 0.2f, 50, 0}), door.triangles);
        const CollideBody body{1, 6};
        for (const float x : {0.f, -4.f, 4.f}) for (const float y : {0.2f, -0.2f}) {
            const Vector at{x, y, 0, 0};
            CHECK(!CollideFits(body, at, door.triangles, {}));
            const float out = y > 0 ? 1.f : -1.f;
            for (const float along : {0.f, 9.f, -9.f}) if (along * x >= 0) CHECK(CollideMove(body, at, {along, out * 5, 0, 0}, door.triangles, {}).y * out > 1.19f);
        }
        CHECK(CollideFits(body, {0, 1.2f, 0, 0}, door.triangles, {}) && CollideFits(body, {5, 0, 0, 0}, door.triangles, {}));
        CHECK(!CollideFits(body, {0, 0.2f, 47, 0}, door.triangles, {}) && CollideFits(body, {0, 0.2f, 50, 0}, door.triangles, {}));
        CHECK(near(CollideMove(body, {0, 1.3f, 0, 0}, {0, -9, 0, 0}, door.triangles, {}), {0, 1.2f, 0, 0})); // still closed
    }
    {   // a floor, and a step that is low enough for the round end
        Room stairs;
        TestMesh floor;
        floor.quad({-50, -50, 0, 0}, {50, -50, 0, 0}, {50, 50, 0, 0}, {-50, 50, 0, 0});
        stairs.add(floor);
        CHECK(near(stairs.move({0, 0, 3, 0}, {0, 0, -20, 0}), {}) && near(stairs.move({0, 0, 0.1f, 0}, {5, 0, -5, 0}), {5, 0, 0, 0}));
        CollideAddBox(shape({10, 0, 0, 0}, 0, {5, 20, 0.3f, 0}), stairs.triangles);
        const Vector up = stairs.move({0, 0, 0, 0}, {10, 0, 0, 0});
        CHECK(up.x > 9 && near(up.z, 0.3f, 0.02f));
        CollideAddBox(shape({-10, 0, 0, 0}, 0, {5, 20, 3, 0}), stairs.triangles);
        CHECK(near(stairs.move({0, 0, 0, 0}, {-10, 0, 0, 0}), {-4, 0, 0, 0}, 0.01f));
        CollideAddBox(shape({0, 30, 9, 0}, 0, {20, 5, 4, 0}), stairs.triangles); // too low to walk under
        CHECK(near(stairs.move({0, 20, 0, 0}, {0, 10, 0, 0}).y, 24, 0.6f));
    }
    {   // a thin closed door in a doorway, then the open one
        Room doorway;
        CollideAddBox(shape({0, 12, 5, 0}, 0, {1, 10, 5, 0}), doorway.triangles);
        CollideAddBox(shape({0, -12, 5, 0}, 0, {1, 10, 5, 0}), doorway.triangles);
        CHECK(near(doorway.move({5, 0.3f, 0, 0}, {-10, 0, 0, 0}), {-5, 0.3f, 0, 0}));
        Room closed = doorway;
        CollideAddBox(shape({0, 0, 5, 0}, 0, {0.05f, 2, 5, 0}), closed.triangles);
        CHECK(near(closed.move({5, 0, 0, 0}, {-10, 0, 0, 0}), {1.05f, 0, 0, 0}));
        CHECK(near(closed.move({-5, 0, 0, 0}, {10, 0, 0, 0}), {-1.05f, 0, 0, 0}));
        CHECK(near(closed.move({0.5f, 0, 0, 0}, {}), {1.05f, 0, 0, 0})); // a door closes on somebody
    }
    {   // around a pillar and over a ball
        Room round;
        round.capsules = {shape({10, 0, 0, 0}, 0, {0, 0, 20, 0}, 2)};
        CHECK(near(round.move({0, 0, 0, 0}, {20, 0, 0, 0}), {7, 0, 0, 0}));
        const Vector past = round.move({0, 1, 0, 0}, {20, 0, 0, 0});
        CHECK(past.y > 2.5f && past.x > 10);
    }
    {   // where it does not fit
        Room low;
        CollideAddBox(shape({0, 0, -1, 0}, 0, {50, 50, 1, 0}), low.triangles);
        CollideAddBox(shape({0, 0, 6.7f, 0}, 0, {50, 50, 1, 0}), low.triangles);
        CHECK(near(low.move({0, 0, 0.1f, 0}, {3, 0, 0, 0}), {3, 0, 0.1f, 0}));
        CollideAddBox(shape({10, 0, 0, 0}, 0, {1, 50, 9, 0}), low.triangles);
        Vector at{0, 0, 0.1f, 0};
        for (int i = 0; i < 100; ++i) at = low.move(at, {0.5f, 0, 0, 0}); // freely, but not through walls
        CHECK(at.x > 7 && at.x < 9.01f);
        // Squeezed against a thin wall by something behind it
        Room tight;
        TestMesh thin;
        wall(thin, 50);
        tight.add(thin);
        CollideAddBox(shape({1.6f, 0, 0, 0}, 0, {0.5f, 50, 9, 0}), tight.triangles);
        for (int i = 0; i < 200; ++i) {
            const Vector from{random(0.05f, 1), random(-5, 5), 0, 0};
            Vector now = from;
            for (int j = 0; j < 20; ++j) now = tight.move(now, randomPoint(1));
            CHECK(now.x > -0.01f);
        }
    }

    // Nobody leaves a closed room, however they run
    Room closed;
    const float r = 20;
    const Vector c[] = {{-r, -r, 0, 0}, {r, -r, 0, 0}, {r, r, 0, 0}, {-r, r, 0, 0}, {-r, -r, 15, 0}, {r, -r, 15, 0}, {r, r, 15, 0}, {-r, r, 15, 0}};
    TestMesh box;
    box.quad(c[0], c[1], c[2], c[3]);
    box.quad(c[7], c[6], c[5], c[4]);
    box.quad(c[0], c[4], c[5], c[1]);
    box.quad(c[1], c[5], c[6], c[2]);
    box.quad(c[2], c[6], c[7], c[3]);
    box.quad(c[3], c[7], c[4], c[0]);
    closed.add(box);
    CHECK(closed.triangles.size() == 12);
    CollideAddBox(shape({8, 3, 3, 0}, 0.7f, {3, 1, 9, 0}), closed.triangles);
    closed.capsules = {shape({-8, -3, 5, 0}, 0, {0, 0, 9, 0}, 1.5f)};
    Vector at{0, 0, 1, 0};
    float moved = 0;
    for (int i = 0; i < 5000; ++i) {
        const Vector to = closed.move(at, randomPoint(i % 10 ? 4.f : 200.f));
        moved += std::fabs(to.x - at.x) + std::fabs(to.y - at.y);
        at = to;
        CHECK(std::fabs(at.x) < r - 0.97f && std::fabs(at.y) < r - 0.97f && at.z > -0.03f && at.z < 9.03f);
        const Vector middle{at.x, at.y, at.z + 3, 0};
        CHECK(distanceTo(shape({8, 3, 3, 0}, 0.7f, {3, 1, 9, 0}), middle) > 0.9f);
        CHECK(distanceTo(closed.capsules[0], middle) > 0.9f);
    }
    CHECK(moved > 5000);
}

// Walking, in metres and seconds
struct Ground : WalkSpace {
    std::vector<CollideTriangle> triangles;
    std::vector<CollideShape> capsules;
    Walker walker;
    float highest = 0; // of the feet since the last run

    static Vector metres(float x, float y, float z) { return {x * walkMetre, y * walkMetre, z * walkMetre, 0}; }
    void box(float x0, float x1, float y0, float y1, float z0, float z1) {
        CollideAddBox(shape(metres((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2), 0, metres((x1 - x0) / 2, (y1 - y0) / 2, (z1 - z0) / 2)), triangles);
    }
    void quad(Vector a, Vector b, Vector c, Vector d) { triangles.push_back({{a, b, c}}); triangles.push_back({{a, c, d}}); }
    void slope(float x, float degrees) { // rises along x, 20 long and wide
        const float a = degrees * 3.14159265f / 180, dx = 20 * std::cos(a), dz = 20 * std::sin(a);
        quad(metres(x, -10, 0), metres(x + dx, -10, dz), metres(x + dx, 10, dz), metres(x, 10, 0));
    }

    Vector move(const CollideBody& b, VectorArg from, VectorArg delta) override { return CollideMove(b, from, delta, triangles, capsules); }
    bool floor(VectorArg from, float depth, CollideHit& hit) override {
        bool found = false;
        for (const CollideTriangle& t : triangles) found |= CollideLine(t, from, {from.x, from.y, from.z - depth, 0}, hit);
        for (const CollideShape& s : capsules) found |= CollideLine(s, from, {from.x, from.y, from.z - depth, 0}, hit);
        return found;
    }
    bool fits(const CollideBody& b, VectorArg at) override { return CollideFits(b, at, triangles, capsules); }

    void place(float x, float y, float z) { walker.place(metres(x, y, z)); }
    void run(float seconds, float x = 0, float y = 0, bool sprint = false, bool crouch = false, bool jump = false, float frame = 1 / 60.f) {
        highest = -INFINITY;
        for (float t = 0; t < seconds - frame / 2; t += frame, jump = false) {
            walker.update(*this, {{x, y, 0, 0}, sprint, crouch, jump}, frame);
            highest = std::max(highest, walker.position.z / walkMetre);
        }
    }
    Vector at() const { return metres(walker.position.x / walkMetre / walkMetre, walker.position.y / walkMetre / walkMetre, walker.position.z / walkMetre / walkMetre); }
};

static void hulls() {
    // Every point is behind all faces, and a line gets to the same place as with the shape itself
    std::vector<CollideTriangle> faces;
    auto inside = [&](VectorArg p, float e) {
        for (const auto& t : faces) {
            const Vector a = t.vertices[0], b = t.vertices[1], c = t.vertices[2];
            const Vector u{b.x - a.x, b.y - a.y, b.z - a.z, 0}, v{c.x - a.x, c.y - a.y, c.z - a.z, 0};
            const Vector n{u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x, 0};
            if (((p.x - a.x) * n.x + (p.y - a.y) * n.y + (p.z - a.z) * n.z) / std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z) > e) return false;
        }
        return true;
    };
    for (int i = 0; i < 300; ++i) {
        const CollideShape s = shape(randomPoint(5), random(-3, 3), {random(0.5f, 4), random(0.5f, 4), random(0.5f, 4), 0});
        std::vector<Vector> points;
        for (int k = 0; k < 8 + i % 60; ++k) { // the corners first, last or in between, and points inside or on the sides
            Vector p = s.center;
            for (int j = 0; j < 3; ++j) {
                const float h = k < 8 ? (k >> j & 1 ? 1.f : -1.f) : i % 3 ? random(-1, 1) : float(int(rng() % 3) - 1);
                for (int x = 0; x < 3; ++x) p.vec128[x] += s.axes[j].vec128[x] * s.half[j] * h;
            }
            points.push_back(p);
        }
        std::shuffle(points.begin(), points.end(), rng);
        faces.clear();
        CHECK(CollideAddHull(points, faces) && faces.size() >= 12);
        for (const Vector& p : points) CHECK(inside(p, 0.01f));
        for (int k = 0; k < 20; ++k) {
            const Vector from = randomPoint(15), to = randomPoint(15);
            CollideHit a, b;
            const bool expected = CollideLine(s, from, to, a);
            for (const auto& t : faces) CollideLine(t, from, to, b);
            CHECK(near(a.fraction, b.fraction, 0.02f) || (!expected && distanceTo(s, from) < 0.01f));
        }
    }
    // Round ones, and what has no inside
    std::vector<Vector> ball, bad;
    for (int i = 0; i < 400; ++i) {
        Vector p = randomPoint(1);
        const float length = std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z);
        ball.push_back({p.x / length, p.y / length, p.z / length, 0});
    }
    faces.clear();
    CHECK(CollideAddHull(ball, faces) && faces.size() == 2 * 400 - 4 && !inside({1.1f, 0, 0, 0}, 0.01f));
    const size_t size = faces.size();
    auto refuses = [&] { return !CollideAddHull(bad, faces) && faces.size() == size; };
    CHECK(refuses());
    bad.assign(20, {1, 2, 3, 0});
    CHECK(refuses());
    for (int i = 0; i < 20; ++i) bad[i].x = float(i);
    CHECK(refuses());
    for (int i = 0; i < 20; ++i) bad[i].y = float(i * i);
    CHECK(refuses());
    for (const float v : {NAN, INFINITY, 1e30f}) {
        bad = ball;
        bad[7].y = v;
        CHECK(refuses());
    }
    bad.assign(collideMaxHullPoints + 1, {});
    CHECK(refuses());

    CollideBounds bounds;
    CHECK(!bounds.touches({}, {1, 1, 1, 0}, 1) && !bounds.touches({-1, -1, -1, 0}, {1, 1, 1, 0}));
    bounds.add(shape({8, 0, 0, 0}, 0, {1, 2, 3, 0}, 0));
    bounds.add(Vector {10, 0, 0, 0});
    CHECK(near(bounds.min, {7, -2, -3, 0}) && near(bounds.max, {10, 2, 3, 0}));
    CHECK(bounds.touches({0, 0, 0, 0}, {20, 0, 0, 0}, 0.36f) && !bounds.touches({0, 0, 0, 0}, {20, 0, 0, 0}, 0.34f));
    CHECK(bounds.touches({8, 0, 0, 0}, {8, 0, 0, 0}, 1) && !bounds.touches({0, 2.1f, 0, 0}, {20, 2.1f, 0, 0}, 1));
    CHECK(bounds.touches({0, 0, 0, 0}, {7, 9, 9, 0}) && !bounds.touches({0, 0, 0, 0}, {6.9f, 9, 9, 0}));
}

static void sliding() {
    Ground g;
    g.box(-100, 100, -100, 100, -1, 0);
    g.box(2, 5, -5, 5, 0, 3);
    g.place(0, 0, 0);
    const Vector far = Ground::metres(1, 1, 7);
    g.walker.slide(g, far, 100);
    CHECK(near(g.at(), {})); // in the air
    g.run(0.2f);
    g.walker.slide(g, far, 0.1f * walkMetre);
    CHECK(near(std::hypot(g.at().x, g.at().y), 0.1f, 1e-3f) && near(g.at().x, g.at().y, 1e-3f) && near(g.at().z, 0, 1e-3f));
    g.walker.slide(g, far, 100 * walkMetre);
    CHECK(near(g.at(), {1, 1, 0, 0}, 1e-3f));
    g.walker.slide(g, Ground::metres(3, 1, 0), 100 * walkMetre); // into the wall
    CHECK(near(g.at(), {2 - 94.817f / walkMetre, 1, 0, 0}, 0.01f));
    const Vector there = g.at();
    for (const float v : {NAN, INFINITY}) g.walker.slide(g, {v, 0, 0, 0}, 100);
    for (const float v : {NAN, -1.f, 0.f}) g.walker.slide(g, {}, v);
    CHECK(near(g.at(), there));
}

static void walking() {
    const float r = 0.301f;
    {   // falling, speeds and jumping
        Ground g;
        g.box(-100, 100, -100, 100, -1, 0);
        g.place(0, 0, 5);
        g.run(0.5f);
        CHECK(!g.walker.grounded && near(g.at().z, 5 - 16.3f * 0.125f, 0.02f));
        g.run(0.5f);
        CHECK(g.walker.grounded && near(g.at(), {}, 1e-3f) && near(g.walker.eyes().z / walkMetre, 1.87f, 0.05f));
        g.run(1);
        CHECK(near(g.walker.eyes().z / walkMetre, 1.87f, 1e-3f));
        for (const float frame : {1 / 144.f, 1 / 60.f, 1 / 20.f, 1 / 5.f}) { // as far at each frame rate
            g.place(0, 0, 0);
            g.run(0.2f, 0, 0, false, false, false, frame);
            g.run(2, 1, 0, false, false, false, frame);
            CHECK(near(g.at().x, 10 - 0.42f, 0.12f) && near(g.walker.velocity.x / walkMetre, 5, 0.01f));
        }
        g.place(0, 0, 0);
        g.run(1, 1, 1);
        CHECK(near(std::hypot(g.walker.velocity.x, g.walker.velocity.y) / walkMetre, 5, 0.01f)); // not faster diagonally
        g.run(1, 0.5f);
        CHECK(near(g.walker.velocity.x / walkMetre, 2.5f, 0.01f));
        g.run(1, 1, 0, true);
        CHECK(near(g.walker.velocity.x / walkMetre, 6, 0.01f));
        g.run(1, 1, 0, true, true);
        CHECK(g.walker.crouched && near(g.walker.velocity.x / walkMetre, 2.5f, 0.01f) && near(g.walker.eyes().z / walkMetre, 0.8f, 1e-3f));
        g.run(1);
        CHECK(!g.walker.crouched && near(g.walker.velocity.x, 0));
        g.run(2, 0, 0, false, false, true);
        CHECK(near(g.highest, 1.1f, 0.01f) && g.walker.grounded && near(g.at().z, 0));
        g.run(2, 0, 0, false, false, true, 1 / 15.f);
        CHECK(near(g.highest, 1.1f, 0.05f) && g.walker.grounded);
        const Vector before = g.at();
        g.walker.update(g, {{NAN, 0, 0, 0}}, 0.1f);
        g.walker.update(g, {{1, 0, 0, 0}}, NAN);
        g.walker.update(g, {{1, 0, 0, 0}}, 0);
        CHECK(near(g.at(), before));
    }
    {   // stairs, up and down without leaving them
        Ground g;
        g.box(-100, 100, -100, 100, -1, 0);
        for (int i = 0; i < 12; ++i) g.box(2 + i * 0.3f, 20, -2, 2, 0, 0.2f * (i + 1));
        g.place(0, 0, 0);
        g.run(0.2f);
        float eyes = g.walker.eyes().z, jolt = 0;
        for (int i = 0; i < 90; ++i) {
            g.run(1 / 60.f, 1);
            CHECK(g.walker.grounded);
            jolt = std::max(jolt, std::fabs(g.walker.eyes().z - eyes));
            eyes = g.walker.eyes().z;
        }
        CHECK(near(g.at().z, 2.4f, 1e-3f) && jolt < 0.1f * walkMetre);
        for (int i = 0; i < 120; ++i) {
            g.run(1 / 60.f, -1, 0, true);
            CHECK(g.walker.grounded);
        }
        CHECK(near(g.at().z, 0) && g.at().x < 0);
    }
    {   // what is low is a step, what is high is not, and one can jump onto it
        Ground g;
        g.box(-100, 100, -100, 100, -1, 0);
        g.box(2, 5, -5, 5, 0, 0.3f);
        g.box(-5, -2, -5, 5, 0, 1);
        g.place(0, 0, 0);
        g.run(0.7f, 1);
        CHECK(near(g.at().z, 0.3f));
        g.run(3, -1);
        CHECK(near(g.at(), {-2 + r, 0, 0, 0}, 0.01f) && near(g.walker.velocity.x, 0, 1.f));
        g.run(0.8f, -1, 0, false, false, true);
        CHECK(near(g.at().z, 1) && g.walker.grounded && g.at().x < -2);
        g.run(2, 1);  // off the edge
        CHECK(g.walker.grounded && near(g.at().z, 0.3f) && g.at().x > 3); // and up on the other one
    }
    for (const float degrees : {20.f, 40.f, 50.f, 70.f}) { // slopes
        Ground g;
        g.box(-100, 100, -100, 100, -1, 0);
        g.slope(1, degrees);
        g.place(0, 0, 0);
        g.run(2, 1);
        if (degrees < 45) {
            CHECK(g.walker.grounded && near(g.at().x, 9.6f, 0.15f) && near(g.at().z, (g.at().x - 1) * std::tan(degrees * 3.14159265f / 180), 0.01f));
            const Vector there = g.at();
            g.run(0.3f);
            const Vector stopped = g.at();
            g.run(2);
            CHECK(near(g.at(), stopped) && near(stopped, there, 1)); // does not slide
            for (int i = 0; i < 60; ++i) { g.run(1 / 60.f, -1); CHECK(g.walker.grounded); }
        } else {
            CHECK(g.highest < 0.35f);
            g.run(0.5f, 0.7f, 0.7f);
            CHECK(g.at().y > 0.7f && g.highest < 0.35f); // along it
            g.place(6, 0, 5 * std::tan(degrees * 3.14159265f / 180) + 0.5f);
            g.run(5, 1);
            CHECK(g.at().z < 0.35f); // slides down
        }
    }
    {   // a low passage: only crouched, and one stays crouched in it
        Ground g;
        g.box(-100, 100, -100, 100, -1, 0);
        g.box(2, 6, -5, 5, 1.2f, 4);
        g.place(0, 0, 0);
        g.run(2, 1);
        CHECK(near(g.at().x, 2 - r, 0.01f));
        g.run(1, 1, 0, false, true);
        CHECK(g.at().x > 3 && g.walker.crouched);
        g.run(0.5f);
        CHECK(g.walker.crouched);
        g.run(0.5f, 0, 0, false, true, true);
        CHECK(g.walker.crouched && near(g.highest, 0)); // no jumps either
        g.run(2, 1);
        CHECK(g.at().x > 6 && !g.walker.crouched);
        g.run(0.5f);
        g.place(-3, 0, 0);
        g.box(-5, -1, -5, 5, 2.3f, 3); // the head hits a ceiling
        g.run(0.1f);
        g.run(1, 0, 0, false, false, true);
        CHECK(near(g.highest, 2.3f - 1.99f, 0.02f) && g.walker.grounded);
    }
    {   // steps under a ceiling: neither stuck in it nor through it
        Ground g;
        g.box(-100, 100, -100, 100, -1, 0);
        g.box(2, 10, -5, 5, 0, 0.25f);
        g.box(-10, 10, -5, 5, 2.1f, 3);
        g.place(0, 0, 0);
        g.run(2, 1);
        CHECK(g.at().x < 2.3f && near(g.at().z, 0) && g.walker.grounded);
        g.run(1, -1);
        CHECK(g.at().x < -2);
    }
    {   // over a gap that is narrower than the body, and out of the level
        Ground g;
        g.box(-20, 0, -5, 5, -1, 0);
        g.box(0.3f, 20, -5, 5, -1, 0);
        g.place(-2, 0, 0);
        g.run(1.5f, 1);
        CHECK(g.at().x > 3 && near(g.at().z, 0));
        g.place(0.15f, 0, 0); // even when standing over it
        g.run(1);
        CHECK(g.walker.grounded && g.at().z > -0.5f);
        g.run(1, 1);
        CHECK(g.at().x > 2 && near(g.at().z, 0));
        g.run(4, 1);
        CHECK(!g.walker.grounded && g.at().z < -1);
        g.run(4);
        CHECK(near(g.at().z, 0) && g.at().x > 19 && g.at().x < 20.4f); // back on the edge
    }
    {   // a lift, and a door that closes on somebody
        Ground g;
        g.place(0, 0, 0);
        for (int i = 0; i < 120; ++i) {
            g.triangles.clear();
            g.box(-2, 2, -2, 2, -1, i < 60 ? i * 0.02f : (120 - i) * 0.02f);
            g.run(1 / 60.f);
            CHECK(i == 0 || g.walker.grounded);
        }
        CHECK(near(g.at().z, 0.02f));
        g.box(-0.1f, -0.05f, -2, 2, 0, 3);
        g.run(0.1f);
        CHECK(near(g.at().x, -0.05f + r, 0.01f) && g.walker.grounded);
    }
    {   // lands below something, where there is only room for the body in the air
        Ground g;
        g.box(-20, 20, -5, 5, -1, 0);
        g.box(1, 20, -5, 5, 1.75f, 3);
        g.place(0.5f, 0, 0);
        g.run(0.5f);
        g.place(1.8f, 0, -0.25f);
        g.run(0.5f, 1);
        CHECK(g.walker.crouched && g.walker.grounded && near(g.at().z, 0) && g.at().x > 2.2f);
        g.run(3, -1);
        CHECK(!g.walker.crouched && g.at().x < 0);
    }
    {   // nobody gets out of a room, whatever they do
        Ground g;
        g.box(-6, 6, -6, 6, -1, 0);
        g.box(-6, 6, -6, 6, 4, 5);
        g.box(-6, -5, -6, 6, -1, 5);
        g.box(5, 6, -6, 6, -1, 5);
        g.box(-6, 6, -6, -5, -1, 5);
        g.box(-6, 6, 5, 6, -1, 5);
        g.box(1, 3, 1, 3, 0, 0.9f);
        g.box(-3, -1, 1, 4, 1.1f, 1.4f);
        g.slope(-4, 35);
        g.capsules = {shape(Ground::metres(2, -2, 1), 0, Ground::metres(0, 0, 1), 0.5f * walkMetre)};
        g.place(0, -3, 0.5f);
        float walked = 0;
        for (int i = 0; i < 2000; ++i) {
            const Vector before = g.at();
            const float a = random(0, 6.283f);
            g.run(0.1f, std::cos(a), std::sin(a), i % 3 == 0, i % 7 < 2, i % 5 == 0, i % 2 ? 1 / 60.f : 1 / 20.f);
            const Vector now = g.at();
            walked += std::hypot(now.x - before.x, now.y - before.y);
            CHECK(std::fabs(now.x) < 5 - r + 0.02f && std::fabs(now.y) < 5 - r + 0.02f && now.z > -0.35f && now.z < 4);
        }
        CHECK(walked > 200);
    }
}

static void capsuleContacts() {
    CollideTriangle face {{{-10,-10,0,0},{10,-10,0,0},{0,10,0,0}},0x38,9};
    CollideContactPoint points[2];
    CHECK(CollideCapsuleSegmentContacts({-1,0,.5f,0},{1,0,.5f,0},1.f,face,true,points,2) == 2);
    CHECK(near(points[0].normal,{0,0,1,0}) && near(points[0].separation,-.5f));
    CHECK(points[0].surface == 9 && near(points[0].position.z,-.5f));
    CHECK(CollideCapsuleSegmentContacts({-1,0,-.5f,0},{1,0,-.5f,0},1.f,face,true,points,2) == 0);
    CHECK(CollideCapsuleSegmentContacts({-1,0,2,0},{1,0,2,0},1.f,face,true,points,2) == 0);
    CHECK(CollideCapsuleSegmentContacts({0,0,.5f,0},{0,0,.5f,0},1.f,face,true,points,2) == 1);
    CHECK(near(points[0].position.z,0.f) && near(points[0].separation,-.5f));
    CHECK(CollideCapsuleSegmentContacts({0,0,-.5f,0},{0,0,-.5f,0},1.f,face,false,points,2) == 1);
    CHECK(near(points[0].separation,-.5f));
    CHECK(CollideCapsuleSegmentContacts({0,0,1,0},{0,0,1,0},1.f,face,true,points,2) == 0);
    CHECK(CollideCapsuleSegmentContacts({-1,0,.5f,0},{1,0,.5f,0},1.f,face,true,points,1) == 1);
    CHECK(CollideCapsuleSegmentContacts({0,0,.5f,0},{0,0,.5f,0},1.f,face,true,nullptr,2) == 0);
    face.flags = 0;
    CHECK(CollideCapsuleSegmentContacts({0,-10.5f,.25f,0},{0,-10.5f,.25f,0},1.f,face,true,points,2) == 0);
    face.flags = 8;
    CHECK(CollideCapsuleSegmentContacts({0,-10.5f,.25f,0},{0,-10.5f,.25f,0},1.f,face,true,points,2) == 1);
}

int main() {
    capsuleContacts();
    lines();
    trees();
    shapes();
    moves();
    hulls();
    walking();
    sliding();
    std::puts("Collision passed");
}
