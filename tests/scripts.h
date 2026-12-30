#pragma once
#include "render.h"
#include "cdcResource/ScriptSection.h"
#include "cdcScript/ScriptType.h"

// Builds and loads serialized scripts
constexpr uint32_t SCRIPT = 8; // section type

struct Builder {
    Part part;
    Builder(uint32_t id, uint32_t depth) : part{SCRIPT, id, std::vector<char>(0x50)} {
        part.put(0x00, 7);
        part.put(0x08, 0x00220011);
        for (uint32_t i = 0x1C; i < 0x2C; i += 4) part.put(i, 0x11111111 * (i / 4));
        part.put(0x4C, depth | 0x33 << 16);
        part.byId(0x14, SCRIPT, id);
    }
    uint32_t add(const std::vector<uint32_t>& words) {
        const auto at = uint32_t(part.bytes.size());
        part.bytes.resize(at + words.size() * 4);
        for (size_t i = 0; i < words.size(); ++i) part.put(at + uint32_t(i) * 4, words[i]);
        return at;
    }
    uint32_t text(const char* s) {
        const auto at = uint32_t(part.bytes.size());
        part.bytes.insert(part.bytes.end(), s, s + std::strlen(s) + 1);
        part.bytes.resize((part.bytes.size() + 3) & ~size_t(3));
        return at;
    }
    // Address of the first element, after the count
    uint32_t array(uint32_t count, std::vector<uint32_t> words) {
        words.insert(words.begin(), count);
        return add(words) + 4;
    }
    uint32_t members(const std::vector<std::vector<uint32_t>>& list) { // type word, offset and name, value
        std::vector<uint32_t> words;
        for (auto& m : list) words.insert(words.end(), {m[0], 0x00010002, 0, m[1], m[2]});
        return array(uint32_t(list.size()), words);
    }
    uint32_t prototype(uint32_t vtIndex, uint32_t args = 0) {
        const auto at = add({0, 0x0102 | vtIndex << 16, 0x00040003, 0, DataType::FLOAT, 0, 0});
        part.byId(at, SCRIPT, part.id);
        if (args) part.local(at + 0x0C, args);
        return at;
    }
    uint32_t functions(uint32_t count) {
        const auto at = array(count, std::vector<uint32_t>(count * 7));
        part.local(0x38, at);
        for (uint32_t i = 0; i < count; ++i) {
            part.put(at + i * 0x1C + 4, 12 << 16); // locals
            part.put(at + i * 0x1C + 8, (0xA0 + i) | 3 << 16);
            part.put(at + i * 0x1C + 0x10, 0xB0 + i);
        }
        return at;
    }
};

struct Handlers {
    ScriptSection scripts;
    ResolveSection* list[16]{};
    Handlers() { list[SCRIPT] = &scripts; }
    // Malformed scripts must not reach the unchecked in-place path.
    bool load(SectionRecord& record, const std::vector<Part>& parts, bool finish = true) {
        auto bytes = build(parts);
        drm::Plan plan;
        CHECK(drm::decode(bytes.data(), bytes.size(), plan));
        return record.load<storage>(plan, bytes.data(), list, 1, [&](uint32_t, ResolveSection& handler, uint32_t domain) {
            if (finish) handler.HandleResourceEnd(domain, nullptr);
        });
    }
};
