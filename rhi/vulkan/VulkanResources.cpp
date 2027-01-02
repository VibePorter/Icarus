#include "VulkanDevice.h"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace cdc::rhi::vulkan {

VkFormat FormatOf(Format format) {
	switch (format) {
	case Format::RGBA32Float: return VK_FORMAT_R32G32B32A32_SFLOAT;
	case Format::RGBA32Uint: return VK_FORMAT_R32G32B32A32_UINT;
	case Format::RGB32Float: return VK_FORMAT_R32G32B32_SFLOAT;
	case Format::RGBA16Float: return VK_FORMAT_R16G16B16A16_SFLOAT;
	case Format::RGBA16Unorm: return VK_FORMAT_R16G16B16A16_UNORM;
	case Format::RGBA16Uint: return VK_FORMAT_R16G16B16A16_UINT;
	case Format::RGBA16Snorm: return VK_FORMAT_R16G16B16A16_SNORM;
	case Format::RGBA16Sint: return VK_FORMAT_R16G16B16A16_SINT;
	case Format::RG32Float: return VK_FORMAT_R32G32_SFLOAT;
	case Format::RGB10A2Unorm: return VK_FORMAT_A2B10G10R10_UNORM_PACK32;
	case Format::RGB10A2Uint: return VK_FORMAT_A2B10G10R10_UINT_PACK32;
	case Format::RG11B10Float: return VK_FORMAT_B10G11R11_UFLOAT_PACK32;
	case Format::RGBA8Unorm: return VK_FORMAT_R8G8B8A8_UNORM;
	case Format::RGBA8UnormSrgb: return VK_FORMAT_R8G8B8A8_SRGB;
	case Format::RGBA8Uint: return VK_FORMAT_R8G8B8A8_UINT;
	case Format::RGBA8Snorm: return VK_FORMAT_R8G8B8A8_SNORM;
	case Format::RG16Float: return VK_FORMAT_R16G16_SFLOAT;
	case Format::RG16Unorm: return VK_FORMAT_R16G16_UNORM;
	case Format::RG16Uint: return VK_FORMAT_R16G16_UINT;
	case Format::RG16Snorm: return VK_FORMAT_R16G16_SNORM;
	case Format::RG16Sint: return VK_FORMAT_R16G16_SINT;
	case Format::D32Float: return VK_FORMAT_D32_SFLOAT;
	case Format::R32Float: return VK_FORMAT_R32_SFLOAT;
	case Format::R32Uint: return VK_FORMAT_R32_UINT;
	case Format::D24S8Typeless: case Format::D24S8: return VK_FORMAT_D24_UNORM_S8_UINT;
	case Format::RG8Unorm: return VK_FORMAT_R8G8_UNORM;
	case Format::RG8Uint: return VK_FORMAT_R8G8_UINT;
	case Format::D16Typeless: case Format::D16: return VK_FORMAT_D16_UNORM;
	case Format::R16Float: return VK_FORMAT_R16_SFLOAT;
	case Format::R16Unorm: return VK_FORMAT_R16_UNORM;
	case Format::R16Uint: return VK_FORMAT_R16_UINT;
	case Format::R8Unorm: case Format::A8Unorm: return VK_FORMAT_R8_UNORM; // the view moves alpha to its place
	case Format::R8Uint: return VK_FORMAT_R8_UINT;
	case Format::BC1Unorm: return VK_FORMAT_BC1_RGBA_UNORM_BLOCK;
	case Format::BC1UnormSrgb: return VK_FORMAT_BC1_RGBA_SRGB_BLOCK;
	case Format::BC2Unorm: return VK_FORMAT_BC2_UNORM_BLOCK;
	case Format::BC2UnormSrgb: return VK_FORMAT_BC2_SRGB_BLOCK;
	case Format::BC3Unorm: return VK_FORMAT_BC3_UNORM_BLOCK;
	case Format::BC3UnormSrgb: return VK_FORMAT_BC3_SRGB_BLOCK;
	case Format::BC4Unorm: return VK_FORMAT_BC4_UNORM_BLOCK;
	case Format::BC5Unorm: return VK_FORMAT_BC5_UNORM_BLOCK;
	// Vulkan names these from the highest bit on
	case Format::B5G6R5Unorm: return VK_FORMAT_R5G6B5_UNORM_PACK16;
	case Format::B5G5R5A1Unorm: return VK_FORMAT_A1R5G5B5_UNORM_PACK16;
	case Format::BGRA8Unorm: return VK_FORMAT_B8G8R8A8_UNORM;
	case Format::BGRA8UnormSrgb: return VK_FORMAT_B8G8R8A8_SRGB;
	default: return VK_FORMAT_UNDEFINED;
	}
}

VulkanBuffer::~VulkanBuffer() {
	if (buffer)
		m_device.Later([&device = m_device, buffer = buffer, memory = memory] { device.FreeBuffer(buffer, memory); });
}

VulkanTexture::~VulkanTexture() {
	m_device.Later([&device = m_device, image = image, memory = memory, a = sampledView, b = targetView, c = storageView] {
		for (VkImageView view : {a, b, c})
			vkDestroyImageView(device.Handle(), view, nullptr);
		device.FreeImage(image, memory);
	});
}

VulkanShader::~VulkanShader() {
	m_device.Forget(*this);
	m_device.Later([handle = m_device.Handle(), module = module, setLayout = setLayout, pipeline = pipeline, pipelineLayout = pipelineLayout] {
		vkDestroyPipeline(handle, pipeline, nullptr);
		vkDestroyPipelineLayout(handle, pipelineLayout, nullptr);
		vkDestroyShaderModule(handle, module, nullptr);
		vkDestroyDescriptorSetLayout(handle, setLayout, nullptr);
	});
}

void VulkanDevice::FreeBuffer(VkBuffer buffer, const Allocation& memory) {
	vkDestroyBuffer(m_device, buffer, nullptr);
	m_memory.Free(memory);
}

void VulkanDevice::FreeImage(VkImage image, const Allocation& memory) {
	vkDestroyImage(m_device, image, nullptr);
	m_memory.Free(memory);
}

bool VulkanDevice::MakeBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags required,
	VkMemoryPropertyFlags preferred, VkBuffer& buffer, Allocation& memory)
{
	VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
	info.size = size;
	info.usage = usage;
	if (!Check(vkCreateBuffer(m_device, &info, nullptr, &buffer), "vkCreateBuffer"))
		return false;
	VkMemoryRequirements requirements;
	vkGetBufferMemoryRequirements(m_device, buffer, &requirements);
	if (m_memory.Allocate(requirements, required, preferred, false, memory)
		&& Check(vkBindBufferMemory(m_device, buffer, memory.Memory(), memory.offset), "vkBindBufferMemory"))
		return true;
	FreeBuffer(buffer, memory);
	buffer = VK_NULL_HANDLE;
	memory = {};
	return false;
}

Buffer *VulkanDevice::CreateBuffer(BufferUse use, uint32_t size, const void *data, bool dynamic) {
	if (!size)
		return nullptr;
	auto result = Ref<VulkanBuffer>::Own(new VulkanBuffer(*this, use, size));
	result->dynamic = dynamic;
	if (dynamic) {
		result->bytes.resize(size);
		if (data)
			std::memcpy(result->bytes.data(), data, size);
	} else {
		const VkBufferUsageFlags usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT |
			(use == BufferUse::Vertex ? VK_BUFFER_USAGE_VERTEX_BUFFER_BIT :
			use == BufferUse::Index ? VK_BUFFER_USAGE_INDEX_BUFFER_BIT : VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
		if (!MakeBuffer(size, usage, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0, result->buffer, result->memory))
			return nullptr;
		if (data)
			UpdateBuffer(result.Get(), 0, size, data);
	}
	result->AddRef();
	return result.Get();
}

void *VulkanDevice::Map(Buffer *buffer) {
	auto& b = static_cast<VulkanBuffer&>(*buffer);
	if (!b.dynamic)
		return nullptr;
	b.next.resize(b.Size());
	return b.next.data();
}

void VulkanDevice::Unmap(Buffer *buffer) {
	auto& b = static_cast<VulkanBuffer&>(*buffer);
	if (!b.dynamic || b.next.size() != b.bytes.size() || std::memcmp(b.next.data(), b.bytes.data(), b.bytes.size()) == 0)
		return; // the engine fills many without a change
	b.bytes.swap(b.next);
	b.sliceOf = 0;
	if (b.Use() == BufferUse::Constant) {
		for (auto& stage : m_stages)
			for (auto& bound : stage.constants)
				if (bound.Get() == &b)
					stage.dirty = true;
	} else
		m_verticesDirty = m_indicesDirty = true;
}

Slice& VulkanDevice::SliceOf(VulkanBuffer& buffer) {
	if (!buffer.dynamic) {
		buffer.slice = {buffer.buffer, 0, nullptr};
		buffer.usedBy = m_serial;
	} else if (buffer.sliceOf != m_serial) {
		buffer.slice = Reserve(buffer.Size(), buffer.Use() == BufferUse::Constant ? 256 : 16);
		if (buffer.slice.mapped)
			std::memcpy(buffer.slice.mapped, buffer.bytes.data(), buffer.bytes.size());
		buffer.sliceOf = m_serial;
	}
	return buffer.slice;
}

static void memoryBarrier(VkCommandBuffer commands, VkPipelineStageFlags2 from, VkAccessFlags2 written, VkPipelineStageFlags2 to, VkAccessFlags2 access) {
	VkMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
	barrier.srcStageMask = from;
	barrier.srcAccessMask = written;
	barrier.dstStageMask = to;
	barrier.dstAccessMask = access;
	VkDependencyInfo info{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
	info.memoryBarrierCount = 1;
	info.pMemoryBarriers = &barrier;
	vkCmdPipelineBarrier2(commands, &info);
}

void VulkanDevice::UpdateBuffer(Buffer *buffer, uint32_t offset, uint32_t size, const void *data) {
	auto& b = static_cast<VulkanBuffer&>(*buffer);
	if (!size || b.dynamic || offset > b.Size() || size > b.Size() - offset)
		return;
	Slice from = Reserve(size, 16);
	if (!from.mapped)
		return;
	std::memcpy(from.mapped, data, size);
	// Draws that were recorded already have to see what was there before
	const bool late = b.usedBy == m_serial;
	if (late)
		EndRendering();
	VkCommandBuffer commands = late ? Current().commands : Current().uploads;
	memoryBarrier(commands, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_WRITE_BIT, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
	VkBufferCopy region{from.offset, offset, size};
	vkCmdCopyBuffer(commands, from.buffer, b.buffer, 1, &region);
	memoryBarrier(commands, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
		VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT);
	AfterUpload();
}

VkImageView VulkanDevice::CreateView(VulkanTexture& texture, VkImageUsageFlags usage) {
	const TextureDesc& desc = texture.Desc();
	const bool whole = usage == VK_IMAGE_USAGE_SAMPLED_BIT; // else one level to write to
	VkImageViewUsageCreateInfo usageInfo{VK_STRUCTURE_TYPE_IMAGE_VIEW_USAGE_CREATE_INFO};
	usageInfo.usage = usage;
	VkImageViewCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
	info.pNext = &usageInfo;
	info.image = texture.image;
	info.format = texture.format;
	info.viewType = desc.depth > 1 ? VK_IMAGE_VIEW_TYPE_3D :
		whole && desc.layers == 6 ? VK_IMAGE_VIEW_TYPE_CUBE : VK_IMAGE_VIEW_TYPE_2D;
	if (desc.format == Format::A8Unorm && whole)
		info.components = {VK_COMPONENT_SWIZZLE_ZERO, VK_COMPONENT_SWIZZLE_ZERO, VK_COMPONENT_SWIZZLE_ZERO, VK_COMPONENT_SWIZZLE_R};
	// Shaders read the depth, never the stencil
	info.subresourceRange.aspectMask = whole && IsDepth(desc.format) ? VkImageAspectFlags(VK_IMAGE_ASPECT_DEPTH_BIT) : texture.aspect;
	info.subresourceRange.levelCount = whole ? desc.mips : 1;
	info.subresourceRange.layerCount = whole ? desc.layers : 1;
	VkImageView view = VK_NULL_HANDLE;
	Check(vkCreateImageView(m_device, &info, nullptr, &view), "vkCreateImageView");
	return view;
}

Texture *VulkanDevice::CreateTexture(const TextureDesc& desc, const TextureData *data) {
	const bool depth = IsDepth(desc.format);
	VkFormat format = FormatOf(desc.format);
	if (format == VK_FORMAT_D24_UNORM_S8_UINT)
		format = m_depthStencilFormat;
	if (format == VK_FORMAT_UNDEFINED || !desc.width || !desc.height || !desc.mips || (depth && data)) {
		std::fprintf(stderr, "Vulkan: can't create a %ux%u image with format %u\n", desc.width, desc.height, uint32_t(desc.format));
		return nullptr;
	}
	VkFormatProperties supported;
	vkGetPhysicalDeviceFormatProperties(m_physical, format, &supported);

	auto result = Ref<VulkanTexture>::Own(new VulkanTexture(*this, desc));
	result->format = format;
	result->blendable = supported.optimalTilingFeatures & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT;
	if (depth)
		result->aspect = VK_IMAGE_ASPECT_DEPTH_BIT |
			(format == VK_FORMAT_D24_UNORM_S8_UINT || format == VK_FORMAT_D32_SFLOAT_S8_UINT ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
	const bool storage = desc.storage && (supported.optimalTilingFeatures & VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT);

	VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
	info.flags = desc.layers == 6 ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0;
	info.imageType = desc.depth > 1 ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
	info.format = format;
	info.extent = {desc.width, desc.height, std::max(desc.depth, 1u)};
	info.mipLevels = desc.mips;
	info.arrayLayers = desc.layers;
	info.samples = VkSampleCountFlagBits(std::max(desc.samples, 1u));
	info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT
		| (!desc.target ? 0 : depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)
		| (storage ? VK_IMAGE_USAGE_STORAGE_BIT : 0);
	if (!Check(vkCreateImage(m_device, &info, nullptr, &result->image), "vkCreateImage"))
		return nullptr;
	VkMemoryRequirements requirements;
	vkGetImageMemoryRequirements(m_device, result->image, &requirements);
	if (!m_memory.Allocate(requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0, true, result->memory)
		|| !Check(vkBindImageMemory(m_device, result->image, result->memory.Memory(), result->memory.offset), "vkBindImageMemory"))
		return nullptr;

	result->sampledView = CreateView(*result.Get(), VK_IMAGE_USAGE_SAMPLED_BIT);
	if (desc.target)
		result->targetView = CreateView(*result.Get(), depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
	if (storage)
		result->storageView = CreateView(*result.Get(), VK_IMAGE_USAGE_STORAGE_BIT);
	if (!result->sampledView || (desc.target && !result->targetView) || (storage && !result->storageView))
		return nullptr;

	VkCommandBuffer uploads = Current().uploads;
	if (data) {
		Use(uploads, *result.Get(), ImageUse::CopyTo);
		for (uint32_t layer = 0; layer < desc.layers; layer++)
			for (uint32_t mip = 0; mip < desc.mips; mip++)
				CopyIn(uploads, *result.Get(), layer, mip, *data++);
	} else if (depth) {
		// DX11 starts with zeros
		Use(uploads, *result.Get(), ImageUse::CopyTo);
		VkClearDepthStencilValue zero{};
		VkImageSubresourceRange all{result->aspect, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS};
		vkCmdClearDepthStencilImage(uploads, result->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1, &all);
	} else {
		Use(uploads, *result.Get(), ImageUse::CopyTo);
		VkClearColorValue zero{};
		VkImageSubresourceRange all{VK_IMAGE_ASPECT_COLOR_BIT, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS};
		if (RowCount(desc.format, 4) == 4) // compressed ones can't be cleared
			vkCmdClearColorImage(uploads, result->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1, &all);
	}
	Use(uploads, *result.Get(), ImageUse::Sampled);
	AfterUpload();
	result->AddRef();
	return result.Get();
}

void VulkanDevice::CopyIn(VkCommandBuffer commands, VulkanTexture& texture, uint32_t layer, uint32_t mip, const TextureData& data) {
	const TextureDesc& desc = texture.Desc();
	const uint32_t width = std::max(desc.width >> mip, 1u), height = std::max(desc.height >> mip, 1u), depth = std::max(desc.depth >> mip, 1u);
	const uint32_t rowBytes = RowBytes(desc.format, width), rows = RowCount(desc.format, height) * depth;
	Slice from = Reserve(VkDeviceSize(rowBytes) * rows, 48); // the largest texel is 16 bytes, one has 12
	if (!from.mapped || !data.data)
		return;
	const uint32_t step = data.rowBytes ? data.rowBytes : rowBytes;
	for (uint32_t y = 0; y < rows; y++)
		std::memcpy(from.mapped + size_t(y) * rowBytes, static_cast<const char*>(data.data) + size_t(y) * step, rowBytes);
	VkBufferImageCopy region{};
	region.bufferOffset = from.offset;
	region.imageSubresource = {texture.aspect, mip, layer, 1};
	region.imageExtent = {width, height, depth};
	vkCmdCopyBufferToImage(commands, from.buffer, texture.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
}

void VulkanDevice::UpdateTexture(Texture *texture, uint32_t layer, uint32_t mip, const TextureData& data) {
	auto& t = static_cast<VulkanTexture&>(*texture);
	if (IsDepth(t.Desc().format) || layer >= t.Desc().layers || mip >= t.Desc().mips)
		return;
	const bool late = t.usedBy == m_serial;
	if (late)
		EndRendering();
	VkCommandBuffer commands = late ? Current().commands : Current().uploads;
	Use(commands, t, ImageUse::CopyTo);
	CopyIn(commands, t, layer, mip, data);
	Use(commands, t, ImageUse::Sampled);
	AfterUpload();
}

bool VulkanDevice::ReadTexture(Texture *texture, std::vector<uint8_t>& bytes) {
	auto& t = static_cast<VulkanTexture&>(*texture);
	const TextureDesc& desc = t.Desc();
	const uint32_t rowBytes = RowBytes(desc.format, desc.width);
	if (!rowBytes || desc.samples > 1 || desc.depth > 1 || RowCount(desc.format, 4) != 4)
		return false;
	EndRendering();
	const VkDeviceSize size = VkDeviceSize(rowBytes) * desc.height;
	VkBuffer buffer;
	Allocation memory;
	if (!MakeBuffer(size, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
			VK_MEMORY_PROPERTY_HOST_CACHED_BIT, buffer, memory))
		return false;
	VkCommandBuffer commands = Commands();
	Use(commands, t, ImageUse::CopyFrom);
	t.usedBy = m_serial;
	VkBufferImageCopy region{};
	region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
	region.imageExtent = {desc.width, desc.height, 1};
	vkCmdCopyImageToBuffer(commands, t.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer, 1, &region);
	memoryBarrier(commands, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_HOST_BIT, VK_ACCESS_2_HOST_READ_BIT);
	const VkFence fence = Current().fence;
	const bool done = Submit(nullptr) && Check(vkWaitForFences(m_device, 1, &fence, VK_TRUE, UINT64_MAX), "vkWaitForFences");
	if (done)
		bytes.assign(memory.Mapped(), memory.Mapped() + size);
	FreeBuffer(buffer, memory);
	return done;
}

Shader *VulkanDevice::CreateShader(Stage stage, const void *dxbc, size_t size) {
	TranslatedShader translated = TranslateShader(dxbc, size, stage == Stage::Pixel ? 1 : 0);
	if (translated.spirv.empty()) {
		std::fprintf(stderr, "Vulkan: a shader of %zu bytes can't be translated\n", size);
		return nullptr;
	}
	auto result = Ref<VulkanShader>::Own(new VulkanShader(*this, stage));
	result->id = m_nextId++;
	result->registers = std::move(translated.registers);
	if (stage == Stage::Vertex)
		result->inputs = ReadShaderInputs(dxbc, size);

	VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
	info.codeSize = translated.spirv.size() * 4;
	info.pCode = translated.spirv.data();
	if (!Check(vkCreateShaderModule(m_device, &info, nullptr, &result->module), "vkCreateShaderModule"))
		return nullptr;

	const VkShaderStageFlags stages = stage == Stage::Vertex ? VK_SHADER_STAGE_VERTEX_BIT :
		stage == Stage::Pixel ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_COMPUTE_BIT;
	std::vector<VkDescriptorSetLayoutBinding> bindings;
	for (ShaderRegister r : result->registers) {
		static constexpr VkDescriptorType types[] = {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
			VK_DESCRIPTOR_TYPE_SAMPLER, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE};
		static constexpr uint32_t limits[] = {kConstantBuffers, kTextureSlots, kSamplers, kStorageSlots};
		if (r.index >= limits[size_t(r.kind)]) {
			std::fprintf(stderr, "Vulkan: a shader uses register %u, which the engine has no slot for\n", r.index);
			return nullptr;
		}
		bindings.push_back({BindingOf(r.kind, r.index), types[size_t(r.kind)], 1, stages, nullptr});
	}
	VkDescriptorSetLayoutCreateInfo setInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
	setInfo.bindingCount = uint32_t(bindings.size());
	setInfo.pBindings = bindings.data();
	if (!Check(vkCreateDescriptorSetLayout(m_device, &setInfo, nullptr, &result->setLayout), "vkCreateDescriptorSetLayout"))
		return nullptr;

	if (stage == Stage::Compute) {
		VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
		layoutInfo.setLayoutCount = 1;
		layoutInfo.pSetLayouts = &result->setLayout;
		if (!Check(vkCreatePipelineLayout(m_device, &layoutInfo, nullptr, &result->pipelineLayout), "vkCreatePipelineLayout"))
			return nullptr;
		VkComputePipelineCreateInfo pipeline{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
		pipeline.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, result->module, "main", nullptr};
		pipeline.layout = result->pipelineLayout;
		if (!Check(vkCreateComputePipelines(m_device, m_pipelineCache, 1, &pipeline, nullptr, &result->pipeline), "vkCreateComputePipelines"))
			return nullptr;
	}
	result->AddRef();
	return result.Get();
}

InputLayout *VulkanDevice::CreateInputLayout(const VertexAttribute *attributes, uint32_t count, const void *, size_t) {
	// The shader that's drawn with is asked for the numbers, since the engine shares layouts between shaders
	auto *result = new VulkanInputLayout;
	result->id = m_nextId++;
	uint32_t ends[kVertexSlots] = {};
	for (uint32_t i = 0; i < count; i++) {
		const VertexAttribute& a = attributes[i];
		if (a.slot >= kVertexSlots || FormatOf(a.format) == VK_FORMAT_UNDEFINED)
			continue;
		const uint32_t offset = a.offset == VertexAttribute::kAppend ? ends[a.slot] : a.offset;
		ends[a.slot] = offset + RowBytes(a.format, 1);
		result->attributes.push_back({a.semantic, a.semanticIndex, a.slot, offset, FormatOf(a.format), a.perInstance});
	}
	return result;
}

}
