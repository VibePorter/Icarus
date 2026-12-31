#include "render.h"
#include "cdcSound/Speech.h"
#include "game/Subtitles.h"

namespace {
struct Voice : cdc::Speech {
    bool plays = true, knows = true;
    float time = 0, volume = 1;
    bool IsPlaying() override { return plays; }
    bool GetTime(float& seconds) override { if (knows) seconds = time; return knows; }
    float GetVolume() override { return volume; }
    void SetPosition(const cdc::Vector&) override {}
    void Hold(bool) override {}
    void Stop() override { plays = false; }
};
std::shared_ptr<Voice> voice() { return std::make_shared<Voice>(); }

void pieces() {
    Subtitles s;
    auto v = voice();
    auto at = [&](float time) { v->time = time; s.Update(0); return s.Text(); };
    CHECK(s.Text().empty());
    CHECK(s.Show(1, "One.//(2.5)\\Two (2).//(4)\\Three.", 0, v));
    CHECK(at(0) == "One." && at(2.4f) == "One." && at(2.5f) == "Two (2)." && at(4) == "Three." && at(99) == "Three.");
    v->plays = false;
    CHECK(at(99).empty());

    // Several at once, and what the installed texts have by mistake
    v = voice();
    CHECK(s.Show(1, "A//(1)\\B//(2)\\C", 0, v) && at(5) == "C");
    v = voice();
    CHECK(s.Show(2, "A//(140,65)\\B//(13:532)\\C//(20)", 0, v));
    CHECK(at(100) == "A" && at(140) == "C" && at(500) == "C");
    v = voice();
    CHECK(s.Show(3, "A//(0.0)\\B", 0, v) && at(50) == "A");
    v = voice();
    CHECK(s.Show(4, "A//(3)\\", 0, v) && at(50) == "A");
    v = voice();
    CHECK(s.Show(5, "A//(", 0, v) && at(1) == "A");
    v = voice();
    CHECK(s.Show(6, "Half//(9)\\//(10)\\", 0, v) && at(9).empty());
    CHECK(!s.Show(7, "", 0, voice()) && !s.Show(7, nullptr, 0, voice()));
}

void importance() {
    Subtitles s;
    auto a = voice(), b = voice(), c = voice();
    CHECK(s.Show(1, "bark", 3, a) && !s.Show(2, "less", 4, b) && s.Text() == "bark");
    CHECK(s.Show(2, "equal", 3, b) && s.Text() == "equal"); // the newest first
    b->plays = false, s.Update(0);
    CHECK(s.Text() == "bark"); // comes back
    CHECK(s.Show(3, "more", 1, c) && s.Text() == "more");
    c->plays = false, s.Update(0);
    CHECK(s.Text().empty() && a->plays); // the others are gone
    CHECK(!s.Show(4, "unknown", 8, a) && s.Show(4, "last", 7, a));
    s.Clear();
    CHECK(s.Text().empty());

    // One that waits goes on with its time
    a = voice(), b = voice();
    s.Show(1, "A//(1)\\B", 0, a), s.Show(2, "C", 0, b);
    a->time = 2, b->plays = false, s.Update(0);
    CHECK(s.Text() == "B");
}

void voices() {
    Subtitles s;
    auto a = voice(), b = voice();
    CHECK(s.Show(1, "A//(1)\\B", 0, a));
    a->time = 2, s.Update(0);
    CHECK(!s.Show(1, "A//(1)\\B", 0, a) && s.Text() == "B"); // the same one
    CHECK(s.Show(1, "A//(1)\\B", 0, b) && s.Text() == "A");  // said again
    a->plays = false, s.Update(0);
    CHECK(s.Text() == "A");
    b.reset(), s.Update(0);
    CHECK(s.Text().empty());

    // Too far away to be heard
    a = voice(), s.Show(1, "A", 0, a);
    auto heard = [&](float volume) { a->volume = volume; s.Update(0); return !s.Text().empty(); };
    CHECK(heard(.07f) && !heard(.06f) && !heard(.08f) && heard(.09f) && heard(.07f));

    // An audio device without a clock, also while paused
    a = voice(), a->knows = false, s.Clear();
    s.Show(1, "A//(1)\\B", 0, a);
    s.Update(.9f), s.Update(0), s.Update(0);
    CHECK(s.Text() == "A");
    s.Update(.2f);
    CHECK(s.Text() == "B");

    s.Clear();
    CHECK(s.Show(1, "without", 0, nullptr) && !s.Show(1, "without", 0, nullptr));
    s.Update(5), s.Update(0);
    CHECK(s.Text() == "without");
    s.Update(1);
    CHECK(s.Text().empty());
}
}

int main() {
    pieces();
    importance();
    voices();
}
