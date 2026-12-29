#include "../cdcFile/ArchiveCrc.h"
#include <stdio.h>
#include <string.h>
#include <windows.h>
#ifdef ICARUS_TRACY
#include <tracy/Tracy.hpp>
#endif

using namespace icarus;
static char bytes[4097];
using Hash = uint32_t (*)(const char*, size_t);
static void measure(const char* label, Hash fn) {
#ifdef ICARUS_TRACY
    ZoneScoped;
    ZoneText(label, strlen(label));
#endif
    LARGE_INTEGER start, end, freq;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&start);
    uint32_t total = 0;
    for (unsigned i = 0; i < 500000; ++i)
        total += fn(bytes + (i & 1023), 64);
    QueryPerformanceCounter(&end);
    printf("%s %.2f ns/hash %08x\n", label,
           (end.QuadPart-start.QuadPart)*1e9/freq.QuadPart/500000, total);
}

int main() {
    unsigned char fixture[72] = {0x00,0x10};
    fixture[68] = 3;
    ArchiveHeader header;
    memcpy(&header, fixture, sizeof(header));
    if (header.chunkSize != 4096 || header.fileCount != 3) return 1;
    uint32_t seed = 42;
    for (auto& byte : bytes) {
        seed = seed * 1664525u + 1013904223u;
        byte = char(seed >> 24);
    }
    if (referenceCrc("123456789", 9) != 0xfc891918u) return 2;
#ifdef ICARUS_RUST
    if (icarus_crc(nullptr, 1) || icarus_crc(bytes, SIZE_MAX)) return 3;
#endif
    for (size_t n = 0; n <= 4096; ++n) {
        const auto expected = referenceCrc(bytes+1,n);
        if (expected != tableCrc(bytes+1,n)) return 5;
#ifdef ICARUS_RUST
        if (expected != icarus_crc(bytes+1,n)) return 4;
#endif
    }
    printf("%zu-bit fixture passed\n", 8*sizeof(void*));
    for (int i = 0; i < 5; ++i) {
        measure("C++ bit", referenceCrc);
        measure("C++ table", tableCrc);
#ifdef ICARUS_RUST
        measure("Rust", icarus_crc);
#endif
    }
}
