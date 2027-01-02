#include "Memory.h"
#include <algorithm>

namespace cdc::rhi::vulkan {

static constexpr VkDeviceSize kBlockSize = 64 << 20;

struct MemoryBlock {
	VkDeviceMemory memory = VK_NULL_HANDLE;
	uint32_t type = 0;
	bool image = false;
	bool alone = false; // made for a single large thing
	char *mapped = nullptr;
	FreeList room{0};
};

VkDeviceMemory Allocation::Memory() const { return block->memory; }
char *Allocation::Mapped() const { return block->mapped ? block->mapped + offset : nullptr; }

bool FreeList::Take(uint64_t size, uint64_t alignment, uint64_t& offset) {
	for (auto it = m_free.begin(); it != m_free.end(); ++it) {
		const uint64_t start = it->first, end = start + it->second;
		const uint64_t aligned = (start + alignment - 1) / alignment * alignment;
		if (aligned > end || end - aligned < size)
			continue;
		m_free.erase(it);
		if (aligned > start)
			m_free[start] = aligned - start;
		if (aligned + size < end)
			m_free[aligned + size] = end - aligned - size;
		offset = aligned;
		return true;
	}
	return false;
}

void FreeList::Give(uint64_t offset, uint64_t size) {
	auto next = m_free.lower_bound(offset);
	if (next != m_free.end() && offset + size == next->first) {
		size += next->second;
		next = m_free.erase(next);
	}
	if (next != m_free.begin()) {
		auto before = std::prev(next);
		if (before->first + before->second == offset) {
			before->second += size;
			return;
		}
	}
	m_free[offset] = size;
}

Memory::Memory() = default;
Memory::~Memory() = default;

void Memory::Init(VkDevice device, const VkPhysicalDeviceMemoryProperties& properties) {
	m_device = device;
	m_properties = properties;
}

void Memory::Destroy() {
	for (auto& block : m_blocks)
		vkFreeMemory(m_device, block->memory, nullptr);
	m_blocks.clear();
}

bool Memory::Allocate(const VkMemoryRequirements& requirements, VkMemoryPropertyFlags required,
	VkMemoryPropertyFlags preferred, bool image, Allocation& result)
{
	const bool mapped = required & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
	// First the types that have everything that's preferred, then the rest. One may be full.
	for (VkMemoryPropertyFlags wanted : {required | preferred, required})
		for (uint32_t type = 0; type < m_properties.memoryTypeCount; type++) {
			if (!(requirements.memoryTypeBits >> type & 1) || (m_properties.memoryTypes[type].propertyFlags & wanted) != wanted)
				continue;
			const bool alone = requirements.size > kBlockSize / 4;
			if (!alone)
				for (auto& block : m_blocks)
					if (!block->alone && block->type == type && block->image == image && bool(block->mapped) == mapped
						&& block->room.Take(requirements.size, requirements.alignment, result.offset)) {
						result.block = block.get();
						result.size = requirements.size;
						m_used += result.size;
						return true;
					}

			auto block = std::make_unique<MemoryBlock>();
			block->type = type;
			block->image = image;
			block->alone = alone;
			VkMemoryAllocateInfo info{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
			info.allocationSize = alone ? requirements.size : kBlockSize;
			info.memoryTypeIndex = type;
			if (vkAllocateMemory(m_device, &info, nullptr, &block->memory) != VK_SUCCESS)
				continue;
			if (mapped) {
				void *pointer = nullptr;
				if (vkMapMemory(m_device, block->memory, 0, VK_WHOLE_SIZE, 0, &pointer) != VK_SUCCESS) {
					vkFreeMemory(m_device, block->memory, nullptr);
					continue;
				}
				block->mapped = static_cast<char*>(pointer);
			}
			block->room = FreeList(info.allocationSize);
			block->room.Take(requirements.size, requirements.alignment, result.offset);
			result.block = block.get();
			result.size = requirements.size;
			m_used += result.size;
			m_blocks.push_back(std::move(block));
			return true;
		}
	return Check(VK_ERROR_OUT_OF_DEVICE_MEMORY, "allocating memory");
}

void Memory::Free(const Allocation& allocation) {
	MemoryBlock *block = allocation.block;
	if (!block)
		return;
	m_used -= allocation.size;
	block->room.Give(allocation.offset, allocation.size);
	if (!block->room.Empty())
		return;
	// Keeps one empty block of a kind, so that going back and forth doesn't allocate each time
	const bool another = std::any_of(m_blocks.begin(), m_blocks.end(), [&](auto& other) {
		return other.get() != block && !other->alone && other->type == block->type && other->image == block->image
			&& bool(other->mapped) == bool(block->mapped) && other->room.Empty();
	});
	if (!block->alone && !another)
		return;
	vkFreeMemory(m_device, block->memory, nullptr);
	m_blocks.erase(std::find_if(m_blocks.begin(), m_blocks.end(), [&](auto& other) { return other.get() == block; }));
}

}
