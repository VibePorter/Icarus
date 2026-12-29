#pragma once
#include "builder.h"
#include "cdcResource/GenericSection.h"
#include "cdcResource/RenderResourceSection.h"
#include "cdcResource/SectionRecord.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

using namespace cdc;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); std::abort(); } } while (0)

#ifdef ICARUS_NATIVE_RESOURCES
constexpr auto storage = SectionRecord::Storage::NativeTable;
constexpr bool native = true;
#else
constexpr auto storage = SectionRecord::Storage::X86Payload;
constexpr bool native = false;
#endif

static int live; // stand-ins count themselves here
static bool expectValid;

// Loads a DRM whose section 0 is the render resource, then checks caching,
// shared ownership and release. `check` gets the resource and the THING block.
template<class Resource, class Check>
static void runResource(const std::vector<Part>& parts, bool valid, uint32_t type, uint32_t thingId, Check check) {
    GenericSection generic;
    RenderResourceSection resources;
    ResolveSection* handlers[16]{};
    handlers[0] = &generic;
    handlers[12] = &resources;
    auto bytes = build(parts);
    drm::Plan plan;
    CHECK(drm::decode(bytes.data(), bytes.size(), plan));
    expectValid = valid;
    auto load = [&](SectionRecord& record) {
        auto copy = bytes;
        return record.load<storage>(plan, copy.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {});
    };
    {
        SectionRecord first, second;
        CHECK(load(first) == valid);
        if (valid) {
            auto* resource = static_cast<Resource*>(static_cast<RenderResource*>(resources.GetBasePointer(0)));
            CHECK(live == 1 && first.get(0)->wrapped() == static_cast<RenderResource*>(resource));
            const auto* thing = static_cast<char*>(generic.GetBasePointer(generic.FindResource(thingId)));
            check(*resource, thing);
            // A cache hit must neither convert nor relocate again.
            CHECK(load(second) && live == 1 && !second.get(0)->fresh);
            first.clear();
            CHECK(live == 1 && resources.GetBasePointer(0) == static_cast<RenderResource*>(resource));
            // A conflicting size still shares the cached block and owns a reference.
            bool cached = false;
            CHECK(resources.StartResource(0, type, 0, 4, cached) == 0 && cached);
            second.clear();
            CHECK(live == 1);
            // Data outside the block is ignored.
            const char before = resource->bytes[0];
            char junk[4] = {char(~before)};
            resources.HandleResourceData(0, junk, 4, UINT32_MAX - 1);
            resources.HandleResourceData(1, junk, 4, 0);
            CHECK(resource->bytes[0] == before && resources.FindResource(1) == UINT32_MAX);
            resources.ReleaseResource(0);
        }
    }
    CHECK(live == 0 && !resources.GetBasePointer(0) && !resources.GetResolveBasePointer(0));
    resources.ReleaseResource(0); // unknown handles are ignored
    CHECK(resources.FindResource(0) == UINT32_MAX);
}
