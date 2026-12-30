#include "cdcRender/RangeAllocator.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <set>
#include <vector>

using namespace cdc;
using Block = RangeAllocator::Block;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); std::abort(); } } while (0)

constexpr uint32_t PAGE = 4096, MIN_BLOCK = 64;
struct Range { Block* block; uint32_t start, size, alignment; };

// The block list covers the whole size, the free list holds exactly the free blocks, and allocations keep their place.
static void check(const RangeAllocator& ranges, const std::vector<Range>& live) {
    std::set<const Block*> free, blocks;
    CHECK(ranges.m_first->m_start == ranges.m_start && !ranges.m_first->m_prev);
    for (auto* b = ranges.m_first; b; b = b->m_next) {
        blocks.insert(b);
        if (b->m_prevFree) free.insert(b);
        if (b->m_next) {
            CHECK(b->m_next->m_prev == b && b->m_start <= b->m_next->m_start);
            if (b->m_prevFree && b->m_start != b->m_next->m_start)
                CHECK(b->m_start / PAGE == (b->m_next->m_start - 1) / PAGE);
        } else
            CHECK(b == ranges.m_last && b->m_start == ranges.m_start + ranges.m_size);
    }
    size_t listed = 0;
    const Block* prev = nullptr;
    for (auto* b = ranges.m_firstFree; b; prev = b, b = b->m_nextFree) {
        CHECK(free.count(b) && b->m_prevFree == (prev ? prev : b));
        CHECK(++listed <= free.size());
    }
    CHECK(listed == free.size());

    std::vector<Range> sorted = live;
    std::sort(sorted.begin(), sorted.end(), [](const Range& a, const Range& b) { return a.start < b.start; });
    uint32_t end = 0;
    for (auto& r : sorted) {
        CHECK(blocks.count(r.block) && !r.block->m_prevFree);
        CHECK(r.block->m_start + r.block->m_padding == r.start && r.start >= end);
        CHECK(r.start % PAGE % r.alignment == 0 && r.start / PAGE == (r.start + r.size - 1) / PAGE);
        end = r.start + r.size;
        CHECK(end <= r.block->m_next->m_start);
    }
}

static void alloc(RangeAllocator& ranges, std::vector<Range>& live, uint32_t size, uint32_t alignment) {
    auto* b = ranges.Alloc(size, alignment);
    CHECK(b);
    live.push_back({b, b->m_start + b->m_padding, size, alignment});
}

// Crossing into a new page must keep the blocks that are already on the free list.
static void pageCrossing() {
    RangeAllocator ranges(0, 0, 0x7fffffff, PAGE, MIN_BLOCK, nullptr);
    std::vector<Range> live;
    for (int i = 0; i < 3; i++) alloc(ranges, live, 1000, 4);
    ranges.Free(live[0].block);
    live.erase(live.begin());
    alloc(ranges, live, 3000, 4);
    check(ranges, live);
    CHECK(live.back().start == PAGE);
    alloc(ranges, live, 1000, 4);
    alloc(ranges, live, 1000, 4);
    check(ranges, live);
    CHECK(ranges.m_size == PAGE + 3000);
}

static void randomized(uint32_t seed, uint32_t mode) {
    std::mt19937 random(seed);
    RangeAllocator ranges(0, 0, 0x7fffffff, PAGE, MIN_BLOCK, nullptr);
    ranges.mode = mode;
    std::vector<Range> live;
    uint32_t loaded = 0;
    for (int cycle = 0; cycle < 6; cycle++) {
        for (int i = 0; i < 120; i++) {
            if (live.empty() || random() % 3) {
                const uint32_t stride = 2 + 2 * (random() % 32);
                alloc(ranges, live, stride * (1 + random() % (PAGE / (random() % 4 ? 8 : 1) / stride)), stride);
            } else {
                const size_t at = random() % live.size();
                ranges.Free(live[at].block);
                live.erase(live.begin() + at);
            }
            check(ranges, live);
        }
        std::shuffle(live.begin(), live.end(), random);
        while (!live.empty()) {
            ranges.Free(live.back().block);
            live.pop_back();
            check(ranges, live);
        }
        // Everything is available again, one page at a time.
        const uint32_t pages = ranges.m_size / PAGE;
        for (uint32_t i = 0; i < pages; i++) alloc(ranges, live, PAGE, 1);
        check(ranges, live);
        CHECK(ranges.m_size / PAGE == pages);
        for (auto& r : live) ranges.Free(r.block);
        live.clear();
        check(ranges, live);
        loaded = std::max(loaded, pages);
    }
    CHECK(loaded > 1);
}

int main() {
    pageCrossing();
    for (uint32_t seed = 0; seed < 100; seed++)
        for (uint32_t mode = 0; mode < 2; mode++) randomized(seed, mode);
    std::printf("%zu-bit range allocator passed\n", sizeof(void*) * 8);
}
