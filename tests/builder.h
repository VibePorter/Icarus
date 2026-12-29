#pragma once
#include "cdcResource/DRMReader.h"
#include <cstdint>
#include <string>
#include <vector>

// Byte-level DRM builder. It deliberately shares no layout with the engine.
struct Part {
    uint32_t type, id;
    std::vector<char> bytes;
    std::vector<uint32_t> fixups[5];
    uint32_t resourceType = 0;
    void put(uint32_t at, uint32_t v) { cdc::drm::storeSlot(bytes.data() + at, v); }
    void local(uint32_t site, uint32_t offset) { fixups[0].insert(fixups[0].end(), {site, offset}); }
    void cross(uint32_t site, uint32_t section, uint32_t offset) {
        const uint64_t v = section | uint64_t(site / 4) << 14 | uint64_t(offset) << 38;
        fixups[1].insert(fixups[1].end(), {uint32_t(v), uint32_t(v >> 32)});
    }
    void byId(uint32_t site, uint32_t kind, uint32_t id) { // kind is the handler type
        put(site, id);
        fixups[4].push_back(site / 4 | kind << 25);
    }
};

inline std::vector<char> build(const std::vector<Part>& sections, const std::string& dependency = "") {
    std::vector<char> out(32 + sections.size() * 20);
    auto put = [&](size_t at, uint32_t v) { cdc::drm::storeSlot(out.data() + at, v); };
    auto align = [&] { out.resize((out.size() + 15) & ~size_t(15)); };
    const auto dependencyBytes = dependency.empty() ? 0 : dependency.size() + 1;
    put(4, uint32_t(dependencyBytes));
    put(24, uint32_t(sections.size()));
    out.insert(out.end(), dependency.c_str(), dependency.c_str() + dependencyBytes);
    for (size_t i = 0; i < sections.size(); ++i) {
        const auto& s = sections[i];
        std::vector<uint32_t> words(5);
        for (int k = 0; k < 5; ++k) {
            words[k] = uint32_t(s.fixups[k].size() / (k < 2 ? 2 : 1));
            words.insert(words.end(), s.fixups[k].begin(), s.fixups[k].end());
        }
        put(32 + i*20, uint32_t(s.bytes.size()));
        put(36 + i*20, s.type);
        put(40 + i*20, uint32_t(words.size() * 4) << 8 | s.resourceType << 1);
        put(44 + i*20, s.id);
        put(48 + i*20, 1);
        align();
        for (auto w : words) { out.resize(out.size() + 4); put(out.size() - 4, w); }
        align();
        out.insert(out.end(), s.bytes.begin(), s.bytes.end());
    }
    return out;
}
