// Measures heap use and load time of resolved slot tables. Not a correctness test.
#include "cdcResource/GenericSection.h"
#include "cdcResource/SectionRecord.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <new>

static size_t live, peak;
constexpr size_t header = 16;
void* operator new(size_t n) {
    auto* p = static_cast<char*>(std::malloc(n + header));
    if (!p) std::abort();
    *reinterpret_cast<size_t*>(p) = n;
    live += n;
    peak = std::max(peak, live);
    return p + header;
}
void operator delete(void* p) noexcept {
    if (!p) return;
    auto* start = static_cast<char*>(p) - header;
    live -= *reinterpret_cast<size_t*>(start);
    std::free(start);
}
void operator delete(void* p, size_t) noexcept { operator delete(p); }

using namespace cdc;
#if UINTPTR_MAX == UINT32_MAX
constexpr auto storage = SectionRecord::Storage::X86Payload;
#else
constexpr auto storage = SectionRecord::Storage::NativeTable;
#endif

int main() {
    // 256 sections of 64 KiB. One word in four is a pointer.
    constexpr uint32_t sections = 256, bytes = 65536, perSection = 4000;
    GenericSection generic;
    ResolveSection* handlers[16] = {&generic};
    std::vector<char> data(bytes);
    drm::Plan plan{};
    for (uint32_t i = 0; i < sections; ++i) {
        plan.sections.push_back({bytes, i + 1, 1, 0, 0, 0, 0, 0});
        for (uint32_t j = 0; j < perSection; ++j)
            plan.fixups.push_back({i, j * 16, (i + j) % sections, j, 1});
    }
    double times[5];
    size_t retained = 0, extra = 0;
    for (auto& t : times) {
        SectionRecord record;
        const auto before = live;
        peak = live;
        const auto start = std::chrono::steady_clock::now();
        if (!record.load<storage>(plan, data.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}))
            return 1;
        t = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        retained = live - before - size_t(sections) * bytes;
        extra = peak - before - size_t(sections) * bytes;
    }
    std::sort(times, times + 5);
    const size_t slots = size_t(sections) * perSection;
    std::printf("%zu-bit: slot %zu bytes, %zu slots, payload %zu KiB\n", sizeof(void*) * 8,
                sizeof(SectionRecord::Slot), slots, size_t(sections) * bytes / 1024);
    std::printf("retained %.2f bytes/slot, peak %.2f bytes/slot, median load %.2f ms\n",
                double(retained) / slots, double(extra) / slots, times[2]);
}
