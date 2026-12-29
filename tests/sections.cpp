#include "cdcResource/SectionRecord.h"
#include "cdcResource/GenericSection.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#if UINTPTR_MAX == UINT32_MAX
#include "cdcResource/DRMIndex.h"
#endif

using namespace cdc;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); std::abort(); } } while (0)

// Domain zero is valid. Alternate storage on reload to expose stale addresses.
struct Handler final : ResolveSection {
    std::array<char, 24> buffers[2]{};
    unsigned refs = 0, loads = 0, ends = 0, constructs = 0, releases = 0;
    bool reject = false;
    char* bytes() { return buffers[loads % 2].data(); }

    uint32_t StartResource(uint32_t, uint32_t, uint32_t size, bool& cached) override {
        if (reject) return UINT32_MAX;
        CHECK(size <= 24);
        cached = refs++ != 0;
        if (!cached) ++loads;
        return 0;
    }
    void ReleaseResource(uint32_t domain) override {
        CHECK(domain == 0 && refs);
        ++releases;
        if (!--refs) std::memset(bytes(), 0xdd, 24);
    }
    void HandleResourceData(uint32_t domain, void* src, uint32_t size, uint32_t offset) override {
        CHECK(refs == 1 && domain == 0 && offset == 0);
        std::memcpy(bytes(), src, size);
    }
    void HandleResourceEnd(uint32_t, void*) override { ++ends; }
    void construct(uint32_t, void*) override { CHECK(ends == constructs + 1); ++constructs; }
    void* GetBasePointer(uint32_t domain) override {
        CHECK(refs && domain == 0);
        return bytes();
    }
    uint32_t FindResource(uint32_t id) override { return id == 42 && refs ? 0 : UINT32_MAX; }
};

template<SectionRecord::Storage storage>
void exercise() {
    Handler source, target, filtered, rejected;
    ResolveSection* handlers[16]{};
    handlers[0] = &source;
    handlers[2] = &target;
    handlers[5] = &filtered;
    handlers[7] = &rejected;
    rejected.reject = true;
    drm::Plan plan{};
    plan.sections = {
        {24, 1, 1, 0, 0, 0, 0, 0}, {4, 42, 1, 0, 2, 0, 0, 24},
        {4, 3, 2, 0, 5, 0, 0, 28}, {4, 4, 1, 0, 6, 0, 0, 32},
        {4, 5, 1, 0, 7, 0, 0, 36}
    };
    plan.fixups = {
        {0,0,0,20,0}, {0,4,1,1,1}, {0,8,2,0,2}, {0,12,2,0,4},
        {0,16,2,0,4}, {0,20,2,0,1}, {2,0,0,0,1}, {3,0,0,0,1}
    };
    std::array<char,40> input{};
    drm::storeSlot(input.data()+8, 42);
    drm::storeSlot(input.data()+12, 42);
    drm::storeSlot(input.data()+16, 99);
    drm::storeSlot(input.data()+20, 123);
    auto load = [&](SectionRecord& record) {
        CHECK(record.load<storage>(plan, input.data(), handlers, 1,
            [](uint32_t, ResolveSection& h, uint32_t id) { h.HandleResourceEnd(id, nullptr); }));
        CHECK(record.get(0) && record.get(0)->wrapped() == source.bytes());
        CHECK(!record.get(2) && !record.get(3) && !record.get(4) && !record.get(UINT32_MAX));
        const uintptr_t expected[] = {uintptr_t(source.bytes()+20), uintptr_t(target.bytes()+1),
                                      0, uintptr_t(target.bytes()), 0};
        for (uint32_t i = 0; i < 5; ++i) {
            if constexpr (storage == SectionRecord::Storage::NativeTable)
                CHECK(record.nativeValue(0, i*4) == expected[i]);
            else
                CHECK(drm::word(source.bytes()+i*4) == expected[i]);
        }
        CHECK(drm::word(source.bytes()+20) == 123 && !record.nativeValue(0,20));
        if constexpr (storage == SectionRecord::Storage::NativeTable)
            CHECK(!std::memcmp(source.bytes(), input.data(), 24));
    };
    SectionRecord first;
    load(first);
    auto* original = target.bytes();
    {
        SectionRecord other;
        load(other);
        CHECK(!other.get(0)->fresh && source.constructs == 1 && target.refs == 2);
        first.clear();
        first.clear();
        CHECK(!first.get(0) && !first.nativeValue(0,0));
        CHECK(source.refs == 1 && target.refs == 1 && other.get(1)->base() == original);
        if constexpr (storage == SectionRecord::Storage::NativeTable)
            CHECK(other.nativeValue(0,4) == uintptr_t(original+1));
    }
    CHECK(!source.refs && !target.refs && target.releases == 2);
    load(first);
    CHECK(target.bytes() != original && source.constructs == 2 && target.ends == 2);
    first.clear();
    CHECK(source.releases == 3 && target.releases == 3);
    CHECK(!filtered.loads && !rejected.loads && !filtered.releases && !rejected.releases);
}

int main() {
    GenericSection generic;
    bool cached = true;
    const auto first = generic.StartResource(42, 0, 4, cached);
    CHECK(!cached && first != UINT32_MAX);
    char bytes[] = "DATA";
    generic.HandleResourceData(first, bytes, 4, 0);
    generic.HandleResourceData(first, bytes, 4, UINT32_MAX);
    CHECK(!std::memcmp(generic.GetBasePointer(first), bytes, 4));
    const auto second = generic.StartResource(42, 0, 4, cached);
    CHECK(second != first && generic.FindResource(42) == second);
    generic.ReleaseResource(second);
    CHECK(!generic.GetBasePointer(second) && generic.FindResource(42) == first);
    generic.ReleaseResource(first);
    CHECK(generic.FindResource(42) == UINT32_MAX);
    const auto third = generic.StartResource(42, 0, 4, cached);
    generic.ReleaseResource(first);
    CHECK(generic.GetBasePointer(third) && !generic.GetBasePointer(first));
    generic.ReleaseResource(third);

    exercise<SectionRecord::Storage::NativeTable>();
#if UINTPTR_MAX == UINT32_MAX
    exercise<SectionRecord::Storage::X86Payload>();
    char data[8]{};
    for (auto name : {"first", "second"}) {
        drmIndex.sectionHeaders[name].resize(1);
        drmIndex.track(data, {std::make_shared<std::string>(name), 0, sizeof data});
    }
    DRMSectionHeader* header = nullptr;
    ptrdiff_t offset = 0;
    drmIndex.retire("second");
    CHECK(drmIndex.payload("first",0) == data && !drmIndex.payload("second",0));
    CHECK(locate(data+3, header, offset) && offset == 3);
    CHECK(header == &drmIndex.sectionHeaders["first"][0]);
    CHECK(!locate(data+sizeof data, header, offset));
    drmIndex.track(data, {std::make_shared<std::string>("first"), 0, UINT32_MAX});
    CHECK(locate(data, header, offset));
    CHECK(locate(data+1, header, offset));
    CHECK(!locate(data+sizeof data, header, offset));
    drmIndex.retire("first");
    CHECK(!locate(data, header, offset) && drmIndex.loadedSections.empty());
#endif
    std::printf("%zu-bit section ownership passed\n", sizeof(void*)*8);
}
