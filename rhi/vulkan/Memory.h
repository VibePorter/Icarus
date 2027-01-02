#pragma once
#include <map>
#include <memory>
#include <vector>
#include "VulkanApi.h"

namespace cdc::rhi::vulkan {

struct MemoryBlock;

struct Allocation {
	MemoryBlock *block = nullptr;
	VkDeviceSize offset = 0, size = 0;
	VkDeviceMemory Memory() const;
	char *Mapped() const; // null if the CPU can't see it
};

// Drivers only allow a few thousand allocations, so buffers and images share larger blocks.
class Memory {
public:
	Memory();
	~Memory();
	void Init(VkDevice device, const VkPhysicalDeviceMemoryProperties& properties);
	void Destroy();
	// Buffers and images never share a block, which keeps them apart as far as the driver wants it.
	bool Allocate(const VkMemoryRequirements& requirements, VkMemoryPropertyFlags required,
		VkMemoryPropertyFlags preferred, bool image, Allocation& result);
	void Free(const Allocation& allocation);
	VkDeviceSize Used() const { return m_used; }
private:
	VkDevice m_device = VK_NULL_HANDLE;
	VkPhysicalDeviceMemoryProperties m_properties{};
	std::vector<std::unique_ptr<MemoryBlock>> m_blocks;
	VkDeviceSize m_used = 0;
};

// Finds room in a range of memory. Keeps the free parts, by where they start.
class FreeList {
public:
	explicit FreeList(uint64_t size) : m_size(size) { m_free[0] = size; }
	bool Take(uint64_t size, uint64_t alignment, uint64_t& offset);
	void Give(uint64_t offset, uint64_t size);
	bool Empty() const { return m_free.size() == 1 && m_free.begin()->second == m_size; } // nothing is taken
private:
	uint64_t m_size;
	std::map<uint64_t, uint64_t> m_free;
};

}
