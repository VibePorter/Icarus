#include "cdcObjects/ScreenView.h"
#include "cdcRender/RenderMesh.h"
#include "cdcRender/VertexDeclaration.h"
#include "game/ui/FrameImages.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); std::abort(); } } while (0)

// The screen of a made-up device: a square of 80 units on its front, with the camera one metre before it
using namespace cdc;

static bool near(float a, float b, float e = 0.002f) { return std::fabs(a - b) <= e; }
static bool near(VectorArg a, float x, float y, float z, float e = 0.01f) { return near(a.x, x, e) && near(a.y, y, e) && near(a.z, z, e); }

static Matrix matrix(const std::vector<float>& rows) {
    Matrix m = identity4x4;
    for (int row = 0; row < 4; ++row) for (int i = 0; i < 3; ++i) m.m[row][i] = rows[row * 3 + i];
    return m;
}
// x of the device goes to the right for someone in front of it, y up, and z towards them
static const Matrix device = matrix({0, 1, 0, 0, 0, 1, 1, 0, 0, 1000, 2000, 300});

struct Mesh {
    struct Vertex { float position[3]; int16_t uv[2]; };
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
    std::vector<uint32_t> declaration;
    ModelBatch batches[2] {};
    PrimGroup groups[3] {};
    ModelData data {};

    VertexDecl& decl() { return *reinterpret_cast<VertexDecl*>(declaration.data()); }
    Mesh() {
        auto packed = [](float uv) { return int16_t(std::lround(uv / 16.f * 32767.f)); };
        for (float z : {0.f, 5.f}) // the second square is the screen
            for (int i = 0; i < 4; ++i) {
                const float x = i & 1 ? 40.f : -40.f, y = i & 2 ? 80.f : 0.f;
                vertices.push_back({{x, y, z}, {packed(i & 1 ? 1.f : 0.f), packed(i & 2 ? 0.f : 1.f)}});
            }
        for (uint16_t square : {0, 4, 4}) for (uint16_t corner : {0, 1, 2, 2, 1, 3}) indices.push_back(square + corner);
        declaration.resize(4 + 2 * 2);
        decl().numAttr = 2;
        decl().vertStrideA = sizeof(Vertex);
        decl().attrib[0] = {VertexElem::kPosition, 0, 2, 0};
        decl().attrib[1] = {VertexElem::kTexcoord1, 12, 19, 0};
        for (int i = 0; i < 3; ++i) groups[i].startIndex = i * 6, groups[i].triangleCount = 2;
        batches[0].tab0EntryCount_30 = 2, batches[1].tab0EntryCount_30 = 1;
        for (auto& b : batches) {
            b.vertices = uintptr_t(vertices.data()), b.numVertices = uint32_t(vertices.size());
            b.format = uintptr_t(declaration.data());
        }
        data.meshTable = batches, data.meshCount = 2;
        data.primGroups = groups, data.primGroupCount = 3;
        data.indices = uintptr_t(indices.data()), data.numIndices = uint32_t(indices.size());
    }
    std::vector<MeshTriangle> screen() { return MeshTriangles(data, [](uint32_t group) { return group > 0; }); }
};

static void triangles() {
    Mesh mesh;
    auto found = mesh.screen();
    CHECK(found.size() == 2); // the farther level of detail has it too
    CHECK(near(found[0].position[0], -40, 0, 5) && near(found[1].position[2], 40, 80, 5));
    CHECK(near(found[0].uv[0][0], 0) && near(found[0].uv[0][1], 1) && near(found[1].uv[2][0], 1) && near(found[1].uv[2][1], 0));
    CHECK(MeshTriangles(mesh.data, [](uint32_t group) { return group == 2; }).size() == 2);
    CHECK(MeshTriangles(mesh.data, [](uint32_t) { return false; }).empty());

    // Whatever doesn't fit is left out
    mesh.indices[6] = 8;
    CHECK(mesh.screen().size() == 1);
    mesh.groups[1].triangleCount = 0xFFFFFFFF;
    CHECK(mesh.screen().size() == 2); // from the other one
    mesh.groups[2].startIndex = 0xFFFFFFF0;
    CHECK(mesh.screen().empty());
    Mesh other;
    other.decl().attrib[1].format = 5;
    CHECK(other.screen().empty());
    other.decl().attrib[1].format = 19;
    other.decl().attrib[1].offset = 13;
    CHECK(other.screen().empty());
    other.decl().attrib[1].offset = 12;
    CHECK(other.screen().size() == 2);
    other.data.indices = 0;
    CHECK(other.screen().empty());
    CHECK(MeshTriangles(ModelData {}, [](uint32_t) { return true; }).empty());
}

static void views() {
    // A bone in front of the middle of the screen whose y points away from it
    const Matrix bone = matrix({0, -1, 0, 1, 0, 0, 0, 0, 1, 1316.05f, 2000, 340});
    const Matrix wide = matrix({0, 1, 0, 0, 0, 1, 1, 0, 0, 1000, 2158.025f, 300}); // 50 cm along x
    const float fov = SCREEN_Fov(device, wide, 1.f);
    CHECK(near(fov, 50 * 0.0174533f));
    CHECK(SCREEN_Fov(device, device, 1.f) == 1.f && SCREEN_Fov(wide, device, 1.f) == 1.f);

    const auto view = SCREEN_LookFrom(bone, fov);
    CHECK(near(view.position, 1316.05f, 2000, 340));
    const float expected[4][3] {{0, 0, -1}, {1, 0, 0}, {0, 1, 0}, {-2000, -340, 1316.05f}};
    for (int row = 0; row < 4; ++row) for (int i = 0; i < 3; ++i) CHECK(near(view.matrix.m[row][i], expected[row][i], .01f));

    const float aspect = 16 / 9.f;
    CHECK(near(SCREEN_HorizontalFov(view.VerticalFov(aspect), aspect), fov));
    CHECK(near(SCREEN_HorizontalFov(view.VerticalFov(2.4f), 2.4f), fov) && near(SCREEN_HorizontalFov(view.VerticalFov(1.f), 1.f), fov));
    CHECK(near(SCREEN_Ray(view, aspect, .5f, .5f), -1, 0, 0));
    const float edge = std::tan(fov / 2);
    CHECK(near(SCREEN_Ray(view, aspect, 1.f, 0.f), -1, edge, edge / aspect));

    // The mouse: the window is 290 units wide where the screen is
    Mesh mesh;
    const auto screen = mesh.screen();
    float uv[2];
    auto point = [&](float right, float up) {
        const float width = 2 * edge * 311.05f;
        return SCREEN_Hit(screen, device, view.position, SCREEN_Ray(view, aspect, .5f + right / width, .5f - up / (width / aspect)), uv);
    };
    CHECK(point(0, 0) && near(uv[0], .5f) && near(uv[1], .5f));
    CHECK(point(-30, 20) && near(uv[0], .125f) && near(uv[1], .25f)); // left and above
    CHECK(point(39, -39) && near(uv[0], .9875f) && near(uv[1], .9875f));
    CHECK(!point(41, 0) && !point(0, 41) && !point(-41, -41));
    CHECK(!SCREEN_Hit(screen, device, view.position, {1, 0, 0, 0}, uv)); // behind the camera
    CHECK(!SCREEN_Hit({}, device, view.position, {-1, 0, 0, 0}, uv));
}

// The camera bone of a computer isn't turned, so its -y points away from the screen
static void looksAt() {
    const Matrix bone = matrix({1, 0, 0, 0, 1, 0, 0, 0, 1, 0, -300, 400});
    CHECK(near(SCREEN_Ray(SCREEN_LookFrom(bone, 1.f), 1.5f, .5f, .5f), 0, -1, 0));
    const auto view = SCREEN_LookAt(bone, {0, 100, 100, 1}, 1.f);
    CHECK(near(view.position, 0, -300, 400) && view.fov == 1.f);
    CHECK(near(SCREEN_Ray(view, 1.5f, .5f, .5f), 0, .8f, -.6f));
    const float expected[3][3] {{1, 0, 0}, {0, .6f, .8f}, {0, .8f, -.6f}}; // right, up, forward
    for (int i = 0; i < 3; ++i) for (int axis = 0; axis < 3; ++axis) CHECK(near(view.matrix.m[i][axis], expected[axis][i]));

    // However the bone is turned, the horizon stays level
    const auto turned = SCREEN_LookAt(matrix({0, 0, 1, 1, 0, 0, 0, 1, 0, 0, -300, 400}), {0, 100, 100, 1}, 1.f);
    CHECK(!std::memcmp(&turned.matrix, &view.matrix, sizeof(view.matrix)));
    // At the camera itself there is nothing to look at
    CHECK(near(SCREEN_Ray(SCREEN_LookAt(bone, {0, -300, 400, 1}, 1.f), 1.5f, .5f, .5f), 0, -1, 0));
}

static void moves() {
    const auto from = SCREEN_LookFrom(matrix({0, -1, 0, 1, 0, 0, 0, 0, 1, 100, 0, 0}), 1.f);
    const auto to = SCREEN_LookFrom(matrix({1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 100, 50}), .5f);
    ScreenCamera camera;
    CHECK(!camera.IsAway());
    camera.Update(nullptr, 1.f);
    CHECK(!camera.IsAway() && near(camera.View(from).position, 100, 0, 0));
    camera.Update(&to, ScreenCamera::seconds / 2);
    auto half = camera.View(from);
    CHECK(camera.IsAway() && near(half.position, 50, 50, 25) && near(half.fov, .75f));
    CHECK(near(half.matrix.m[0][2], -std::sqrt(.5f)) && near(half.matrix.m[1][2], -std::sqrt(.5f)) && near(half.matrix.m[2][1], 1));
    CHECK(near(half.matrix.m[3][1], -25, .01f)); // where the camera is, as in every view
    camera.Update(&to, 10.f);
    CHECK(near(camera.View(from).position, 0, 100, 50) && camera.View(from).fov == .5f);
    camera.Update(nullptr, ScreenCamera::seconds / 2);
    CHECK(near(camera.View(from).position, 50, 50, 25));
    camera.Update(nullptr, ScreenCamera::seconds);
    CHECK(!camera.IsAway() && camera.View(from).fov == 1.f);

    // Looking the other way there is no way between, but always a view
    const auto behind = SCREEN_LookFrom(matrix({0, 1, 0, -1, 0, 0, 0, 0, 1, 0, 0, 0}), 1.f);
    camera.Update(&behind, ScreenCamera::seconds / 2);
    CHECK(near(camera.View(from).matrix.m[0][2], 1));
    camera.Reset();
    CHECK(!camera.IsAway());
}

// A reader is closed after its image was queued and before that is drawn
static void frames() {
    struct Image {
        int *alive, users = 1;
        explicit Image(int *alive) : alive(alive) { ++*alive; }
        void AddRef() { ++users; }
        void Release() { if (!--users) { --*alive; delete this; } }
    };
    int alive = 0;
    {
        FrameImages<Image> queued;
        CHECK(!queued.Keep(nullptr)); // a movie that has no image yet
        auto *closed = new Image(&alive), *open = new Image(&alive);
        CHECK(queued.Keep(closed) == closed && queued.Keep(open) == open && queued.Keep(open) == open);
        closed->Release();
        CHECK(alive == 2 && closed->users == 1); // ImGui can still draw it
        queued.Clear();
        CHECK(alive == 1 && open->users == 1); // what stays open is not kept once more
        queued.Clear();
        queued.Keep(open);
        open->Release();
        CHECK(alive == 1);
    }
    CHECK(alive == 0);
}

int main() {
    triangles();
    views();
    looksAt();
    moves();
    frames();
    std::puts("device screen: ok");
}
