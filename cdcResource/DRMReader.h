#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <utility>
#include <vector>
#include "libdeflate/libdeflate.h"

// Disk records are little-endian. Never overlay them with native pointers or bitfields.

namespace cdc::drm {
inline void storeSlot(char* dst, uint32_t value) {
    for (unsigned i = 0; i < 4; ++i)
        dst[i] = static_cast<char>(value >> (8 * i));
}

inline uint32_t word(const char* p) {
    auto b = reinterpret_cast<const unsigned char*>(p);
    return b[0] | (uint32_t(b[1]) << 8) | (uint32_t(b[2]) << 16) | (uint32_t(b[3]) << 24);
}

struct Cursor {
    size_t pos, size;
    bool take(size_t n) {
        if (n > size - pos) return false;
        pos += n;
        return true;
    }
    bool align() { return take((16 - pos % 16) % 16); }
};

// Only replace the input after all chunks decode. Raw DRM stays in place.
inline bool unpack(std::vector<char>& data) {
    if (data.size() < 4) return false;
    if (word(data.data()) != 0x4D524443) return true;
    if (data.size() < 16) return false;
    const auto count = word(data.data() + 8);
    if (!count || count > (data.size() - 16) / 8) return false;
    Cursor src{16 + size_t(count) * 8, data.size()};
    std::vector<char> out;
    std::unique_ptr<libdeflate_decompressor, decltype(&libdeflate_free_decompressor)>
        decompressor(nullptr, libdeflate_free_decompressor);
    for (size_t i = 0; i < count; ++i) {
        const auto* entry = data.data() + 16 + i * 8;
        const auto kind = word(entry) & 255;
        const auto length = word(entry) >> 8;
        const auto packed = word(entry + 4);
        if (!src.align() || !length || !packed) return false;
        const auto start = src.pos;
        if (!src.take(packed) || (kind != 1 && kind != 2) ||
            (kind == 1 && packed != length)) return false;
        const auto offset = out.size();
        const size_t padded = (length + 15u) & ~15u;
        if (padded > out.max_size() - offset || padded > UINT32_MAX - offset) return false;
        out.resize(offset + padded);
        if (kind == 1)
            std::memcpy(out.data() + offset, data.data() + start, length);
        else {
            if (!decompressor) decompressor.reset(libdeflate_alloc_decompressor());
            // Without a place for the actual size it has to be the given one
            if (!decompressor || libdeflate_zlib_decompress(decompressor.get(), data.data() + start, packed,
                    out.data() + offset, length, nullptr) != LIBDEFLATE_SUCCESS)
                return false;
        }
    }
    data.swap(out);
    return true;
}

struct Section {
    uint32_t size, id, languages, attributes;
    uint8_t type, unknown05;
    uint16_t version;
    size_t payload;
};
struct Fixup {
    uint32_t source, site, target, offset;
    uint8_t kind;
};
// Keep the resolved value native-width until the engine chooses a storage
// policy. A missing handler skips the patch. A missing kind-4 ID writes null.
template<class Base, class Lookup>
bool resolve(const Fixup& f, const char* slot, Base base, Lookup lookup, uintptr_t& value) {
    if (f.kind < 2) {
        const uintptr_t address = base(f.target);
        if (!address || f.offset > UINTPTR_MAX - address) return false;
        value = address + f.offset;
        return true;
    }
    return lookup(f.target, word(slot), f.kind == 4, value);
}

struct Plan {
    uint32_t root;
    size_t dependencies, dependencyBytes;
    std::vector<Section> sections;
    std::vector<Fixup> fixups;
};

inline bool decode(const char* data, size_t size, Plan& result) {
    if (!data || size < 32) return false;
    const uint32_t count = word(data + 24);
    Plan plan{};
    plan.root = word(data + 28);
    if (!count || count > (size - 32) / 20 ||
        (plan.root != UINT32_MAX && plan.root >= count)) return false;
    Cursor cursor{32 + size_t(count) * 20, size};
    if (!cursor.take(word(data + 8))) return false;
    plan.dependencies = cursor.pos;
    plan.dependencyBytes = word(data + 4);
    if (!cursor.take(plan.dependencyBytes)) return false;
    if (plan.dependencyBytes && data[cursor.pos - 1] != 0) return false;

    plan.sections.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        const auto* h = data + 32 + size_t(i) * 20;
        const auto meta = word(h + 4);
        const auto attrs = word(h + 8);
        const auto relocSize = attrs >> 8;
        Section s{word(h), word(h + 12), word(h + 16), attrs, uint8_t(meta),
                  uint8_t(meta >> 8), uint16_t(meta >> 16), 0};
        if (s.type >= 16 || !cursor.align()) return false;
        const auto* reloc = data + cursor.pos;
        if (!cursor.take(relocSize) || !cursor.align()) return false;
        s.payload = cursor.pos;
        if (!cursor.take(s.size)) return false;
        plan.sections.push_back(s);
        if (!relocSize) continue;
        // The reference has no definition for type 3. Never guess its stride.
        if (relocSize < 20 || word(reloc + 12)) return false;
        size_t pos = 20;
        for (uint8_t kind = 0; kind < 5; ++kind) {
            const auto n = word(reloc + 4 * kind);
            const size_t stride = kind < 2 ? 8 : 4;
            if (n > (relocSize - pos) / stride) return false;
            for (uint32_t j = 0; j < n; ++j, pos += stride) {
                const auto lo = word(reloc + pos);
                Fixup f{i, 0, i, 0, kind};
                if (kind == 0) {
                    f.site = lo;
                    f.offset = word(reloc + pos + 4);
                } else if (kind == 1) {
                    const auto bits = lo | (uint64_t(word(reloc + pos + 4)) << 32);
                    f.target = lo & 0x3fff;
                    f.site = uint32_t((bits >> 14) & 0xffffff) * 4;
                    f.offset = uint32_t(bits >> 38);
                    if (f.target >= count) return false;
                } else {
                    f.site = (lo & 0x1ffffff) * 4;
                    f.target = lo >> 25;
                    if (f.target >= 16) return false;
                }
                if (s.size < 4 || f.site > s.size - 4) return false;
                plan.fixups.push_back(f);
            }
        }
    }
    // Files can store one-past-end addresses. Consumers that read through a
    // relocation still need to validate the extent of the requested data.
    for (const auto& f : plan.fixups)
        if (f.kind < 2 && f.offset > plan.sections[f.target].size) return false;
    result = std::move(plan);
    return true;
}
}
