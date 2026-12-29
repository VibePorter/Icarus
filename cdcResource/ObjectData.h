#pragma once
#include "SectionRecord.h"

namespace cdc {

// Serialized offsets. These never change with the native pointer width.
namespace objectfile {
constexpr uint32_t objectBytes = 0x8C, baseBytes = 0x130, animBytes = 12,
                   modelBytes = 0x74, segmentBytes = 0x40;
// Object
constexpr uint32_t dtp = 0x00;
// ObjectBaseData
constexpr uint32_t numAnims = 0x38, animations = 0x3C, tuneData = 0xBC,
                   numModels = 0xFC, models = 0x100;
}

// Checked view of the DTP block referenced by an object section. Addresses are
// borrowed from the record's handlers.
struct ObjectData {
    enum class Status {
        Ready,
        Null,     // the reference resolved to null (kind 4 with an absent ID)
        Missing,  // no relocation, or its target was filtered or rejected
        External, // native only: the block is in neither this record nor a dependency
        Invalid   // a block or array exceeds its section, or a count overflows
    };
    Status status = Status::Missing;
    uintptr_t base = 0, animations = 0, tuneData = 0, models = 0;
    uint16_t numAnims = 0, numModels = 0;
};

namespace objectfile {

// Find a serialized array. A null address is an empty array.
inline ObjectData::Status findArray(const SectionRecord& record, uintptr_t address, uint32_t count,
                                    uint32_t stride, std::optional<SectionRecord::Location>& at) {
    at.reset();
    if (!address || !count) return ObjectData::Status::Ready;
    const auto found = record.locate(address);
    if (!found) return ObjectData::Status::External;
    if (count > found->remaining / stride) return ObjectData::Status::Invalid;
    at = found;
    return ObjectData::Status::Ready;
}

// Copy a serialized pointer array of `count` four-byte slots into native
// values. The array must lie in this record or a dependency. Unresolved elements
// become null.
inline ObjectData::Status readPointers(const SectionRecord& record, uintptr_t address,
                                       uint32_t count, std::vector<uintptr_t>& out) {
    std::optional<SectionRecord::Location> at;
    const auto status = findArray(record, address, count, 4, at);
    if (status != ObjectData::Status::Ready) return status;
    std::vector<uintptr_t> values(at ? count : 0);
    for (uint32_t i = 0; i < values.size(); ++i)
        values[i] = at->pointerField(i * 4).value_or(0);
    out.swap(values);
    return status;
}

}

inline ObjectData readObjectData(const SectionRecord& record, uint32_t section) {
    using Status = ObjectData::Status;
    using namespace objectfile;
    ObjectData out;
    const auto reference = record.pointerAt(section, dtp);
    if (!reference) return out;
    if (!*reference) return out.status = Status::Null, out;

    const auto at = record.locate(*reference);
    if (at ? at->remaining < baseBytes : record.nativeStorage()) {
        out.status = at ? Status::Invalid : Status::External;
        return out;
    }
    const auto* bytes = reinterpret_cast<const char*>(*reference);
    // An x86 block owned by an unrelated record was already patched in place. Its
    // size is unknown here, which matches the reference behavior.
    auto pointer = [&](uint32_t site) -> uintptr_t {
        return at ? at->pointerField(site).value_or(0)
                  : drm::word(bytes + site);
    };
    const auto anims = drm::word(bytes + objectfile::numAnims);
    const auto modelCount = static_cast<uint16_t>(drm::word(bytes + objectfile::numModels));
    const auto animations = pointer(objectfile::animations);
    const auto models = pointer(objectfile::models);
    auto fits = [&](uintptr_t address, uint32_t count, uint32_t stride) {
        const auto target = address ? record.locate(address) : std::nullopt;
        return !target || count <= target->remaining / stride;
    };
    if (anims > UINT16_MAX || !fits(animations, anims, animBytes) ||
        !fits(models, modelCount, 4)) {
        out.status = Status::Invalid;
        return out;
    }
    out.status = Status::Ready;
    out.base = *reference;
    out.numAnims = static_cast<uint16_t>(anims);
    out.numModels = modelCount;
    out.animations = animations;
    out.models = models;
    out.tuneData = pointer(objectfile::tuneData);
    return out;
}

}
