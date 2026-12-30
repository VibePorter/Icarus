#pragma once
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>

// Writes archives with faces and with what they speak. Shares nothing with the engine.
struct FaceBytes {
    std::vector<char> bytes, body;
    std::vector<std::string> names;

    static void add(std::vector<char>& to, const void* data, size_t size) { to.insert(to.end(), static_cast<const char*>(data), static_cast<const char*>(data) + size); }
    static void add(std::vector<char>& to, uint32_t v) { add(to, &v, 4); }
    static void add(std::vector<char>& to, const std::string& s) { add(to, uint32_t(s.size())); add(to, s.data(), s.size()); }
    void word(uint32_t v) { add(body, v); }
    void reals(std::initializer_list<float> values) { for (float v : values) add(body, &v, 4); }
    void name(const std::string& s) {
        uint32_t i = 0;
        while (i < names.size() && names[i] != s) ++i;
        if (i == names.size()) names.push_back(s);
        word(i);
    }
    std::vector<char> finish() const {
        std::vector<char> out;
        add(out, "FACE", 4);
        for (uint32_t v : {0x6C2u, 0u}) add(out, v);
        add(out, std::string("somebody")), add(out, std::string("a test\0", 7)); // some strings end with a zero
        add(out, 1000u);
        const uint16_t one = 1;
        add(out, &one, 2);
        add(out, 1u); // classes
        add(out, 7u), add(out, 1u), add(out, std::string("FxThing")), add(out, &one, 2);
        add(out, uint32_t(names.size()));
        for (auto& s : names) add(out, s);
        add(out, 0u);
        out.insert(out.end(), body.begin(), body.end());
        return out;
    }

    // Two bones and two shapes: "open" moves the first bone by 1, 2, 3 and "turn" turns the second by 90 degrees about z
    static std::vector<char> actor() {
        FaceBytes f;
        const float half = .70710678f;
        f.name("person");
        f.word(2);
        for (uint32_t i = 0; i < 2; ++i) {
            f.name(i ? "lip" : "jaw");
            f.reals({10, 20, 30}), f.reals({-1, 0, 0, 0}), f.reals({1, 1, 1}), f.reals({-1, 0, 0, 0});
            f.word(0x7FFFFFFF), f.reals({1}), f.word(1);
            f.word(i), f.name(i ? "lip" : "jaw");
            if (i) f.reals({0, 0, 0}), f.reals({half, 0, 0, half});
            else f.reals({1, 2, 3}), f.reals({-1, 0, 0, 0});
            f.reals({0, 0, 0});
        }
        f.word(2);
        for (const char* node : {"open", "turn"}) f.word(4), f.name(node), f.reals({0, 1, 1, 1}), f.word(0), f.word(0), f.word(0);
        return f.finish();
    }
    // "open" goes from 0 at -0.5 s to 1 at 0.5 s and 2 at 1 s, "turn" is always 1, and there is one more
    static std::vector<char> speech() {
        FaceBytes f;
        f.name("set"), f.name("person"), f.name("group");
        f.word(1), f.name("line"), f.word(3);
        for (const char* node : {"open", "unknown", "turn"}) f.name(node), f.word(0);
        f.word(5);
        f.reals({-.5f, 0, 1, 1}), f.reals({.5f, 1, 1, 2}), f.reals({1, 2, 2, 0}), f.reals({0, 9, 0, 0}), f.reals({0, 1, 0, 0});
        f.word(3), f.word(3), f.word(1), f.word(1);
        f.reals({.16f, .22f}), f.word(0), f.word(0), f.word(0), f.word(~0u);
        return f.finish();
    }
};
