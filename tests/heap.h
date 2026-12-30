#pragma once
#include <cstdlib>
#include <new>

// Counts the blocks a test has allocated, to compare before and after. Include it in one file only.
static size_t heapBlocks;

void* operator new(size_t size) {
    if (void* block = std::malloc(size ? size : 1)) { ++heapBlocks; return block; }
    throw std::bad_alloc();
}
void* operator new[](size_t size) { return operator new(size); }
void operator delete(void* block) noexcept { if (block) { --heapBlocks; std::free(block); } }
void operator delete[](void* block) noexcept { operator delete(block); }
void operator delete(void* block, size_t) noexcept { operator delete(block); }
void operator delete[](void* block, size_t) noexcept { operator delete(block); }
