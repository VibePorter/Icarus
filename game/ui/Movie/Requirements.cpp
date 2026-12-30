#include "Requirements.h"
#include <utility>

namespace icarus::movie {
namespace {
struct Reader {
    const uint8_t* p;
    size_t size, pos = 0;
    bool skip(size_t n) { if (n > size - pos) return false; pos += n; return true; }
    bool byte(uint8_t& v) { if (pos == size) return false; v = p[pos++]; return true; }
    bool word(uint16_t& v) {
        if (size - pos < 2) return false;
        v = p[pos] | (uint16_t(p[pos + 1]) << 8); pos += 2; return true;
    }
    bool dword(uint32_t& v) {
        uint16_t lo, hi; if (!word(lo) || !word(hi)) return false;
        v = lo | (uint32_t(hi) << 16); return true;
    }
};
struct Analyzer {
    Requirements result;
    AnalysisLimits limits;
    size_t stringBytes = 0;
    bool text(Reader& r, std::string& s, bool counted = false) {
        size_t begin = r.pos, length = 0;
        if (counted) { uint8_t n; if (!r.byte(n)) return false; begin = r.pos; length = n; if (!r.skip(n)) return false; }
        else {
            while (r.pos < r.size && r.p[r.pos]) ++r.pos;
            if (r.pos == r.size) return false;
            length = r.pos - begin; ++r.pos;
        }
        if (length > limits.maxStringBytes - stringBytes) return false;
        stringBytes += length;
        s.assign(reinterpret_cast<const char*>(r.p + begin), length);
        return true;
    }
    bool name(Reader& r) {
        std::string value;
        if (!text(r, value) || result.scriptNames.size() >= limits.maxNames) return false;
        result.scriptNames.insert(std::move(value)); return true;
    }
    bool actions(Reader r, unsigned depth) {
        if (depth > limits.maxDepth) return false;
        ++result.actionBlocks;
        while (r.pos < r.size) {
            uint8_t op; if (!r.byte(op)) return false;
            if (!op) return r.pos == r.size;
            if (result.instructions >= limits.maxInstructions) return false;
            ++result.instructions; ++result.opcodes[op];
            uint16_t length = 0;
            if (op >= 0x80 && !r.word(length)) return false;
            if (length > r.size - r.pos) return false;
            Reader payload{r.p + r.pos, length}; r.pos += length;
            uint16_t body = 0;
            if (op == 0x88) { // ConstantPool
                uint16_t count; if (!payload.word(count)) return false;
                for (unsigned i = 0; i < count; ++i) if (!name(payload)) return false;
            } else if (op == 0x96) { // Push
                while (payload.pos < payload.size) {
                    uint8_t type; if (!payload.byte(type)) return false;
                    switch (type) {
                    case 0: if (!name(payload)) return false; break;
                    case 1: case 7: if (!payload.skip(4)) return false; break;
                    case 2: case 3: break;
                    case 4: case 5: case 8: if (!payload.skip(1)) return false; break;
                    case 6: if (!payload.skip(8)) return false; break;
                    case 9: if (!payload.skip(2)) return false; break;
                    default: return false;
                    }
                }
            } else if (op == 0x9b || op == 0x8e) { // Function / Function2 header, body follows record.
                uint16_t count;
                if (!name(payload) || !payload.word(count)) return false;
                if (op == 0x8e && !payload.skip(3)) return false;
                for (unsigned i = 0; i < count; ++i) {
                    if (op == 0x8e && !payload.skip(1)) return false;
                    if (!name(payload)) return false;
                }
                if (!payload.word(body)) return false;
            } else if (op == 0x94) { // With header, body follows record.
                if (!payload.word(body)) return false;
            } else if (op == 0x8f) { // Try header, three consecutive action bodies.
                uint8_t flags; uint16_t sizes[3];
                if (!payload.byte(flags)) return false;
                for (auto& n : sizes) if (!payload.word(n)) return false;
                if (flags & 4) { if (!payload.skip(1)) return false; }
                else if (!name(payload)) return false;
                if (payload.pos != payload.size) return false;
                for (auto n : sizes) {
                    if (n > r.size - r.pos || (n && !actions({r.p + r.pos, n}, depth + 1))) return false;
                    r.pos += n;
                }
            } else { payload.pos = payload.size; } // Other operands are opaque at this stage.
            if (payload.pos != payload.size) return false;
            if (body) {
                if (body > r.size - r.pos || !actions({r.p + r.pos, body}, depth + 1)) return false;
                r.pos += body;
            }
        }
        return true; // Size-bounded function/try/with bodies need not end in ActionEnd.
    }
    bool tag(uint16_t code, Reader r) {
        if (result.images.size() + result.imports.size() + result.exports.size() + result.fonts.size() >= limits.maxNames)
            return false;
        if (code == 1009) {
            ExternalImage image{};
            if (!r.dword(image.id) || !r.word(image.format) || !r.word(image.width) || !r.word(image.height) ||
                !text(r, image.name, true) || !text(r, image.file, true)) return false;
            result.images.push_back(std::move(image));
        } else if (code == 57 || code == 71 || code == 56) {
            std::string library;
            if (code != 56 && !text(r, library)) return false;
            if (code == 71 && !r.skip(2)) return false;
            uint16_t count; if (!r.word(count)) return false;
            if (count > (r.size - r.pos) / 3) return false;
            for (unsigned i = 0; i < count; ++i) {
                if (result.imports.size() + result.exports.size() >= limits.maxNames ||
                    library.size() > limits.maxStringBytes - stringBytes) return false;
                stringBytes += library.size();
                ImportedAsset asset{}; asset.library = library;
                if (!r.word(asset.id) || !text(r, asset.name)) return false;
                (code == 56 ? result.exports : result.imports).push_back(std::move(asset));
            }
            return r.pos == r.size;
        } else if (code == 48 || code == 75) {
            EmbeddedFont font{};
            if (!r.word(font.id) || !r.byte(font.flags) || !r.byte(font.language) ||
                !text(r, font.name, true) || !r.word(font.glyphs)) return false;
            result.fonts.push_back(std::move(font));
        } else if (code == 12 || code == 59) {
            if (code == 59 && !r.skip(2)) return false;
            result.actionBytes += r.size - r.pos;
            return actions({r.p + r.pos, r.size - r.pos}, 0);
        } else if (code == 82 || code == 72) { result.hasAS3 = true; }
        return true;
    }
};
}
bool analyze(const MovieFile& movie, Requirements& output, std::string& error, AnalysisLimits limits) {
    error.clear();
    Analyzer a; a.limits = limits;
    for (const auto& tag : movie.tags) {
        if (tag.offset > movie.bytes.size() || tag.size > movie.bytes.size() - tag.offset) {
            error = "tag range outside movie"; return false;
        }
        if (!a.tag(tag.code, {movie.bytes.data() + tag.offset, tag.size})) {
            error = "malformed or over-budget tag " + std::to_string(tag.code) + " at " + std::to_string(tag.offset);
            return false;
        }
    }
    output = std::move(a.result);
    return true;
}
}
