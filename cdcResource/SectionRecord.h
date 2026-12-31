#pragma once
#include "DRMReader.h"
#include "ResolveSection.h"
#include <algorithm>
#include <optional>

namespace cdc {

// A record owns one handler reference for each successful StartResource,
// including cache hits. The handler registry must outlive all records.
struct SectionRecord {
    struct Slot {
        uintptr_t value;
        uint32_t site;
        uint8_t kind;
        bool resolved;
    };
    struct Entry {
        ResolveSection* handler = nullptr;
        uint32_t domain = UINT32_MAX;
        bool fresh = false;
        uint32_t size = 0;
        std::vector<Slot> slots;

        const Slot* find(uint32_t site) const {
            auto it = std::lower_bound(slots.begin(), slots.end(), site,
                [](const Slot& s, uint32_t key) { return s.site < key; });
            return it != slots.end() && it->site == site ? &*it : nullptr;
        }

        void* wrapped() const {
            return handler ? handler->GetBasePointer(domain) : nullptr;
        }
        void* base() const {
            return handler ? handler->GetResolveBasePointer(domain) : nullptr;
        }
    };

    SectionRecord() = default;
    SectionRecord(const SectionRecord&) = delete;
    SectionRecord& operator=(const SectionRecord&) = delete;
    ~SectionRecord() { clear(); }

    void clear() {
        if (native)
            for (auto& entry : entries)
                if (entry.handler) entry.handler->untrackResolved(entry.domain, *this);
        for (auto& entry : entries) entry.slots.clear();
        for (auto& entry : entries) {
            if (auto* handler = std::exchange(entry.handler, nullptr))
                handler->ReleaseResource(entry.domain);
        }
        entries.clear();
    }

    const Entry* get(uint32_t index) const {
        return index < entries.size() && entries[index].handler ? &entries[index] : nullptr;
    }

    uint32_t size() const { return static_cast<uint32_t>(entries.size()); }

    // Visits the loaded sections of this record, then those of its dependencies.
    template<class Visit>
    void forEach(Visit visit) const {
        auto own = [&](const SectionRecord& record) {
            for (uint32_t i = 0; i < record.size(); ++i)
                if (const auto* entry = record.get(i)) visit(record, i, *entry);
        };
        own(*this);
        for (const auto* record : linked) own(*record);
    }

    // A resolved null is different from a skipped or retired relocation.
    std::optional<uintptr_t> nativeValue(uint32_t section, uint32_t site) const {
        const auto* entry = get(section);
        const auto* slot = entry ? entry->find(site) : nullptr;
        if (!slot || !slot->resolved) return std::nullopt;
        return slot->value;
    }

    // Only pointer relocations can be followed. Domain IDs and ordinary
    // serialized words must never be treated as addresses.
    std::optional<uintptr_t> pointerAt(uint32_t section, uint32_t site) const {
        const auto* entry = get(section);
        const auto* slot = entry ? entry->find(site) : nullptr;
        if (!slot || !slot->resolved || slot->kind == 2) return std::nullopt;
        return slot->value;
    }

    bool nativeStorage() const { return native; }

    // Records of all direct and indirect dependencies. They are borrowed, so
    // the owner of this record must hold references to them until it is cleared.
    void link(std::vector<const SectionRecord*> records) { linked = std::move(records); }

    struct Location {
        const SectionRecord* record;
        uint32_t section, offset, remaining;
        std::optional<uintptr_t> pointerField(uint32_t at) const {
            return record->pointerField(section, offset + at);
        }
    };
    // Find the payload containing an address, here or in a dependency. Memory
    // of unrelated resources is not found, since nothing keeps it alive.
    std::optional<Location> locate(uintptr_t address) const {
        if (auto own = locateOwn(address)) return own;
        for (const auto* record : linked)
            if (auto at = record->locateOwn(address)) return at;
        return std::nullopt;
    }
    std::optional<Location> locateOwn(uintptr_t address) const {
        for (uint32_t i = 0; i < entries.size(); ++i) {
            const auto& entry = entries[i];
            const auto start = reinterpret_cast<uintptr_t>(entry.base());
            if (start && address >= start && address - start < entry.size) {
                const auto offset = static_cast<uint32_t>(address - start);
                return Location{this, i, offset, entry.size - offset};
            }
        }
        return std::nullopt;
    }

    // Like pointerAt, but also reads x86 cache hits. Their slots were patched
    // by an earlier owner and are not recorded here.
    std::optional<uintptr_t> pointerField(uint32_t section, uint32_t site) const {
        const auto* entry = get(section);
        if (!entry || native || entry->fresh) return pointerAt(section, site);
        const auto* bytes = static_cast<const char*>(entry->base());
        if (!bytes || entry->size < 4 || site > entry->size - 4) return std::nullopt;
        return drm::word(bytes + site);
    }

    // A copy of the words as in the file, for data without pointers. On x86 relocated ones are patched.
    bool readWords(uint32_t section, std::vector<uint32_t>& out) const {
        const auto* entry = get(section);
        auto* bytes = entry ? static_cast<const char*>(entry->base()) : nullptr;
        if (!bytes) return false;
        out.resize(entry->size / 4);
        for (uint32_t i = 0; i < out.size(); ++i) out[i] = drm::word(bytes + i * 4);
        return true;
    }

    // Database layout: little-endian count followed by 32-bit IDs. Allow
    // plain IDs and kind-2 handle fixups. Publish only a complete list.
    bool readIds(uint32_t section, std::vector<uint32_t>& out) const {
        const auto* entry = get(section);
        if (!entry || entry->size < 4) return false;
        auto* bytes = static_cast<const char*>(entry->base());
        if (!bytes) return false;
        const auto count = drm::word(bytes);
        if (count > (entry->size - 4) / 4) return false;
        const auto end = 4 + count * 4;
        std::vector<uint32_t> ids(count);
        for (uint32_t i = 0; i < count; ++i)
            ids[i] = drm::word(bytes + 4 + i * 4);
        for (const auto& slot : entry->slots) {
            if (slot.site >= end) break;
            if (!slot.site || slot.site % 4 || slot.kind != 2 || !slot.resolved ||
                slot.value >= UINT32_MAX) return false;
            ids[slot.site / 4 - 1] = static_cast<uint32_t>(slot.value);
        }
        out.swap(ids);
        return true;
    }

    enum class Storage { X86Payload, NativeTable };

    // The plan must have been decoded from this same live data buffer.
    // NativeTable requires handlers that do not consume in-place pointer slots.
    // False means a handler rejected its section. The record is then empty.
    template<Storage storage, class Finish>
    [[nodiscard]] bool load(const drm::Plan& plan, char* data, ResolveSection** handlers,
              uint32_t mask, Finish finish) {
        clear();
        native = storage == Storage::NativeTable;
        entries.resize(plan.sections.size());
        for (uint32_t i = 0; i < entries.size(); ++i) {
            const auto& s = plan.sections[i];
            auto* handler = handlers[s.type];
            if (!handler || (s.languages & mask) != mask) continue;
            bool cached = false;
            const auto domain = handler->StartResource(s.id, (s.attributes >> 1) & 127,
                                                       s.version, s.size, cached);
            if (domain == UINT32_MAX) continue;
            entries[i] = {handler, domain, !cached, s.size, {}};
            if (!cached) {
                handler->HandleResourceData(domain, data + s.payload, s.size, 0);
                finish(i, *handler, domain);
            }
        }

        auto lookup = [&](uint32_t type, uint32_t id, bool pointer, uintptr_t& value) {
            auto* handler = handlers[type];
            if (!handler) return false;
            const auto domain = handler->FindResource(id);
            if (!pointer) value = domain;
            else value = domain == UINT32_MAX ? 0 :
                reinterpret_cast<uintptr_t>(handler->GetBasePointer(domain));
            return true;
        };
        // Size each table once. Growth would leave about a third of it unused.
        std::vector<uint32_t> counts(entries.size());
        for (const auto& f : plan.fixups) ++counts[f.source];
        for (uint32_t i = 0; i < entries.size(); ++i)
            if (entries[i].handler && (native || entries[i].fresh))
                entries[i].slots.reserve(counts[i]);

        uint32_t current = UINT32_MAX;
        char* base = nullptr;
        for (const auto& f : plan.fixups) {
            auto& source = entries[f.source];
            if (!source.handler) continue;
            if constexpr (storage == Storage::X86Payload) {
                static_assert(sizeof(uintptr_t) == 4 || storage != Storage::X86Payload,
                              "Widening serialized pointer slots would corrupt the payload");
                if (!source.fresh) continue; // cached bytes may already contain native state
            }
            if (current != f.source) {
                current = f.source;
                base = static_cast<char*>(source.base());
            }
            if (!base) continue;
            auto address = [&](uint32_t index) {
                return reinterpret_cast<uintptr_t>(index == current ? base : entries[index].base());
            };
            uintptr_t value = 0;
            // Some handlers consume the payload or expose a wrapper rather than
            // a byte buffer. Read relocation operands from the validated file.
            const char* slot = data + plan.sections[f.source].payload + f.site;
            const bool resolved = drm::resolve(f, slot, address, lookup, value);
            if constexpr (storage == Storage::X86Payload)
                if (resolved) drm::storeSlot(base + f.site, static_cast<uint32_t>(value));
            source.slots.push_back({value, f.site, f.kind, resolved});
        }
        for (auto& entry : entries)
            std::sort(entry.slots.begin(), entry.slots.end(),
                      [](const Slot& a, const Slot& b) { return a.site < b.site; });
        // Every table is searchable before any handler follows a reference.
        // Construct all sections even after a rejection, so that releasing
        // them follows the ordinary path.
        bool accepted = true;
        for (uint32_t i = 0; i < entries.size(); ++i)
            if (entries[i].fresh && !entries[i].handler->constructResolved(entries[i].domain, *this, i))
                accepted = false;
        if (!accepted) clear();
        else if (native)
            for (uint32_t i = 0; i < entries.size(); ++i)
                if (entries[i].handler) entries[i].handler->trackResolved(entries[i].domain, *this, i);
        return accepted;
    }

private:
    std::vector<Entry> entries;
    std::vector<const SectionRecord*> linked;
    bool native = false;
};

}
