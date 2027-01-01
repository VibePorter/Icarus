#include "render.h"
#include "cdc/dtp/lookat.h"
#include "cdcResource/CharacterData.h"
#include "cdcResource/GenericSection.h"
#include "game/AI/Awareness.h"
#include <cmath>
#include <functional>

// What hostile people see, when they notice it, and their states. All numbers are made up.
using namespace cdc;

static unsigned malformed = 0;
static constexpr float metre = 316.05f;

static void sight() {
    const SightShape shape {100, 10, 5, 2, 50, 20, 40}; // range, then width, up and down at the eyes and at the end
    Matrix eye {};
    for (int i = 0; i < 4; ++i) eye.m[i][i] = 1;
    auto sees = [&](float x, float y, float z) { return shape.Contains(eye, Vector {x, y, z, 0}); };
    CHECK(sees(0, 0, 0) && sees(0, -50, 0) && sees(0, -100, 0) && !sees(0, 1, 0) && !sees(0, -101, 0)); // along -y
    CHECK(sees(4.9f, 0, 0) && !sees(5.1f, 0, 0) && sees(24.9f, -100, 0) && !sees(25.1f, -100, 0) && !sees(-25.1f, -100, 0));
    CHECK(sees(14.9f, -50, 0) && !sees(15.1f, -50, 0) && sees(-14.9f, -50, 0)); // straight sides
    CHECK(sees(0, -100, 19.9f) && !sees(0, -100, 20.1f) && sees(0, -100, -39.9f) && !sees(0, -100, -40.1f));
    CHECK(sees(0, -50, 12.4f) && !sees(0, -50, 12.6f) && sees(0, -50, -20.9f) && !sees(0, -50, -21.1f));
    // Turned by 90 degrees and somewhere else: looks along x now
    eye = {};
    eye.m[0][1] = 1, eye.m[1][0] = -1, eye.m[2][2] = 1, eye.m[3][0] = 1000, eye.m[3][1] = 500, eye.m[3][2] = 30;
    CHECK(sees(1050, 500, 30) && !sees(950, 500, 30) && sees(1100, 524, 30) && !sees(1100, 526, 30) && !sees(1000, 450, 30));
    CHECK(!SightShape {}.Contains(eye, Vector {1000, 500, 30, 0}));
}

static const dtp::ReactionCurve::Point look[] {{0, 0}, {10, 0}, {20, 2}}, attack[] {{0, .5f}, {10, .5f}, {10, 1}, {20, 1}};

static void curves() {
    const dtp::ReactionCurve curve {3, look}, step {4, attack};
    CHECK(curve.Seconds(0) == 0 && curve.Seconds(10 * metre) == 0 && curve.Seconds(20 * metre) == 2 && curve.Seconds(900 * metre) == 2);
    const float middle = curve.Seconds(std::sqrt(250.f) * metre); // halfway between the squares
    CHECK(std::fabs(middle - 1) < 1e-3f);
    CHECK(step.Seconds(9.9f * metre) == .5f && std::fabs(step.Seconds(10.1f * metre) - 1) < 1e-3f);
    CHECK((dtp::ReactionCurve {0, nullptr}).Seconds(5) == 0);
}

static void states() {
    dtp::NpcSettings settings {};
    settings.disturbancePartly = {3, look};
    settings.threatPartly = {4, attack};
    const Vector at {1, 2, 3, 0}, there {4, 5, 6, 0};
    SightData data;
    data.calm.range = 1, data.searching.range = 2, data.hostile.range = 3;
    auto pass = [&](Awareness& mind, bool sees, float metres, Vector where) {
        CHECK(mind.Wait(Awareness::interval));
        return mind.Look(sees, where, metres * metre, settings);
    };
    {
        Awareness mind; // near: suspicious at once, hostile after half a second
        CHECK(mind.state == AiState::Calm && &mind.Shape(data) == &data.calm);
        CHECK(pass(mind, true, 5, at) && mind.state == AiState::Suspicious && mind.knowsPlace && mind.lastSeen.y == 2);
        CHECK(&mind.Shape(data) == &data.calm);
        CHECK(pass(mind, true, 5, there) && mind.state == AiState::Hostile && &mind.Shape(data) == &data.hostile && mind.lastSeen.y == 5);
        unsigned looks = 1;
        while (!pass(mind, false, 5, at)) CHECK(++looks < 100);
        CHECK(mind.state == AiState::LostTarget && looks * Awareness::interval == Awareness::forgetTarget);
        CHECK(mind.lastSeen.y == 5 && mind.knowsPlace && &mind.Shape(data) == &data.searching);
        Awareness again = mind;
        for (looks = 1; !pass(mind, false, 5, at); ++looks) CHECK(looks < 100);
        CHECK(mind.state == AiState::CalmedDown && !mind.knowsPlace && &mind.Shape(data) == &data.calm);
        CHECK(!pass(again, true, 5, at) && pass(again, true, 5, at) && again.state == AiState::Hostile);
    }
    {
        Awareness mind; // far: two seconds until something is there, one more until it is a threat
        unsigned looks = 1;
        while (!pass(mind, true, 20, at)) CHECK(++looks < 100 && mind.state == AiState::Calm);
        CHECK(looks == 5 && mind.state == AiState::Suspicious);
        CHECK(!pass(mind, true, 20, at) && pass(mind, true, 20, at) && mind.state == AiState::Hostile);
    }
    {
        Awareness mind; // a short glance from afar is nothing, and time does not add up over breaks
        for (int i = 0; i < 20; ++i) CHECK(!pass(mind, i % 4 != 3, 20, at));
        CHECK(mind.state == AiState::Calm);
    }
    {
        Awareness mind; // suspicious, but then there is nothing
        CHECK(pass(mind, true, 5, at));
        unsigned looks = 1;
        while (!pass(mind, false, 5, at)) CHECK(++looks < 100);
        CHECK(mind.state == AiState::Calm && !mind.knowsPlace);
    }
    Awareness mind; // looks at once, then twice per second
    CHECK(mind.Wait(.01f) && !mind.Wait(.25f) && !mind.Wait(.2f) && mind.Wait(.1f) && !mind.Wait(0));
}

static void reader() {
    constexpr uint32_t SENSES = 0x6F0, SIZE = 0x760;
    auto read = [](bool valid, int32_t bone, const std::function<void(Part&)>& change) {
        Part p{0, 1, std::vector<char>(SIZE)};
        p.put(0, 0x53 << 16), p.put(4, 0xB00B), p.put(SENSES + 4, 0xABCD005F);
        for (uint32_t i = 0; i < 21; ++i) {
            const float v = i + 1.f;
            std::memcpy(&p.bytes[SENSES + 0x1C + i * 4], &v, 4);
        }
        change(p);
        GenericSection generic;
        ResolveSection* handlers[16] = {&generic};
        auto file = build({p});
        drm::Plan plan;
        CHECK(drm::decode(file.data(), file.size(), plan));
        SectionRecord record;
        CHECK(record.load<storage>(plan, file.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));
        SightData data;
        data.eyeBone = 3;
        CHECK(readSight(record, reinterpret_cast<uintptr_t>(record.get(0)->base()), data) == valid && data.eyeBone == bone);
        malformed += !valid;
        if (bone >= 0) CHECK(data.calm.range == 1 && data.calm.farDown == 7 && data.searching.range == 8 && data.hostile.range == 15 && data.hostile.farDown == 21);
    };
    read(true, 0x5F, [](Part&) {});
    read(true, -1, [](Part& p) { p.put(0, 3 << 16); }); // the player
    read(true, -1, [](Part& p) { p.put(4, 0); });
    read(true, -1, [](Part& p) { p.put(SENSES + 4, 0xFFFF); });
    read(false, -1, [](Part& p) { p.put(SENSES + 0x30, 0x7FC00000); });
    read(false, -1, [](Part& p) { p.bytes.resize(SIZE - 0x20); });
}

int main() {
    sight();
    curves();
    states();
    reader();
    std::printf("%zu-bit enemies passed, %u malformed objects\n", sizeof(void*) * 8, malformed);
}
