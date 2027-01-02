#include "cdcAnim/BodyFall.h"
#include "cdcAnim/Ragdoll.h"
#include "cdcAnim/RagdollImpulse.h"
#include "cdcAnim/RagdollContacts.h"
#include "cdcAnim/RagdollStep.h"
#include "cdcAnim/RagdollInitialize.h"
#include "cdcCollide/NavMesh.h"
#include "game/Actor/OccupationPlace.h"
#include "game/Actor/PathFollower.h"
#include <array>
#include "game/Actor/Patrol.h"
#include "game/dtp/objecttypes/npcintro.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <random>
#include <string>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); std::abort(); } } while (0)

// Ways over navigation meshes in the format of the game, people who follow them, and falling over.
using namespace cdc;

static bool near(float a, float b, float e = 0.01f) { return std::fabs(a - b) <= e; }
static bool near(VectorArg a, float x, float y, float z, float e = 0.01f) { return near(a.x, x, e) && near(a.y, y, e) && near(a.z, z, e); }

// A map of squares of 100 units. '#' is a wall, letters are higher floors. Areas next to each other are joined.
using Map = std::vector<const char*>;
struct Image {
    std::vector<char> bytes;
    void word(uint32_t v) { bytes.insert(bytes.end(), reinterpret_cast<char*>(&v), reinterpret_cast<char*>(&v) + 4); }
    void real(float f) { uint32_t v; std::memcpy(&v, &f, 4); word(v); }
    void put(size_t at, uint32_t v) { std::memcpy(bytes.data() + at, &v, 4); }
    uint32_t get(size_t at) const { uint32_t v; std::memcpy(&v, bytes.data() + at, 4); return v; }

    Image() {
        for (uint32_t v : {~0u, 0u, 2u, 0u, 0u, 0u, 0u, 0x10000u, 0u, 0u, 0u, 0u, 0u}) word(v); // the first word is not part of it
    }
    static bool open(const Map& map, int x, int y) {
        return y >= 0 && y < int(map.size()) && x >= 0 && x < int(std::strlen(map[y])) && map[y][x] != '#';
    }
    // `height` gives that of a corner
    void graph(uint32_t layer, float radius, const Map& map, const std::function<float(int, int)>& height = [](int, int) { return 0.f; }) {
        const size_t start = bytes.size();
        for (uint32_t v : {0x1Cu, layer, 0u, 0u}) word(v);
        real(400), real(30), real(radius);
        while (bytes.size() < start + 0x13C) word(0);
        std::vector<uint32_t> offsets;
        uint32_t next = 0x13C;
        for (int y = 0; y < int(map.size()); y++) for (int x = 0; x < int(std::strlen(map[y])); x++) offsets.push_back(open(map, x, y) ? (next += 0x94) - 0x94 : 0);
        const int width = int(std::strlen(map[0]));
        for (int y = 0; y < int(map.size()); y++) for (int x = 0; x < width; x++) {
            if (!open(map, x, y)) continue;
            for (int i = 0; i < 4; i++) word(0);
            real(x * 100 + 50.f), real(y * 100 + 50.f), real((height(x, y) + height(x + 1, y) + height(x, y + 1) + height(x + 1, y + 1)) / 4);
            real(71);
            for (uint32_t v : {~0u, 0u, 0xABCD0084u, 0u, 0u}) word(v);
            const int corners[4][2] {{0, 0}, {1, 0}, {1, 1}, {0, 1}}, sides[4][2] {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
            for (int i = 0; i < 4; i++) {
                const int nx = x + sides[i][0], ny = y + sides[i][1], cx = x + corners[i][0], cy = y + corners[i][1];
                word(open(map, nx, ny) ? offsets[ny * width + nx] : 0);
                real(cx * 100.f), real(cy * 100.f), real(height(cx, cy));
                word(0), word(0);
            }
        }
        put(start + 8, uint32_t(bytes.size() - start - 0x13C));
        for (int i = 0; i < 5; i++) word(0xCDCDCDCD); // the tree
        put(start + 12, uint32_t(bytes.size() - start));
        put(4 + 8, uint32_t(bytes.size() - 4 - 0x18));
        put(4 + 0x2C, get(4 + 0x2C) + 1);
    }
    bool read(NavMesh& mesh, uint32_t layer = NavMesh::People) const { return NavMesh::Read(bytes.data(), bytes.size(), layer, mesh); }
};

static float length(const std::vector<Vector>& path) {
    float sum = 0;
    for (size_t i = 1; i < path.size(); i++) sum += std::hypot(path[i].x - path[i - 1].x, path[i].y - path[i - 1].y);
    return sum;
}

static void reading() {
    Image image;
    image.graph(4, 948, {"."});
    image.graph(1, 95, {"..", ".#"});
    image.graph(3, 185, {"..."});
    NavMesh mesh;
    CHECK(image.read(mesh) && mesh.layer == 1 && mesh.radius == 95 && mesh.areas.size() == 3 && mesh.edges.size() == 12);
    CHECK(mesh.edges[1].neighbour == 1 && mesh.edges[2].neighbour == 2 && mesh.edges[0].neighbour == -1);
    CHECK(image.read(mesh, 4) && mesh.areas.size() == 1);
    CHECK(image.read(mesh, 6) && mesh.layer == 1); // for the smallest ones instead
    CHECK(!NavMesh::Read(nullptr, 1000, 1, mesh) && mesh.areas.empty());
    for (size_t size = 0; size < image.bytes.size(); size++) { // on the heap, for AddressSanitizer
        const std::vector<char> part(image.bytes.begin(), image.bytes.begin() + size);
        CHECK(!NavMesh::Read(part.data(), size, 1, mesh) && mesh.areas.empty());
    }
    const size_t first = 4 + 0x30, area = first + 0x13C;
    Image one;
    one.graph(1, 95, {".."});
    for (auto [at, value] : {std::pair<size_t, uint32_t>{4, 1}, {8, 3}, {12, 0x7FFFFFFF}, {first, 0x1B}, {first + 8, 0x7FFFFFF0}, {first + 8, 0x90},
                             {first + 12, 0x7FFFFFFF}, {first + 12, 8}, {first + 0x18, 0x7FC00000}, {area + 0x10, 0x7F800000}, {area + 0x28, 2}, {area + 0x28, 0x7F},
                             {area + 0x34 + 24, 0x140}, {area + 0x38, 0x7FC00000}}) {
        Image bad = one;
        bad.put(at, value);
        CHECK(!bad.read(mesh) && mesh.areas.empty());
    }
    std::mt19937 rng(3); // whatever is in it, nothing outside of it is read
    for (int i = 0; i < 20000; i++) {
        Image bad = image;
        for (int k = 0; k < 3; k++) bad.put(rng() % (bad.bytes.size() / 4) * 4, rng() % 2 ? rng() : rng() % 1000);
        std::vector<Vector> path;
        if (bad.read(mesh)) mesh.FindPath({50, 50, 0, 0}, {50, 150, 0, 0}, 1000, path);
    }
}

static void paths() {
    NavMesh mesh;
    std::vector<Vector> path;
    {
        Image image;
        image.graph(1, 95, {"....", ".##.", ".##.", "...."});
        CHECK(image.read(mesh));
        CHECK(mesh.Find({50, 50, 0, 0}, 0) == 0 && mesh.Find({150, 150, 0, 0}, 40) == -1);
        Vector on;
        CHECK(mesh.Find({150, 120, 10, 0}, 60, &on) == 1 && near(on, 150, 100, 0));
        CHECK(mesh.Find({50, 50, 470, 0}, 0) == 0 && mesh.Find({50, 50, 480, 0}, 0) == -1 && mesh.Find({50, 50, -320, 0}, 0) == -1);
        CHECK(mesh.FindPath({20, 20, 0, 0}, {30, 40, 0, 0}, 0, path) && path.size() == 2 && near(path[1], 30, 40, 0));
        CHECK(mesh.FindPath({20, 20, 0, 0}, {20, 20, 0, 0}, 0, path) && path.size() == 1); // there already
        // Straight on, and around the corner of the walls
        CHECK(mesh.FindPath({10, 50, 0, 0}, {390, 60, 0, 0}, 0, path) && near(length(path), std::hypot(380.f, 10.f), .1f));
        CHECK(mesh.FindPath({50, 350, 0, 0}, {350, 50, 0, 0}, 0, path));
        const float around = 2 * std::hypot(50.f, 250.f);
        CHECK(near(length(path), around, .1f) && near(path.front(), 50, 350, 0) && near(path.back(), 350, 50, 0));
        bool corner = false;
        for (const Vector& p : path) corner |= near(p, 100, 100, 0) || near(p, 300, 300, 0);
        CHECK(corner);
        CHECK(!mesh.FindPath({150, 150, 0, 0}, {50, 50, 0, 0}, 10, path) && path.empty()); // it is in the wall
    }
    {
        Image image;
        image.graph(1, 95, {".#.", ".#.", ".#."});
        CHECK(image.read(mesh) && !mesh.FindPath({50, 50, 0, 0}, {250, 50, 0, 0}, 0, path) && path.empty());
    }
    { // The floor rises in the middle: the way follows it
        Image image;
        image.graph(1, 95, {"..."}, [](int x, int) { return x >= 2 ? 80.f : 0.f; });
        CHECK(image.read(mesh) && mesh.FindPath({50, 50, 0, 0}, {250, 50, 80, 0}, 0, path));
        CHECK(path.size() == 4 && near(path[1], 100, 50, 0) && near(path[2], 200, 50, 80) && near(path[3], 250, 50, 80));
        Vector on;
        CHECK(mesh.Find({150, 50, 30, 0}, 0, &on) == 1 && near(on, 150, 50, 40));
    }
    // On random maps: a way exists if a flood finds one, stays on the floor and is no longer than the way from square to square
    std::mt19937 rng(11);
    int found = 0;
    for (int round = 0; round < 400; round++) {
        std::vector<std::string> rows(8, std::string(8, '.'));
        for (auto& row : rows) for (char& c : row) if (rng() % 10 < 3) c = '#';
        rows[0][0] = rows[7][7] = '.';
        Map map;
        for (const auto& row : rows) map.push_back(row.c_str());
        std::vector<int> steps(64, -1), queue {0};
        steps[0] = 0;
        for (size_t i = 0; i < queue.size(); i++) {
            const int x = queue[i] % 8, y = queue[i] / 8;
            for (auto [dx, dy] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}})
                if (x + dx < 8 && y + dy < 8 && Image::open(map, x + dx, y + dy) && steps[(y + dy) * 8 + x + dx] < 0)
                    steps[(y + dy) * 8 + x + dx] = steps[queue[i]] + 1, queue.push_back((y + dy) * 8 + x + dx);
        }
        Image image;
        image.graph(1, 95, map);
        CHECK(image.read(mesh));
        const bool there = mesh.FindPath({50, 50, 0, 0}, {750, 750, 0, 0}, 0, path);
        CHECK(there == (steps[63] >= 0));
        if (!there) continue;
        found++;
        CHECK(near(path.front(), 50, 50, 0) && near(path.back(), 750, 750, 0) && length(path) <= steps[63] * 100 + .1f);
        for (size_t i = 1; i < path.size(); i++)
            for (int k = 0; k <= 50; k++) {
                const float t = k / 50.f;
                CHECK(mesh.Find({path[i - 1].x + (path[i].x - path[i - 1].x) * t, path[i - 1].y + (path[i].y - path[i - 1].y) * t, 0, 0}, .1f) >= 0);
            }
    }
    CHECK(found > 50 && found < 390);
}

static NavObstacle box(float x0, float y0, float x1, float y1, float bottom = 0, float top = 600, float yaw = 0) {
    Matrix place = identity4x4; // around its middle
    place.m[0][0] = place.m[1][1] = std::cos(yaw), place.m[0][1] = std::sin(yaw), place.m[1][0] = -std::sin(yaw);
    place.m[3][0] = (x0 + x1) / 2, place.m[3][1] = (y0 + y1) / 2;
    const Vector half {(x1 - x0) / 2, (y1 - y0) / 2, 0, 0};
    NavObstacle out;
    CHECK(NavObstacle::Make({-half.x, -half.y, bottom, 0}, {half.x, half.y, top, 0}, {1, 1, 1}, {0, 0, 0}, place, out));
    return out;
}

static void obstacles() {
    { // A box of a model that is turned by 90 degrees: twice as long from the middle, and moved
        Matrix place = identity4x4;
        place.m[0][0] = place.m[1][1] = 0, place.m[0][1] = 1, place.m[1][0] = -1;
        place.m[3][0] = 1000, place.m[3][2] = 50;
        NavObstacle out;
        CHECK(NavObstacle::Make({0, 0, 0, 0}, {100, 20, 200, 0}, {2, 1, .5f}, {10, 0, 0}, place, out));
        float low[2] {1e9f, 1e9f}, high[2] {-1e9f, -1e9f}, area = 0;
        for (int i = 0; i < 4; i++) {
            for (int k = 0; k < 2; k++) low[k] = std::min(low[k], out.corner[i][k]), high[k] = std::max(high[k], out.corner[i][k]);
            const float *a = out.corner[i], *b = out.corner[(i + 1) % 4];
            area += (a[0] * b[1] - a[1] * b[0]) / 2;
        }
        CHECK(near(low[0], 980) && near(high[0], 1000) && near(low[1], -40) && near(high[1], 160) && near(out.bottom, 100) && near(out.top, 200) && near(area, 4000, 1));
        CHECK(!NavObstacle::Make({0, 0, 0, 0}, {0, 20, 200, 0}, {1, 1, 1}, {0, 0, 0}, place, out)); // flat
        place.m[3][0] = NAN;
        CHECK(!NavObstacle::Make({0, 0, 0, 0}, {100, 20, 200, 0}, {1, 1, 1}, {0, 0, 0}, place, out));
    }
    NavMesh mesh;
    std::vector<Vector> path;
    Image image;
    image.graph(1, 10, {"#.#", "...", "#.#"}); // a doorway from one side to the other
    CHECK(image.read(mesh));
    const Vector here {150, 20, 0, 0}, there {150, 280, 0, 0};
    CHECK(mesh.Without({}).areas.size() == mesh.areas.size());
    const NavMesh closed = mesh.Without({box(105, 40, 195, 60)}); // with the distance it fills the doorway
    CHECK(!closed.FindPath(here, there, 0, path) && closed.FindPath({50, 150, 0, 0}, there, 0, path) && closed.FindPath(here, {150, 5, 0, 0}, 0, path));
    CHECK(mesh.Without({box(105, 40, 180, 60)}).FindPath(here, there, 0, path) && path.size() > 2); // 10 units are free
    CHECK(mesh.Without({box(105, 40, 195, 60, 700, 900)}).FindPath(here, there, 0, path)); // above their heads
    CHECK(mesh.Without({box(105, 40, 195, 60, -300, -10)}).FindPath(here, there, 0, path)); // below the floor
    CHECK(mesh.Without({box(-500, -500, 800, 800)}).areas.empty());
    // On random maps with boxes of any direction: a way exists if a flood over fine points finds one, and avoids the boxes
    std::mt19937 rng(7);
    int found = 0, none = 0;
    for (int round = 0; round < 150; round++) {
        std::vector<std::string> rows(6, std::string(6, '.'));
        for (auto& row : rows) for (char& c : row) if (rng() % 10 < 2) c = '#';
        rows[0][0] = rows[5][5] = '.';
        Map map;
        for (const auto& row : rows) map.push_back(row.c_str());
        Image random;
        random.graph(1, 8, map);
        CHECK(random.read(mesh));
        std::vector<NavObstacle> all;
        for (int i = 0; i < 4; i++) {
            const float x = 120.f + rng() % 360, y = 120.f + rng() % 360, w = 10.f + rng() % 150, h = 10.f + rng() % 40;
            all.push_back(box(x - w, y - h, x + w, y + h, 0, 600, (rng() % 628) / 100.f));
        }
        const NavMesh cutMesh = mesh.Without(all);
        for (size_t a = 0; a < cutMesh.areas.size(); a++) { // links go both ways and lie on each other
            const auto& area = cutMesh.areas[a];
            for (uint32_t k = 0; k < area.count; k++) {
                const auto& edge = cutMesh.edges[area.first + k];
                if (edge.neighbour < 0) continue;
                CHECK(size_t(edge.neighbour) < cutMesh.areas.size() && edge.neighbour != int32_t(a));
                const float *end = cutMesh.edges[area.first + (k + 1) % area.count].corner;
                const auto& other = cutMesh.areas[edge.neighbour];
                bool back = false;
                for (uint32_t j = 0; j < other.count; j++) {
                    const auto& e = cutMesh.edges[other.first + j];
                    const float *to = cutMesh.edges[other.first + (j + 1) % other.count].corner;
                    back |= e.neighbour == int32_t(a) && near(e.corner[0], end[0], .5f) && near(e.corner[1], end[1], .5f) && near(to[0], edge.corner[0], .5f) && near(to[1], edge.corner[1], .5f);
                }
                CHECK(back);
            }
        }
        // `margin` is how far a point has to be from a box
        auto isFree = [&](float x, float y, float margin) {
            if (x <= 0 || y <= 0 || x >= 600 || y >= 600 || !Image::open(map, int(x / 100), int(y / 100))) return false;
            for (const auto& o : all) {
                bool inside = true;
                for (int i = 0; i < 4; i++) {
                    const float *a = o.corner[i], *b = o.corner[(i + 1) % 4];
                    inside &= ((b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0])) / std::hypot(b[0] - a[0], b[1] - a[1]) > -margin;
                }
                if (inside) return false;
            }
            return true;
        };
        auto flood = [&](float margin) {
            constexpr int n = 150; // points that are 4 units apart
            std::vector<char> seen(n * n);
            std::vector<int> queue {2 * n + 2};
            seen[queue[0]] = 1;
            for (size_t i = 0; i < queue.size(); i++) {
                const int x = queue[i] % n, y = queue[i] / n;
                for (auto [dx, dy] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                    const int u = x + dx, v = y + dy;
                    if (u < 0 || v < 0 || u >= n || v >= n || seen[v * n + u] || !isFree(u * 4 + 2.f, v * 4 + 2.f, margin)) continue;
                    seen[v * n + u] = 1, queue.push_back(v * n + u);
                }
            }
            return seen[147 * n + 147] != 0;
        };
        const bool is = cutMesh.FindPath({11, 11, 0, 0}, {589, 589, 0, 0}, 0, path);
        if (flood(8.f)) CHECK(is); // with some room
        if (is) CHECK(flood(2.f)); // between the points is room for a narrow way
        ++(is ? found : none);
        if (!is) continue;
        for (size_t i = 1; i < path.size(); i++)
            for (int k = 0; k <= 50; k++) {
                const float t = k / 50.f;
                CHECK(isFree(path[i - 1].x + (path[i].x - path[i - 1].x) * t + .001f, path[i - 1].y + (path[i].y - path[i - 1].y) * t + .001f, 7.5f) ||
                      cutMesh.Find({path[i - 1].x + (path[i].x - path[i - 1].x) * t, path[i - 1].y + (path[i].y - path[i - 1].y) * t, 0, 0}, .2f) >= 0);
            }
    }
    CHECK(found > 20 && none > 20);
}

static void following() {
    PathFollower p;
    CHECK(near(PathFollower::YawTo({0, -5, 0, 0}, 9), 0) && near(PathFollower::YawTo({5, 0, 0, 0}, 9), 1.5708f) && PathFollower::YawTo({0, 0, 5, 0}, 9) == 9);
    p.Update(1, false);
    CHECK(!p.IsBusy() && near(p.position, 0, 0, 0));
    // Behind: turns before it walks
    p.Walk({{0, 0, 0, 0}, {0, 300, 0, 0}, {300, 300, 30, 0}}, 400);
    p.Update(.1f, false);
    CHECK(p.IsBusy() && !p.IsWalking() && near(p.position, 0, 0, 0) && near(std::fabs(p.yaw), .35f));
    float time = 0, before = p.yaw;
    while (p.IsBusy() && time < 10) {
        const Vector at = p.position;
        p.Update(1 / 30.f, false), time += 1 / 30.f;
        CHECK(std::hypot(p.position.x - at.x, p.position.y - at.y) <= 400 / 30.f + .01f);
        CHECK(std::fabs(std::remainder(p.yaw - before, 6.2831853f)) <= PathFollower::turnRate / 30 + .001f);
        before = p.yaw;
    }
    CHECK(near(p.position, 300, 300, 30) && !p.IsWalking() && time > 1.5f && time < 4);
    // Somebody in the way
    p.Walk({{300, 300, 30, 0}, {600, 300, 30, 0}}, 400);
    for (int i = 0; i < 60; i++) p.Update(1 / 30.f, true);
    CHECK(p.IsBusy() && !p.IsWalking() && near(p.position, 300, 300, 30) && near(p.Ahead(), 1, 0, 0));
    p.Update(0, false);
    CHECK(near(p.position, 300, 300, 30));
    p.Update(5, false);
    CHECK(!p.IsBusy() && near(p.position, 600, 300, 30));
    // On the spot, the short way
    p.yaw = 3;
    p.Turn(-3);
    p.Update(.01f, false);
    CHECK(p.IsBusy() && p.yaw > 3);
    p.Update(1, false);
    CHECK(!p.IsBusy() && near(p.yaw, -3) && near(p.position, 600, 300, 30));
    p.Walk({{0, 0, 0, 0}}, 1), p.Stop();
    CHECK(!p.IsBusy() && near(p.Ahead(), 0, 0, 0));
}

static Matrix at(float x, float y, float z) {
    Matrix m {};
    m.m[0][0] = m.m[1][1] = m.m[2][2] = m.m[3][3] = 1;
    m.m[3][0] = x, m.m[3][1] = y, m.m[3][2] = z;
    return m;
}

static void falling() {
    const Vector feet {100, 200, 300, 0};
    for (float direction : {0.f, 1.f, 2.5f, 4.f}) {
        const float x = std::cos(direction), y = std::sin(direction);
        BodyFall fall(x * 3, y * 3);
        float last = 0, time = 0;
        for (; !fall.IsOver() && time < 5; time += 1 / 30.f) {
            fall.Update(1 / 30.f);
            CHECK(fall.Angle() >= last && fall.Angle() <= BodyFall::flat);
            last = fall.Angle();
            Matrix bones[] {at(100, 200, 300), at(100, 200, 850)};
            fall.Apply(bones, 2, feet);
            CHECK(bones[0].m[3][2] >= 300 && bones[1].m[3][2] >= 300);
        }
        CHECK(time > .4f && time < 1.5f);
        Matrix bones[] {at(100, 200, 300), at(100, 200, 850), at(100 + 30 * x, 200 + 30 * y, 700)};
        fall.Apply(bones, 3, feet);
        const float *head = bones[1].m[3], *chest = bones[2].m[3];
        CHECK(near(head[0], 100 + 550 * x, .1f) && near(head[1], 200 + 550 * y, .1f));
        CHECK(near(chest[2], 300 + BodyFall::thickness, .1f) && head[2] > chest[2]); // it lies on what was in front
        for (int i = 0; i < 3; i++) { // the axes stay of length one
            const float *v = bones[1].m[i];
            CHECK(near(v[0] * v[0] + v[1] * v[1] + v[2] * v[2], 1));
        }
        CHECK(near(bones[1].m[2][0], x) && near(bones[1].m[2][1], y)); // up is where it fell
    }
    BodyFall lies(1, 0); // somebody who is down already
    Matrix bones[] {at(100, 200, 310), at(200, 200, 330)};
    lies.Apply(bones, 2, feet);
    CHECK(lies.IsOver());
    lies.Update(1);
    lies.Apply(bones, 2, feet);
    CHECK(bones[1].m[3][0] == 200 && bones[1].m[3][2] == 330);
}

static void ragdoll() {
    // The retail island solver (0x512D00) accumulates and clamps impulses.
    const auto identityRotation = RagdollQuaternionFromRows({1,0,0,0,1,0,0,0,1});
    CHECK(near(identityRotation[0],0) && near(identityRotation[3],1));
    const auto halfTurn = RagdollQuaternionFromRows({1,0,0,0,-1,0,0,0,-1});
    CHECK(near(std::fabs(halfTurn[0]),1) && near(halfTurn[3],0));
    std::array<float,4> orientation {0,0,0,1};
    IntegrateRagdollOrientation(orientation,{0,0,2},1.f);
    CHECK(near(orientation[2],std::sqrt(0.5f)) && near(orientation[3],std::sqrt(0.5f)));
    const auto rotated = RotateRagdollVector(orientation,{1,0,0});
    CHECK(near(rotated[0],0) && near(rotated[1],1));
    RagdollImpulseBody integrated;
    integrated.motion[0] = 4.f;
    integrated.motion[6] = 2.f;
    IntegrateRagdollBody(integrated,1.f);
    CHECK(near(integrated.position[0],4) && near(integrated.orientation[2],std::sqrt(0.5f)));
    DampRagdollBody(integrated,0.5f,1.f,4.f);
    CHECK(near(integrated.motion[0],2) && near(integrated.motion[6],0));
    RagdollImpulseRow anchors[3] {};
    BuildRagdollAnchorRows(anchors,0,1,{0.f,2.f,3.f},{0.f,-4.f,5.f});
    CHECK(near(anchors[0].jacobianFirst[0],-1) && near(anchors[0].jacobianSecond[0],1));
    CHECK(near(anchors[0].jacobianFirst[5],-3) && near(anchors[0].jacobianFirst[6],2));
    CHECK(near(anchors[0].jacobianSecond[5],5) && near(anchors[0].jacobianSecond[6],4));
    RagdollImpulseRow contact;
    BuildRagdollContactRow(contact,1,{1.f,0.f,0.f},{0.f,0.f,1.f});
    CHECK(contact.first == -1 && contact.second == 1 && near(contact.jacobianSecond[2],1));
    CHECK(near(contact.jacobianSecond[5],-1));
    RagdollImpulseRow angular;
    BuildRagdollAngularRow(angular,0,1,{0.f,1.f,0.f});
    CHECK(near(angular.jacobianFirst[5],-1) && near(angular.jacobianSecond[5],1));
    RagdollImpulseBody impulseBodies[2] {};
    RagdollImpulseRow impulseRow;
    impulseRow.first = 0;
    impulseRow.second = 1;
    impulseRow.jacobianFirst[0] = -1.f;
    impulseRow.jacobianSecond[0] = 1.f;
    impulseRow.bias = 8.f;
    impulseRow.lower = 0.f;
    impulseRow.upper = 3.f;
    RagdollImpulseMass impulseMasses[2] {};
    impulseMasses[0].inverseMass = impulseMasses[1].inverseMass = 1.f;
    PrepareRagdollImpulseRow(impulseRow, impulseMasses, 1.f, 0.f);
    CHECK(near(impulseRow.inverseEffectiveMass,0.5f));
    SolveRagdollImpulseRows(impulseBodies, std::span<RagdollImpulseRow>(&impulseRow,1), 4);
    CHECK(near(impulseRow.impulse,3) && near(impulseBodies[0].motion[0],-3) &&
          near(impulseBodies[1].motion[0],3));
    constexpr uint32_t parents[] {~0u, 0, 1, 1, 0};
    const Vector feet {0, 0, 300, 0};
    const Matrix pose[] {at(0,0,310), at(0,0,510), at(0,0,710), at(140,0,500), at(-100,0,400)};
    Ragdoll body(1,0);
    Matrix bones[5];
    std::memcpy(bones, pose, sizeof bones);
    body.Apply(bones, parents, 5, feet); // capture the animated pose without a time step
    CHECK(near(bones[2].m[3][2],710));
    for (int frame=0; frame<90; ++frame) {
        body.Update(1.f/30.f);
        std::memcpy(bones, pose, sizeof bones); // the animation system rebuilds this each frame
        body.Apply(bones, nullptr, 5, feet);
        for (auto& bone : bones) CHECK(bone.m[3][2] >= 300);
    }
    CHECK(bones[1].m[3][0] > 30); // the initial push takes the trunk sideways
    CHECK(bones[2].m[3][2] < 650); // the torso and head have fallen
    CHECK(std::fabs(bones[1].m[3][0] - bones[2].m[3][0]) > 50); // joints do not move as one plank
    for (int i=1; i<5; ++i) {
        const auto& a=bones[i].m[3]; const auto& b=bones[parents[i]].m[3];
        const auto& ra=pose[i].m[3]; const auto& rb=pose[parents[i]].m[3];
        CHECK(near(std::hypot(std::hypot(a[0]-b[0],a[1]-b[1]),a[2]-b[2]),
                   std::hypot(std::hypot(ra[0]-rb[0],ra[1]-rb[1]),ra[2]-rb[2]), 15));
        for (int axis=0; axis<3; ++axis) {
            const float *v=bones[i].m[axis];
            CHECK(near(v[0]*v[0]+v[1]*v[1]+v[2]*v[2],1,.01f));
        }
    }
    RagdollVariant authored;
    authored.bodies = {{0,0,0,-1},{1,1,1,0},{3,3,3,1}};
    Ragdoll mapped(1,0,&authored);
    std::memcpy(bones,pose,sizeof bones);
    mapped.Apply(bones,parents,5,feet);
    for (int frame=0; frame<45; ++frame) {
        mapped.Update(1.f/30.f);
        std::memcpy(bones,pose,sizeof bones);
        mapped.Apply(bones,nullptr,5,feet);
    }
    CHECK(bones[1].m[3][2] < 510 && bones[2].m[3][2] != 710);
    CHECK(near(std::hypot(std::hypot(bones[2].m[3][0]-bones[1].m[3][0],bones[2].m[3][1]-bones[1].m[3][1]),
                          bones[2].m[3][2]-bones[1].m[3][2]),200,1)); // an unsimulated head follows its authored parent body
    // Endpoint offsets belong to the shared character pose, even when the
    // endpoint bone has its own rotation (retail 0x510300/0x5112A0).
    RagdollVariant offsetRig;
    offsetRig.bodies = {{0,0,0,-1},{1,1,1,0}};
    offsetRig.bodies[1].startOffset = {80,0,0,0};
    offsetRig.bodies[1].endOffset = {80,0,0,0};
    Matrix turned[5];
    std::memcpy(turned,pose,sizeof turned);
    turned[1].m[0][0]=0; turned[1].m[0][1]=1;
    turned[1].m[1][0]=-1; turned[1].m[1][1]=0;
    Ragdoll offsetBody(0,0,&offsetRig);
    offsetBody.Apply(turned,parents,5,feet);
    std::FILE *trace = std::tmpfile();
    CHECK(trace != nullptr);
    offsetBody.WriteTrace(trace,1,turned,5);
    std::rewind(trace);
    char row[512];
    CHECK(std::fgets(row,sizeof row,trace) != nullptr);
    CHECK(std::fgets(row,sizeof row,trace) != nullptr);
    float centerX=0,centerY=0;
    CHECK(std::sscanf(row,"%*u,%*u,%*u,%*llu,%*f,%*u,%*u,%f,%f",&centerX,&centerY)==2);
    CHECK(near(centerX,80) && near(centerY,0));
    std::fclose(trace);
    // A body already lying down keeps its pose. Invalid hierarchy and nonfinite time do not move it.
    Ragdoll low(0,0);
    Matrix flat[] {at(0,0,310),at(100,0,320)};
    const uint32_t two[] {~0u,0};
    low.Apply(flat,two,2,feet); low.Update(1); low.Apply(flat,two,2,feet);
    CHECK(low.IsSettled() && flat[1].m[3][0] == 100);
    Ragdoll bad(0,0);
    Matrix invalid[] {at(0,0,310),at(0,0,710)};
    const uint32_t cycle[] {~0u,1};
    bad.Update(NAN); bad.Apply(invalid,cycle,2,feet);
    CHECK(invalid[1].m[3][2] == 710);
}

// People at chairs and railings look along the y axis of a marker there
static void places() {
    constexpr float right = 1.5707964f;
    const auto check = [](Vector3 anchor, float yaw, HMarker marker, float x, float y, float z, float ahead, float aside) {
        const OccupationPlace at = OCCUPATION_PlaceAt(anchor, Euler{0.f, 0.f, yaw}, marker);
        CHECK(near(at.position, x, y, z, .05f) && near(std::sin(at.yaw), ahead, 1e-3f) && near(-std::cos(at.yaw), aside, 1e-3f));
    };
    const HMarker rail{0, 1, 1, {140, 0, 5}, {0, 0, right}}; // in front of the anchor, looks back at it
    check({1000, 2000, 300, 0}, 0, rail, 1140, 2000, 305, -1, 0);
    check({1000, 2000, 300, 0}, -right, rail, 1000, 1860, 305, 0, 1);
    check({1000, 2000, 300, 0}, 2 * right, rail, 860, 2000, 305, 1, 0);
    const HMarker seat{0, 1, 1, {0, 0, 0}, {0, 0, -right}}; // on it, looks away
    check({10, 20, 30, 0}, 0, seat, 10, 20, 30, 1, 0);
    check({10, 20, 30, 0}, right, seat, 10, 20, 30, 0, 1);
    check({0, 0, 0, 0}, .5f, {0, 0, 0, {-100, -190, 0}, {0, 0, 0}}, -100 * std::cos(.5f) + 190 * std::sin(.5f), -100 * std::sin(.5f) - 190 * std::cos(.5f), 0, -std::sin(.5f), std::cos(.5f));
}

static void animatedHistory() {
    RagdollPoseHistory history;
    Matrix m {};
    m.m[0][0]=m.m[1][1]=m.m[2][2]=m.m[3][3]=1.f;
    CHECK(history.Record(std::span<const Matrix>(&m,1)) && !history.HasPrevious());
    history.Advance(.02f);
    m.m[3][0]=10.f;
    CHECK(history.Record(std::span<const Matrix>(&m,1)) && history.HasPrevious());
    CHECK(history.Previous()[0].m[3][0] == 0.f && history.IntervalSeconds() == .02f);
    m.m[3][0]=11.f;
    CHECK(history.Record(std::span<const Matrix>(&m,1)) && history.HasPrevious());
    CHECK(history.Previous()[0].m[3][0] == 0.f && history.Current()[0].m[3][0] == 11.f);
    Ragdoll fall(1.f,0.f);
    fall.SetAnimatedHistory(history);
    history.Clear();
    CHECK(fall.InitialAnimatedHistory().HasPrevious());
    CHECK(fall.InitialAnimatedHistory().Current()[0].m[3][0] == 11.f);
}

static void shapeFrames() {
    std::array<float,4> q {};
    CHECK(RagdollShapeOrientation(false,{0,0,1},q));
    CHECK(near(RotateRagdollVector(q,{0,0,1})[2],1.f));
    CHECK(RagdollShapeOrientation(false,{1,0,0},q));
    CHECK(near(RotateRagdollVector(q,{0,0,1})[0],1.f));
    CHECK(RagdollShapeOrientation(false,{0,0,-1},q));
    CHECK(near(RotateRagdollVector(q,{0,0,1})[2],-1.f));
    CHECK(RagdollShapeOrientation(true,{1,0,0},q));
    CHECK(near(q[3],1.f));
    CHECK(RagdollShapeOrientation(true,{0,0,1},q));
    CHECK(near(RotateRagdollVector(q,{1,0,0})[2],1.f));
    const auto previous=q;
    CHECK(!RagdollShapeOrientation(true,{0,1,0},q) && q == previous);
}

static void bindTranslationSums() {
    const std::array<std::array<float,3>,3> translations {{{10,0,0},{0,20,0},{0,0,30}}};
    std::array<int32_t,3> parents {-1,0,1};
    std::array<std::array<float,3>,3> summed {};
    CHECK(AccumulateRagdollBindTranslations(translations,parents,summed));
    CHECK((summed[2] == std::array<float,3>{10,20,30}));
    const auto previous = summed;
    parents[0] = 2;
    CHECK(!AccumulateRagdollBindTranslations(translations,parents,summed));
    CHECK(summed == previous);
    parents = {-1,0,4};
    CHECK(!AccumulateRagdollBindTranslations(translations,parents,summed));
    CHECK(summed == previous);
}

static void initialBodyPlacement() {
    RagdollBodyPlacement placed;
    CHECK(PlaceRagdollBody({12,0,0},{16,0,0},{2,0,0},{100,200,300},{0,0,0,1},placed));
    CHECK(near(placed.centerOffset[0],4.f) && near(placed.body.position[0],104.f));
    const float h = std::sqrt(.5f);
    CHECK(PlaceRagdollBody({12,0,0},{16,0,0},{2,0,0},{100,200,300},{0,0,h,h},placed));
    CHECK(near(placed.body.position[0],100.f) && near(placed.body.position[1],204.f));
    const auto previous = placed;
    CHECK(!PlaceRagdollBody({12,0,0},{16,0,0},{2,0,0},{100,200,300},{0,0,0,0},placed));
    CHECK(placed.body.position == previous.body.position);
    CHECK(PlaceRagdollBody({12,0,0},{12,0,0},{2,0,0},{100,200,300},{0,0,0,1},placed));
    CHECK(near(placed.body.position[0],102.f));
}

static void animatedAngularVelocity() {
    const auto endpoint = RagdollInitialEndpointAngularVelocity(
        {0,-1,0},{0,1,0},{-1,0,0},{1,0,0},1.f/30.f);
    CHECK(near(endpoint[0],0.f) && near(endpoint[1],0.f) && near(endpoint[2],2.f));
    const auto faster = RagdollInitialEndpointAngularVelocity(
        {0,-1,0},{0,1,0},{-1,0,0},{1,0,0},1.f/60.f);
    CHECK(near(faster[2],4.f));
    const auto reversed = RagdollInitialEndpointAngularVelocity(
        {-1,0,0},{1,0,0},{0,-1,0},{0,1,0},1.f/30.f);
    CHECK(near(reversed[2],-2.f));
    CHECK(RagdollInitialEndpointAngularVelocity({},{},{},{},1.f) == (std::array<float,3>{}));
    const float h = std::sqrt(.5f);
    const auto bone = RagdollInitialBoneAngularVelocity({0,0,h,h},{0,0,0,1});
    CHECK(near(bone[2],1.57079632679f,.00001f));
    const auto sameRotation = RagdollInitialBoneAngularVelocity({0,0,-h,-h},{0,0,0,1});
    CHECK(near(sameRotation[2],bone[2],.00001f));
    const auto undo = RagdollInitialBoneAngularVelocity({0,0,0,1},{0,0,h,h});
    CHECK(near(undo[2],-bone[2],.00001f));
    CHECK(RagdollInitialBoneAngularVelocity({0,0,h,h},{0,0,0,1},false) == (std::array<float,3>{}));
}

static void animatedInitialVelocity() {
    auto velocity = RagdollInitialLinearVelocity({3,6,9},{9,12,15},{0,0,0},{0,0,0},1.f/30.f);
    CHECK(near(velocity[0],6.f) && near(velocity[1],9.f) && near(velocity[2],12.f));
    velocity = RagdollInitialLinearVelocity({3,6,9},{9,12,15},{0,0,0},{0,0,0},1.f/60.f);
    CHECK(near(velocity[0],12.f));
    velocity = RagdollInitialLinearVelocity({3,6,9},{9,12,15},{0,0,0},{0,0,0},0.f);
    CHECK(velocity == (std::array<float,3>{}));
    velocity = RagdollInitialLinearVelocity({3,6,9},{9,12,15},{0,0,0},{0,0,0},1.f,false);
    CHECK(velocity == (std::array<float,3>{}));
}

static void retailStepPolicy() {
    RagdollStepState secondsState;
    auto secondsBatch = PrepareRagdollStepsFromSeconds(secondsState,1.f/60.f);
    CHECK(secondsBatch.count == 1 && near(secondsBatch.duration[0],.5f));
    secondsBatch = PrepareRagdollStepsFromSeconds(secondsState,.1f);
    CHECK(secondsBatch.count == 2 && secondsBatch.duration[0] == 1.f && secondsBatch.duration[1] == 1.f);
    RagdollStepState state;
    auto batch = PrepareRagdollSteps(state,.5f);
    CHECK(batch.count == 1 && batch.duration[0] == .5f && !batch.preserveForces[0]);
    batch = PrepareRagdollSteps(state,3.f);
    CHECK(state.halfSteps && batch.count == 2);
    CHECK(batch.duration[0] == 1.f && batch.duration[1] == 1.f);
    CHECK(batch.preserveForces[0] && !batch.preserveForces[1]);
    for (int i=0; i<89; ++i) batch = PrepareRagdollSteps(state,1.f);
    CHECK(state.halfSteps && state.quietTime == 89.f && batch.count == 2);
    batch = PrepareRagdollSteps(state,1.f);
    CHECK(!state.halfSteps && state.quietTime == 90.f && batch.count == 1);
    batch = PrepareRagdollSteps(state,1.1538461446762085f);
    CHECK(batch.count == 1);
    batch = PrepareRagdollSteps(state,-1.f);
    CHECK(batch.count == 0 && state.quietTime == 90.f && !state.halfSteps);
}

static void terrainReduction() {
    std::array<CollideContactPoint,6> points {};
    const std::array<Vector,6> positions {{{-2,0,0,0},{2,0,0,0},{0,-3,0,0},
                                          {0,3,0,0},{0,0,-1,0},{0,0,0,0}}};
    for (size_t i=0; i<points.size(); ++i) points[i] = {positions[i],{0,0,1,0},i==4 ? -2.f : -1.f,0};
    std::array<RagdollTerrainManifold,6> manifolds {};
    CHECK(ReduceRagdollTerrainContacts(points,manifolds) == 1);
    CHECK(manifolds[0].count == 5 && manifolds[0].pointWeight == .2f);
    CHECK(manifolds[0].points[4].separation == -2.f);
    points[5].normal = {1,0,0,0};
    CHECK(ReduceRagdollTerrainContacts(points,manifolds) == 2);
    CHECK(manifolds[0].count == 5 && manifolds[1].count == 1);
    points[5].normal = {};
    CHECK(ReduceRagdollTerrainContacts(points,manifolds) == 0);
}

static void ragdollTerrainRows() {
    std::array<RagdollTerrainPoint,2> points {{{{-2,0,0},-3.f,-4.f},{{2,0,0},1.f,0.f}}};
    RagdollTerrainMaterial material;
    material.restitution = .5f;
    material.restitutionThreshold = 2.f;
    material.contactAllowance = 1.f;
    material.tangentialForceBudget = 10.f;
    std::array<RagdollPreparedTerrainRow,5> rows {};
    CHECK(BuildRagdollTerrainRows(0,{0,0,1},{0,0,1},points,material,rows) == 5);
    CHECK(rows[0].error == -2.f && rows[0].targetSpeed == 2.f);
    CHECK(rows[1].error == 0.f && rows[1].targetSpeed == 0.f);
    CHECK(rows[0].row.lower == 0.f && rows[0].row.upper > 1.e30f);
    CHECK(rows[2].row.lower == -10.f && rows[3].row.upper == 10.f);
    CHECK(rows[4].row.lower == -10.f && rows[4].row.upper == 10.f);
    CHECK(rows[4].row.jacobianSecond[6] == 1.f);
    material.disableTangents = true;
    CHECK(BuildRagdollTerrainRows(0,{0,0,1},{0,0,1},points,material,rows) == 3);
    material.tangentialForceBudget = 0.f;
    CHECK(BuildRagdollTerrainRows(0,{0,0,1},{0,0,1},points,material,rows) == 2);
    CHECK(BuildRagdollTerrainRows(0,{0,0,1},{0,0,1},{},material,rows) == 0);
    rows[0].error = 123.f;
    CHECK(BuildRagdollTerrainRows(0,{0,0,1},{0,0,1},points,material,
          std::span<RagdollPreparedTerrainRow>(rows.data(),1)) == 0);
    CHECK(rows[0].error == 123.f);
}

static void ragdollAccelerationBias() {
    std::array<RagdollImpulseBody,1> velocity {}, solved {};
    std::array<std::array<float,8>,1> acceleration {};
    velocity[0].motion[0] = 4.f;
    acceleration[0][0] = 2.f;
    RagdollImpulseRow row;
    BuildRagdollContactRow(row,0,{0,0,0},{1,0,0});
    CHECK(PrepareRagdollRowBias(row,velocity,acceleration,.5f,-1.f,0.f,.25f));
    CHECK(row.bias == -9.5f);
    const float prior = row.bias;
    CHECK(!PrepareRagdollRowBias(row,velocity,acceleration,0.f,0.f,0.f,0.f));
    CHECK(row.bias == prior);
    solved[0].motion[0] = -3.f;
    ApplyRagdollSolvedAcceleration(velocity[0],acceleration[0],solved[0],.5f);
    CHECK(velocity[0].motion[0] == 3.5f);
}

static void ragdollAngularLimits() {
    RagdollAxisSettings axis;
    RagdollAxisTerms terms;
    CHECK(!RagdollAngularTerms(axis,terms));
    axis.limited = true;
    axis.minimum = -1.f; axis.maximum = 1.f;
    CHECK(RagdollLimitStop(-1.f,-1.f,1.f) == RagdollAxisStop::Lower);
    CHECK(RagdollLimitStop(1.f,-1.f,1.f) == RagdollAxisStop::Upper);
    CHECK(RagdollLimitStop(0.f,-1.f,1.f) == RagdollAxisStop::Interior);
    axis.position = -2.f; axis.stop = RagdollAxisStop::Lower;
    CHECK(RagdollAngularTerms(axis,terms));
    CHECK(terms.error == -1.f && terms.lower == 0.f && terms.upper > 1.e30f);
    axis.position = 2.f; axis.stop = RagdollAxisStop::Upper;
    CHECK(RagdollAngularTerms(axis,terms));
    CHECK(terms.error == 1.f && terms.lower < -1.e30f && terms.upper == 0.f);
    axis.motor = true; axis.maximumForce = 10.f;
    axis.targetSpeed = -2.f;
    CHECK(RagdollAngularTerms(axis,terms));
    CHECK(terms.firstTorque == 10.f && terms.upper == 0.f);
    axis.position = -2.f; axis.targetSpeed = 2.f;
    CHECK(RagdollAngularTerms(axis,terms));
    CHECK(terms.firstTorque == -10.f && terms.lower == 0.f);
    axis.position = 0.f;
    CHECK(RagdollAngularTerms(axis,terms));
    CHECK(terms.error == 0.f && terms.targetSpeed == 2.f &&
          terms.lower == -10.f && terms.upper == 10.f);
    axis.predictive = true; axis.predictionTime = .75f;
    CHECK(RagdollAngularTerms(axis,terms));
    CHECK(terms.error == -1.f && terms.targetSpeed == 0.f);
}

static void ragdollInertia() {
    std::array<float,9> shape {};
    CHECK(cdc::RagdollShapeInertia(true,12.f,2.f,2.f,3.f,shape));
    CHECK(shape[0] == 52.f && shape[4] == 40.f && shape[8] == 20.f);
    const auto box = shape;
    CHECK(!cdc::RagdollShapeInertia(false,0.f,1.f,1.f,0.f,shape));
    CHECK(shape == box);
    CHECK(cdc::RagdollShapeInertia(false,10.f,0.f,2.f,0.f,shape));
    CHECK(std::fabs(shape[0]-16.f) < .0001f);
    CHECK(std::fabs(shape[8]-16.f) < .0001f);
    const auto rotated = cdc::RotateRagdollInertia(box,{0.f,0.f,0.f,1.f});
    CHECK(rotated == box);
    std::array<float, 9> inverse {};
    CHECK(cdc::InvertRagdollInertia({2,0,0,0,4,0,0,0,8}, inverse));
    CHECK(inverse[0] == .5f && inverse[4] == .25f && inverse[8] == .125f);
    const auto previous = inverse;
    CHECK(!cdc::InvertRagdollInertia({}, inverse));
    CHECK(inverse == previous);
    CHECK(!cdc::InvertRagdollInertia({-1,0,0,0,1,0,0,0,1}, inverse));
}
// In which order people walk along a route, and what they do on the way
static void patrols() {
    using Node = dtp::WaypointNode;
    using Set = dtp::WaypointSet;
    std::vector<Node> nodes(4);
    Set set{};
    for (int i = 0; i < 4; ++i) set.matrix[i][i] = 1, nodes[i].position[0] = i * 100.f, nodes[i].axes[1][1] = 1;
    set.nodes = nodes.data(), set.numNodes = 4;
    std::string closed;
    auto walk = [&](uint32_t mode, int32_t node, int steps) {
        set.mode = mode;
        int8_t direction = 1;
        std::string way;
        for (int i = 0; i < steps; ++i) {
            bool blocked = false;
            node = PATROL_Next(set, node, direction, blocked, [&](int32_t n) { return closed.find(char('0' + n)) == std::string::npos; });
            way += node < 0 ? '-' : char('0' + node);
            if (blocked) way += '!';
        }
        return way;
    };
    CHECK(walk(Set::Loop, 0, 6) == "123012" && walk(Set::OneWay, 1, 4) == "23--" && walk(Set::BackAndForth, 0, 8) == "12321012");
    closed = "2";
    CHECK(walk(Set::Loop, 0, 3) == "13!0" && walk(Set::BackAndForth, 1, 3) == "3!1!0" && walk(Set::OneWay, 1, 1) == "3!");
    closed = "3";
    CHECK(walk(Set::OneWay, 2, 1) == "2!");
    closed = "0123";
    for (uint32_t mode : {0, 1, 2}) { const auto way = walk(mode, 1, 1); CHECK(way == "-!" || way == "1!"); }
    closed = "";
    for (int32_t node : {-1, 4, 99}) CHECK(walk(Set::Loop, node, 1) == "-");
    set.numNodes = 1;
    CHECK(walk(Set::Loop, 0, 1) == "-" && walk(Set::BackAndForth, 0, 1) == "-");
    set.numNodes = 2;
    CHECK(walk(Set::BackAndForth, 0, 4) == "1010");
    set.numNodes = 4;

    CHECK(PATROL_Nearest(set, {190, 0, 0, 0}) == 2);
    nodes[2].kind = Node::Unknown8;
    CHECK(PATROL_Nearest(set, {190, 0, 0, 0}) == 1);
    set.matrix[3][0] = 1000;
    CHECK(near(PATROL_Position(set, 1), 1100, 0, 0) && near(PATROL_Facing(set, 1), 0, 1, 0) && PATROL_Nearest(set, {0, 0, 0, 0}) == 0);
    set.numNodes = 0;
    CHECK(PATROL_Nearest(set, {}) == -1);
    set.numNodes = 4;

    using Stop = PatrolStop;
    auto stop = [&](bool blocked = false, uint32_t roll = 50) { return PATROL_StopAt(set, 0, blocked, roll, .5f); };
    CHECK(stop().what == Stop::Nothing && stop(true).what == Stop::Stand && stop(true).seconds == 2);
    nodes[0].kind = Node::WaitForever;
    CHECK(stop().what == Stop::Stand && stop().forever);
    dtp::WaypointWait wait{50, 2, 4};
    nodes[0].kind = Node::Wait, nodes[0].wait = &wait;
    CHECK(stop().what == Stop::Stand && near(stop().seconds, 3) && !stop().forever && stop(false, 51).what == Stop::Nothing && stop(true, 100).what == Stop::Stand);
    wait.percent = 0;
    CHECK(stop(false, 1).what == Stop::Nothing);
    nodes[0].wait = nullptr;
    CHECK(stop().what == Stop::Nothing);
    dtp::WaypointLook::Point point{};
    dtp::WaypointLook look{100, &point, 1, 2};
    nodes[0].kind = Node::LookAt, nodes[0].look = &look;
    CHECK(stop().what == Stop::Look && near(stop().seconds, 1.5f));
    nodes[0].kind = Node::LookForever;
    CHECK(stop().what == Stop::Look && stop().forever);
    look.point = nullptr;
    CHECK(stop().what == Stop::Nothing);
    dtp::NpcAtAnchor at{};
    at.list.percent = 100, at.list.count = 1;
    nodes[0].kind = Node::Here, nodes[0].here = &at.list;
    CHECK(stop().what == Stop::Occupation && !stop().forever);
    nodes[0].kind = Node::AtAnchor, nodes[0].atAnchor = &at;
    at.list.stays = 1;
    CHECK(stop().what == Stop::Occupation && stop().forever);
    at.list.stays = 0, set.numNodes = 1;
    CHECK(stop().forever);
    at.list.count = 0;
    CHECK(stop().what == Stop::Nothing);
}

void coverChecks(); // cover.cpp

int main() {
    animatedHistory();
    shapeFrames();
    bindTranslationSums();
    initialBodyPlacement();
    animatedAngularVelocity();
    animatedInitialVelocity();
    retailStepPolicy();
    terrainReduction();
    ragdollTerrainRows();
    ragdollAccelerationBias();
    ragdollAngularLimits();
    ragdollInertia();
    places();
    patrols();
    obstacles();
    reading();
    paths();
    following();
    falling();
    ragdoll();
    coverChecks();
    std::puts("movement passed");
}
