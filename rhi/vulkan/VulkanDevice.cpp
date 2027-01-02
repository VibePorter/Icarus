#include "VulkanDevice.h"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace cdc::rhi::vulkan {

static constexpr VkDeviceSize kChunkSize = 4 << 20;
static constexpr VkDeviceSize kKeptChunks = 32 << 20; // of each batch
static constexpr VkDeviceSize kFlushAfter = 64 << 20; // bytes of uploads

// Starting up

static VKAPI_ATTR VkBool32 VKAPI_CALL onMessage(VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT,
	const VkDebugUtilsMessengerCallbackDataEXT *data, void *errors)
{
	if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT)
		++*static_cast<uint32_t*>(errors);
	std::fprintf(stderr, "Vulkan: %s\n", data->pMessage);
	return VK_FALSE;
}

static bool hasExtension(const std::vector<VkExtensionProperties>& extensions, const char *name) {
	return std::any_of(extensions.begin(), extensions.end(), [&](auto& e) { return std::strcmp(e.extensionName, name) == 0; });
}

bool VulkanDevice::Init(std::string& error, bool validate) {
	if (!LoadGlobalFunctions()) {
		error = "there is no Vulkan driver";
		return false;
	}
	uint32_t count = 0;
	vkEnumerateInstanceExtensionProperties(nullptr, &count, nullptr);
	std::vector<VkExtensionProperties> available(count);
	vkEnumerateInstanceExtensionProperties(nullptr, &count, available.data());
	std::vector<const char*> extensions, layers;
	for (const char *name : {"VK_KHR_surface", "VK_KHR_win32_surface"})
		if (hasExtension(available, name))
			extensions.push_back(name);
	if (validate) {
		vkEnumerateInstanceLayerProperties(&count, nullptr);
		std::vector<VkLayerProperties> found(count);
		vkEnumerateInstanceLayerProperties(&count, found.data());
		const char *name = "VK_LAYER_KHRONOS_validation";
		if (std::any_of(found.begin(), found.end(), [&](auto& l) { return std::strcmp(l.layerName, name) == 0; }))
			layers.push_back(name);
		else
			std::fprintf(stderr, "Vulkan: no validation layer\n");
		if (hasExtension(available, VK_EXT_DEBUG_UTILS_EXTENSION_NAME))
			extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
	}

	uint32_t version = 0;
	vkEnumerateInstanceVersion(&version);
	if (version < VK_API_VERSION_1_3) {
		error = "the Vulkan driver is older than 1.3";
		return false;
	}
	VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
	app.pApplicationName = app.pEngineName = "Icarus";
	app.apiVersion = VK_API_VERSION_1_3;
	VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
	info.pApplicationInfo = &app;
	info.enabledLayerCount = uint32_t(layers.size());
	info.ppEnabledLayerNames = layers.data();
	info.enabledExtensionCount = uint32_t(extensions.size());
	info.ppEnabledExtensionNames = extensions.data();
	VkResult result = vkCreateInstance(&info, nullptr, &m_instance);
	if (result != VK_SUCCESS || !LoadInstanceFunctions(m_instance)) {
		error = std::string("Vulkan can't start: ") + ResultName(result);
		return false;
	}
	if (validate && vkCreateDebugUtilsMessengerEXT) {
		VkDebugUtilsMessengerCreateInfoEXT messenger{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
		messenger.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
		messenger.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT;
		messenger.pfnUserCallback = onMessage;
		messenger.pUserData = &m_validationErrors;
		vkCreateDebugUtilsMessengerEXT(m_instance, &messenger, nullptr, &m_messenger);
	}
	return CreateDevice(error) && CreateBatches();
}

// Keeps of the wanted features those that there are
template<typename T>
static void keep(T& wanted, const T& there, VkBool32 T::*feature) { wanted.*feature = there.*feature; }

bool VulkanDevice::CreateDevice(std::string& error) {
	uint32_t count = 0;
	vkEnumeratePhysicalDevices(m_instance, &count, nullptr);
	std::vector<VkPhysicalDevice> devices(count);
	vkEnumeratePhysicalDevices(m_instance, &count, devices.data());
	error = "no graphics card has Vulkan 1.3";

	int best = -1;
	const char *robustness = nullptr;
	bool swapchain = false;
	for (VkPhysicalDevice device : devices) {
		VkPhysicalDeviceProperties properties;
		vkGetPhysicalDeviceProperties(device, &properties);
		const int score = properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 3 :
			properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2 :
			properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU ? 1 : 0;
		if (properties.apiVersion < VK_API_VERSION_1_3 || score <= best)
			continue;
		vkEnumerateDeviceExtensionProperties(device, nullptr, &count, nullptr);
		std::vector<VkExtensionProperties> extensions(count);
		vkEnumerateDeviceExtensionProperties(device, nullptr, &count, extensions.data());
		const char *name = hasExtension(extensions, "VK_EXT_robustness2") ? "VK_EXT_robustness2" :
			hasExtension(extensions, "VK_KHR_robustness2") ? "VK_KHR_robustness2" : nullptr;
		if (!name) {
			error = "the graphics driver lacks VK_EXT_robustness2";
			continue;
		}
		vkGetPhysicalDeviceQueueFamilyProperties(device, &count, nullptr);
		std::vector<VkQueueFamilyProperties> families(count);
		vkGetPhysicalDeviceQueueFamilyProperties(device, &count, families.data());
		const VkQueueFlags wanted = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
		auto family = std::find_if(families.begin(), families.end(), [&](auto& f) { return (f.queueFlags & wanted) == wanted; });
		if (family == families.end())
			continue;
		m_physical = device;
		m_properties = properties;
		m_family = uint32_t(family - families.begin());
		robustness = name;
		swapchain = hasExtension(extensions, "VK_KHR_swapchain") && vkGetPhysicalDeviceSurfaceSupportKHR;
		best = score;
	}
	if (!m_physical)
		return false;

	VkPhysicalDeviceRobustness2FeaturesEXT robust{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ROBUSTNESS_2_FEATURES_EXT};
	VkPhysicalDeviceVulkan13Features there13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, &robust};
	VkPhysicalDeviceVulkan12Features there12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, &there13};
	VkPhysicalDeviceVulkan11Features there11{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES, &there12};
	VkPhysicalDeviceFeatures2 there{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &there11};
	vkGetPhysicalDeviceFeatures2(m_physical, &there);
	if (!there13.dynamicRendering || !there13.synchronization2 || !there12.vulkanMemoryModel || !there12.bufferDeviceAddress || !robust.nullDescriptor
		|| !there.features.textureCompressionBC) {
		error = std::string(m_properties.deviceName) + " lacks a feature that the renderer needs";
		return false;
	}

	VkPhysicalDeviceRobustness2FeaturesEXT robustWanted{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ROBUSTNESS_2_FEATURES_EXT};
	robustWanted.nullDescriptor = VK_TRUE;
	robustWanted.robustBufferAccess2 = robust.robustBufferAccess2 && there.features.robustBufferAccess;
	robustWanted.robustImageAccess2 = robust.robustImageAccess2;
	VkPhysicalDeviceVulkan13Features wanted13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, &robustWanted};
	using F13 = VkPhysicalDeviceVulkan13Features;
	for (auto f : {&F13::dynamicRendering, &F13::synchronization2, &F13::maintenance4, &F13::shaderDemoteToHelperInvocation,
			&F13::shaderZeroInitializeWorkgroupMemory, &F13::robustImageAccess})
		keep(wanted13, there13, f);
	VkPhysicalDeviceVulkan12Features wanted12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, &wanted13};
	using F12 = VkPhysicalDeviceVulkan12Features;
	for (auto f : {&F12::vulkanMemoryModel, &F12::vulkanMemoryModelDeviceScope, &F12::scalarBlockLayout,
			&F12::uniformBufferStandardLayout, &F12::bufferDeviceAddress, &F12::shaderOutputLayer, &F12::shaderOutputViewportIndex})
		keep(wanted12, there12, f);
	VkPhysicalDeviceVulkan11Features wanted11{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES, &wanted12};
	wanted11.shaderDrawParameters = there11.shaderDrawParameters;
	VkPhysicalDeviceFeatures2 wanted{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &wanted11};
	using F = VkPhysicalDeviceFeatures;
	for (auto f : {&F::robustBufferAccess, &F::samplerAnisotropy, &F::depthBiasClamp, &F::textureCompressionBC,
			&F::shaderClipDistance, &F::shaderCullDistance, &F::shaderImageGatherExtended, &F::imageCubeArray,
			&F::shaderStorageImageReadWithoutFormat, &F::shaderStorageImageWriteWithoutFormat,
			&F::shaderStorageImageExtendedFormats, &F::fragmentStoresAndAtomics, &F::sampleRateShading})
		keep(wanted.features, there.features, f);

	std::vector<const char*> extensions{robustness};
	if (swapchain)
		extensions.push_back("VK_KHR_swapchain");
	const float priority = 1;
	VkDeviceQueueCreateInfo queue{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
	queue.queueFamilyIndex = m_family;
	queue.queueCount = 1;
	queue.pQueuePriorities = &priority;
	VkDeviceCreateInfo info{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &wanted};
	info.queueCreateInfoCount = 1;
	info.pQueueCreateInfos = &queue;
	info.enabledExtensionCount = uint32_t(extensions.size());
	info.ppEnabledExtensionNames = extensions.data();
	const VkResult result = vkCreateDevice(m_physical, &info, nullptr, &m_device);
	if (result != VK_SUCCESS || !LoadDeviceFunctions(m_device)) {
		error = std::string("Vulkan can't use ") + m_properties.deviceName + ": " + ResultName(result);
		return false;
	}
	vkGetDeviceQueue(m_device, m_family, 0, &m_queue);

	VkPhysicalDeviceMemoryProperties memory;
	vkGetPhysicalDeviceMemoryProperties(m_physical, &memory);
	m_memory.Init(m_device, memory);
	VkFormatProperties depth;
	vkGetPhysicalDeviceFormatProperties(m_physical, VK_FORMAT_D24_UNORM_S8_UINT, &depth);
	const VkFormatFeatureFlags needed = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
	if ((depth.optimalTilingFeatures & needed) != needed)
		m_depthStencilFormat = VK_FORMAT_D32_SFLOAT_S8_UINT;
	return true;
}

bool VulkanDevice::CreateBatches() {
	VkPipelineCacheCreateInfo cache{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
	vkCreatePipelineCache(m_device, &cache, nullptr, &m_pipelineCache);
	VkDescriptorSetLayoutCreateInfo empty{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
	if (!Check(vkCreateDescriptorSetLayout(m_device, &empty, nullptr, &m_emptySet), "vkCreateDescriptorSetLayout"))
		return false;
	for (Batch& batch : m_batches) {
		VkCommandPoolCreateInfo pool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
		pool.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
		pool.queueFamilyIndex = m_family;
		if (!Check(vkCreateCommandPool(m_device, &pool, nullptr, &batch.pool), "vkCreateCommandPool"))
			return false;
		VkCommandBufferAllocateInfo buffers{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
		buffers.commandPool = batch.pool;
		buffers.commandBufferCount = 2;
		VkCommandBuffer both[2];
		if (!Check(vkAllocateCommandBuffers(m_device, &buffers, both), "vkAllocateCommandBuffers"))
			return false;
		batch.uploads = both[0];
		batch.commands = both[1];
		VkFenceCreateInfo fence{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
		VkSemaphoreCreateInfo semaphore{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
		if (!Check(vkCreateFence(m_device, &fence, nullptr, &batch.fence), "vkCreateFence")
			|| !Check(vkCreateSemaphore(m_device, &semaphore, nullptr, &batch.acquired), "vkCreateSemaphore"))
			return false;
	}
	StartBatch();
	m_plainSampler = FindSampler({});
	const float zeros[16] = {};
	m_zeros = static_cast<VulkanBuffer*>(CreateBuffer(BufferUse::Vertex, sizeof(zeros), zeros, false));
	return m_plainSampler && m_zeros;
}

VulkanDevice::~VulkanDevice() {
	if (m_device) {
		vkDeviceWaitIdle(m_device);
		if (m_batches[0].fence) {
			ClearState();
			if (m_zeros)
				m_zeros->Release();
		}
		for (Batch& batch : m_batches)
			RunGarbage(batch);
		for (Batch& batch : m_batches) {
			for (auto& chunk : batch.chunks)
				FreeBuffer(chunk.buffer, chunk.memory);
			for (VkDescriptorPool pool : batch.descriptorPools)
				vkDestroyDescriptorPool(m_device, pool, nullptr);
			vkDestroySemaphore(m_device, batch.acquired, nullptr);
			vkDestroyFence(m_device, batch.fence, nullptr);
			vkDestroyCommandPool(m_device, batch.pool, nullptr);
		}
		for (auto& [key, pipeline] : m_pipelines)
			vkDestroyPipeline(m_device, pipeline.pipeline, nullptr);
		for (auto& [key, layout] : m_layouts)
			vkDestroyPipelineLayout(m_device, layout, nullptr);
		for (auto& [key, sampler] : m_samplers)
			vkDestroySampler(m_device, sampler, nullptr);
		vkDestroyDescriptorSetLayout(m_device, m_emptySet, nullptr);
		vkDestroyPipelineCache(m_device, m_pipelineCache, nullptr);
		m_memory.Destroy();
		vkDestroyDevice(m_device, nullptr);
	}
	if (m_messenger)
		vkDestroyDebugUtilsMessengerEXT(m_instance, m_messenger, nullptr);
	if (m_instance)
		vkDestroyInstance(m_instance, nullptr);
}

// Batches

void VulkanDevice::Later(std::function<void()> release) { Current().garbage.push_back(std::move(release)); }

void VulkanDevice::RunGarbage(Batch& batch) {
	auto garbage = std::move(batch.garbage);
	batch.garbage.clear();
	for (auto& release : garbage)
		release();
}

void VulkanDevice::AllDirty() {
	for (auto& stage : m_stages)
		stage.dirty = true;
	m_pipelineDirty = m_statesDirty = m_viewportDirty = m_verticesDirty = m_indicesDirty = true;
	m_pipeline = nullptr;
	m_boundLayout = VK_NULL_HANDLE;
}

void VulkanDevice::StartBatch() {
	Batch& batch = Current();
	if (batch.submitted) {
		Check(vkWaitForFences(m_device, 1, &batch.fence, VK_TRUE, UINT64_MAX), "vkWaitForFences");
		vkResetFences(m_device, 1, &batch.fence);
		batch.submitted = false;
	}
	RunGarbage(batch);
	VkDeviceSize kept = 0;
	std::erase_if(batch.chunks, [&](Batch::Chunk& chunk) {
		if (kept + chunk.size <= kKeptChunks) {
			kept += chunk.size;
			return false;
		}
		FreeBuffer(chunk.buffer, chunk.memory);
		return true;
	});
	batch.chunk = 0;
	batch.filled = batch.total = 0;
	for (VkDescriptorPool pool : batch.descriptorPools)
		vkResetDescriptorPool(m_device, pool, 0);
	batch.descriptorPool = 0;
	vkResetCommandPool(m_device, batch.pool, 0);
	VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
	begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
	Check(vkBeginCommandBuffer(batch.uploads, &begin), "vkBeginCommandBuffer");
	Check(vkBeginCommandBuffer(batch.commands, &begin), "vkBeginCommandBuffer");
	AllDirty();
}

bool VulkanDevice::Submit(const Presenting *presenting) {
	EndRendering();
	Batch& batch = Current();
	Check(vkEndCommandBuffer(batch.uploads), "vkEndCommandBuffer");
	Check(vkEndCommandBuffer(batch.commands), "vkEndCommandBuffer");
	VkCommandBufferSubmitInfo buffers[2] = {{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO}, {VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO}};
	buffers[0].commandBuffer = batch.uploads;
	buffers[1].commandBuffer = batch.commands;
	VkSemaphoreSubmitInfo wait{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO}, signal{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
	VkSubmitInfo2 info{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
	info.commandBufferInfoCount = 2;
	info.pCommandBufferInfos = buffers;
	if (presenting) {
		wait.semaphore = presenting->acquired;
		signal.semaphore = presenting->rendered;
		wait.stageMask = signal.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
		info.waitSemaphoreInfoCount = info.signalSemaphoreInfoCount = 1;
		info.pWaitSemaphoreInfos = &wait;
		info.pSignalSemaphoreInfos = &signal;
	}
	batch.submitted = Check(vkQueueSubmit2(m_queue, 1, &info, batch.fence), "vkQueueSubmit2");
	const bool done = batch.submitted;
	m_serial++;
	StartBatch();
	return done;
}

void VulkanDevice::WaitIdle() {
	Submit(nullptr);
	Check(vkDeviceWaitIdle(m_device), "vkDeviceWaitIdle");
}

Slice VulkanDevice::Reserve(VkDeviceSize size, VkDeviceSize alignment) {
	Batch& batch = Current();
	for (;; batch.chunk++, batch.filled = 0) {
		if (batch.chunk == batch.chunks.size()) {
			Batch::Chunk chunk{};
			chunk.size = std::max(size, kChunkSize);
			if (!MakeBuffer(chunk.size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT
					| VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
					VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, 0, chunk.buffer, chunk.memory))
				return {};
			batch.chunks.push_back(chunk);
			batch.filled = 0;
		}
		const Batch::Chunk& chunk = batch.chunks[batch.chunk];
		const VkDeviceSize offset = (batch.filled + alignment - 1) / alignment * alignment;
		if (offset > chunk.size || size > chunk.size - offset)
			continue;
		batch.filled = offset + size;
		batch.total += size;
		return {chunk.buffer, offset, chunk.memory.Mapped() + offset};
	}
}

void VulkanDevice::AfterUpload() {
	if (Current().total > kFlushAfter)
		Submit(nullptr);
}

// Images

struct UseInfo {
	VkPipelineStageFlags2 stages;
	VkAccessFlags2 access;
	VkImageLayout layout;
	bool writes;
};

static UseInfo describeUse(ImageUse use) {
	constexpr VkPipelineStageFlags2 shaders = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
	constexpr VkPipelineStageFlags2 depth = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
	switch (use) {
	case ImageUse::Sampled:
		return {shaders, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, false};
	case ImageUse::Color:
		return {VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
			VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, true};
	case ImageUse::Depth:
		return {depth, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
			VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, true};
	case ImageUse::DepthRead:
		return {depth | shaders, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
			VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, false};
	case ImageUse::Storage:
		return {VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
			VK_IMAGE_LAYOUT_GENERAL, true};
	case ImageUse::CopyFrom:
		return {VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, false};
	case ImageUse::CopyTo:
		return {VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, true};
	case ImageUse::Present: // the semaphore does the waiting
		return {VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, 0, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, false};
	default:
		return {VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, 0, VK_IMAGE_LAYOUT_UNDEFINED, false};
	}
}

void ChangeUse(VkCommandBuffer commands, VkImage image, VkImageAspectFlags aspect, ImageUse from, ImageUse to) {
	const UseInfo before = describeUse(from), after = describeUse(to);
	VkImageMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
	barrier.srcStageMask = before.stages;
	barrier.srcAccessMask = before.writes ? before.access : 0;
	barrier.dstStageMask = after.stages;
	barrier.dstAccessMask = after.access;
	barrier.oldLayout = before.layout;
	barrier.newLayout = after.layout;
	barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.image = image;
	barrier.subresourceRange = {aspect, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS};
	VkDependencyInfo info{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
	info.imageMemoryBarrierCount = 1;
	info.pImageMemoryBarriers = &barrier;
	vkCmdPipelineBarrier2(commands, &info);
}

void VulkanDevice::Use(VkCommandBuffer commands, VulkanTexture& texture, ImageUse use) {
	if (commands == Commands())
		texture.usedBy = m_serial;
	if (texture.use == use && !describeUse(use).writes)
		return;
	ChangeUse(commands, texture.image, texture.aspect, texture.use, use);
	if (texture.use != use)
		m_imageChanges++;
	texture.use = use;
}

// State

void VulkanDevice::SetTargets(Texture *color, Texture *depth, bool depthReadOnly) {
	if (m_color.Get() == color && m_depth.Get() == depth && m_depthReadOnly == depthReadOnly)
		return;
	EndRendering();
	m_color = Ref<VulkanTexture>::Share(static_cast<VulkanTexture*>(color));
	m_depth = Ref<VulkanTexture>::Share(static_cast<VulkanTexture*>(depth));
	m_depthReadOnly = depthReadOnly;
	// Which textures can be read depends on it
	for (auto& stage : m_stages)
		stage.dirty = true;
	m_pipelineDirty = m_statesDirty = m_viewportDirty = true;
}

void VulkanDevice::SetViewport(const Viewport& viewport) {
	m_viewport = viewport;
	m_viewportDirty = true;
}

void VulkanDevice::SetScissor(const Scissor *scissor) {
	m_hasScissor = scissor;
	if (scissor)
		m_scissor = *scissor;
	m_viewportDirty = true;
}

void VulkanDevice::SetRasterState(const RasterState& state) {
	m_raster = state;
	m_statesDirty = true;
}

void VulkanDevice::SetDepthStencilState(const DepthStencilState& state) {
	m_depthStencil = state;
	m_statesDirty = true;
}

void VulkanDevice::SetBlendState(const BlendState& state, const float *factors) {
	if (state.Key() != m_blend.Key())
		m_pipelineDirty = true;
	m_blend = state;
	for (int i = 0; i < 4; i++)
		m_blendFactors[i] = factors ? std::clamp(factors[i], 0.f, 1.f) : 1;
	m_statesDirty = true;
}

void VulkanDevice::SetTopology(PrimitiveTopology topology) {
	if (m_topology == topology)
		return;
	m_topology = topology;
	m_pipelineDirty = m_statesDirty = true;
}

void VulkanDevice::SetInputLayout(InputLayout *layout) {
	if (m_layout.Get() == layout)
		return;
	m_layout = Ref<VulkanInputLayout>::Share(static_cast<VulkanInputLayout*>(layout));
	m_pipelineDirty = true;
}

void VulkanDevice::SetVertexBuffer(uint32_t slot, Buffer *buffer, uint32_t stride, uint32_t offset) {
	if (slot >= kVertexSlots)
		return;
	auto& v = m_vertices[slot];
	if (v.buffer.Get() == buffer && v.stride == stride && v.offset == offset)
		return;
	v = {Ref<VulkanBuffer>::Share(static_cast<VulkanBuffer*>(buffer)), stride, offset};
	m_verticesDirty = true;
}

void VulkanDevice::SetIndexBuffer(Buffer *buffer) {
	if (m_indices.Get() == buffer)
		return;
	m_indices = Ref<VulkanBuffer>::Share(static_cast<VulkanBuffer*>(buffer));
	m_indicesDirty = true;
}

void VulkanDevice::SetShader(Stage stage, Shader *shader) {
	auto& state = m_stages[size_t(stage)];
	if (state.shader.Get() == shader)
		return;
	state.shader = Ref<VulkanShader>::Share(static_cast<VulkanShader*>(shader));
	state.dirty = true;
	m_pipelineDirty = true;
}

void VulkanDevice::SetConstantBuffer(Stage stage, uint32_t slot, Buffer *buffer) {
	auto& state = m_stages[size_t(stage)];
	if (slot >= kConstantBuffers || state.constants[slot].Get() == buffer)
		return;
	state.constants[slot] = Ref<VulkanBuffer>::Share(static_cast<VulkanBuffer*>(buffer));
	state.dirty = true;
}

void VulkanDevice::SetTexture(Stage stage, uint32_t slot, Texture *texture) {
	auto& state = m_stages[size_t(stage)];
	if (slot >= kTextureSlots || state.textures[slot].Get() == texture)
		return;
	state.textures[slot] = Ref<VulkanTexture>::Share(static_cast<VulkanTexture*>(texture));
	state.dirty = true;
}

void VulkanDevice::SetSampler(Stage stage, uint32_t slot, const SamplerDesc& desc) {
	auto& state = m_stages[size_t(stage)];
	VkSampler sampler = FindSampler(desc);
	if (slot >= kSamplers || state.samplers[slot] == sampler)
		return;
	state.samplers[slot] = sampler;
	state.dirty = true;
}

void VulkanDevice::SetStorage(uint32_t slot, Texture *texture) {
	if (slot >= kStorageSlots || m_storages[slot].Get() == texture)
		return;
	m_storages[slot] = Ref<VulkanTexture>::Share(static_cast<VulkanTexture*>(texture));
	m_stages[size_t(Stage::Compute)].dirty = true;
}

void VulkanDevice::ClearState() {
	SetTargets(nullptr, nullptr, false);
	for (auto& stage : m_stages)
		stage = {};
	m_storages = {};
	m_viewport = {};
	m_hasScissor = false;
	m_raster = {};
	m_depthStencil = {};
	m_blend = {};
	std::fill(std::begin(m_blendFactors), std::end(m_blendFactors), 1.f);
	m_topology = PrimitiveTopology::TriangleList;
	m_layout = {};
	m_vertices = {};
	m_indices = {};
	AllDirty();
}

VkSampler VulkanDevice::FindSampler(const SamplerDesc& desc) {
	auto [it, isNew] = m_samplers.try_emplace(desc.Key());
	if (!isNew)
		return it->second;
	const bool linear = desc.filter != SamplerDesc::Filter::Point;
	auto address = [](bool wrap) { return wrap ? VK_SAMPLER_ADDRESS_MODE_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE; };
	VkSamplerCreateInfo info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
	info.magFilter = info.minFilter = linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
	info.mipmapMode = desc.filter == SamplerDesc::Filter::Linear || desc.filter == SamplerDesc::Filter::Anisotropic
		? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
	info.addressModeU = address(desc.wrapU);
	info.addressModeV = address(desc.wrapV);
	info.addressModeW = address(desc.wrapW);
	info.anisotropyEnable = desc.filter == SamplerDesc::Filter::Anisotropic && desc.anisotropy > 1 && m_properties.limits.maxSamplerAnisotropy > 1;
	info.maxAnisotropy = std::min(float(std::max<uint8_t>(desc.anisotropy, 1)), m_properties.limits.maxSamplerAnisotropy);
	info.compareEnable = desc.compare;
	info.compareOp = desc.compare ? VK_COMPARE_OP_LESS : VK_COMPARE_OP_NEVER;
	info.maxLod = VK_LOD_CLAMP_NONE;
	Check(vkCreateSampler(m_device, &info, nullptr, &it->second), "vkCreateSampler");
	return it->second;
}

// Pipelines

void VulkanDevice::Forget(const VulkanShader& shader) {
	std::erase_if(m_pipelines, [&](auto& entry) {
		if (entry.first.vertex != shader.id && entry.first.pixel != shader.id)
			return false;
		Later([device = m_device, pipeline = entry.second.pipeline] { vkDestroyPipeline(device, pipeline, nullptr); });
		return true;
	});
	std::erase_if(m_layouts, [&](auto& entry) {
		if (!shader.setLayout || (entry.first.first != shader.setLayout && entry.first.second != shader.setLayout))
			return false;
		Later([device = m_device, layout = entry.second] { vkDestroyPipelineLayout(device, layout, nullptr); });
		return true;
	});
	m_pipeline = nullptr;
	m_boundLayout = VK_NULL_HANDLE;
	m_pipelineDirty = true;
}

VkPipelineLayout VulkanDevice::FindLayout(VkDescriptorSetLayout vertex, VkDescriptorSetLayout pixel) {
	auto [it, isNew] = m_layouts.try_emplace({vertex, pixel});
	if (isNew) {
		VkDescriptorSetLayout sets[] = {vertex, pixel};
		VkPipelineLayoutCreateInfo info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
		info.setLayoutCount = 2;
		info.pSetLayouts = sets;
		Check(vkCreatePipelineLayout(m_device, &info, nullptr, &it->second), "vkCreatePipelineLayout");
	}
	return it->second;
}

const Pipeline *VulkanDevice::FindPipeline() {
	const VulkanShader *vertex = m_stages[0].shader.Get(), *pixel = m_stages[1].shader.Get();
	PipelineKey key;
	key.vertex = vertex->id;
	key.pixel = pixel ? pixel->id : 0;
	key.layout = m_layout ? m_layout->id : 0;
	if (m_color) {
		BlendState blend = m_blend;
		blend.enabled &= m_color->blendable;
		key.blend = blend.Key();
		key.color = m_color->format;
	}
	key.depth = m_depth ? m_depth->format : VK_FORMAT_UNDEFINED;
	key.samples = uint8_t((m_color ? m_color : m_depth)->Desc().samples);
	key.topology = m_topology == PrimitiveTopology::LineList;
	auto [it, isNew] = m_pipelines.try_emplace(key);
	if (isNew) {
		it->second.layout = FindLayout(vertex->setLayout, pixel ? pixel->setLayout : m_emptySet);
		if (it->second.layout)
			it->second.pipeline = CreatePipeline(key, it->second.layout);
	}
	return &it->second;
}

static bool sameSemantic(const std::string& a, const std::string& b) {
	return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](char x, char y) {
		return (x >= 'a' && x <= 'z' ? x - 32 : x) == (y >= 'a' && y <= 'z' ? y - 32 : y);
	});
}

VkPipeline VulkanDevice::CreatePipeline(const PipelineKey& key, VkPipelineLayout layout) {
	const VulkanShader *vertex = m_stages[0].shader.Get(), *pixel = m_stages[1].shader.Get();
	VkPipelineShaderStageCreateInfo stages[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
	stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
	stages[0].module = vertex->module;
	stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
	stages[1].module = pixel ? pixel->module : VK_NULL_HANDLE;
	stages[0].pName = stages[1].pName = "main";

	std::vector<VkVertexInputAttributeDescription> attributes;
	VkVertexInputBindingDescription bindings[kVertexSlots + 1];
	for (uint32_t i = 0; i <= kVertexSlots; i++)
		bindings[i] = {i, 0, VK_VERTEX_INPUT_RATE_VERTEX};
	for (const ShaderInput& input : vertex->inputs) {
		VkVertexInputAttributeDescription attribute{input.location, kVertexSlots,
			input.type == ShaderInput::Uint ? VK_FORMAT_R32G32B32A32_UINT :
			input.type == ShaderInput::Sint ? VK_FORMAT_R32G32B32A32_SINT : VK_FORMAT_R32G32B32A32_SFLOAT, 0};
		if (m_layout)
			for (auto& a : m_layout->attributes)
				if (a.index == input.index && sameSemantic(a.semantic, input.semantic)) {
					attribute.binding = a.slot;
					attribute.format = a.format;
					attribute.offset = a.offset;
					if (a.perInstance)
						bindings[a.slot].inputRate = VK_VERTEX_INPUT_RATE_INSTANCE;
					break;
				}
		attributes.push_back(attribute);
	}
	VkPipelineVertexInputStateCreateInfo vertices{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
	vertices.vertexBindingDescriptionCount = kVertexSlots + 1;
	vertices.pVertexBindingDescriptions = bindings;
	vertices.vertexAttributeDescriptionCount = uint32_t(attributes.size());
	vertices.pVertexAttributeDescriptions = attributes.data();

	VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
	assembly.topology = key.topology ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
	VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
	viewport.viewportCount = viewport.scissorCount = 1;
	VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
	raster.lineWidth = 1;
	VkPipelineMultisampleStateCreateInfo samples{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
	samples.rasterizationSamples = VkSampleCountFlagBits(key.samples);
	VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};

	static constexpr VkBlendFactor factors[] = {VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_ONE,
		VK_BLEND_FACTOR_SRC_COLOR, VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR, VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
		VK_BLEND_FACTOR_DST_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA, VK_BLEND_FACTOR_DST_COLOR, VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR,
		VK_BLEND_FACTOR_SRC_ALPHA_SATURATE, VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_ZERO,
		VK_BLEND_FACTOR_CONSTANT_COLOR, VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR};
	auto op = [](BlendOp o) { return VkBlendOp(uint32_t(o) - 1); }; // the same order
	VkPipelineColorBlendAttachmentState attachment{};
	attachment.blendEnable = key.blend >> 31;
	attachment.srcColorBlendFactor = factors[uint32_t(m_blend.source) & 15];
	attachment.dstColorBlendFactor = factors[uint32_t(m_blend.dest) & 15];
	attachment.colorBlendOp = op(m_blend.op);
	attachment.srcAlphaBlendFactor = factors[uint32_t(m_blend.sourceAlpha) & 15];
	attachment.dstAlphaBlendFactor = factors[uint32_t(m_blend.destAlpha) & 15];
	attachment.alphaBlendOp = op(m_blend.opAlpha);
	attachment.colorWriteMask = m_blend.writeMask & 15;
	VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
	blend.attachmentCount = key.color ? 1 : 0;
	blend.pAttachments = &attachment;

	static constexpr VkDynamicState dynamicStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_CULL_MODE,
		VK_DYNAMIC_STATE_FRONT_FACE, VK_DYNAMIC_STATE_PRIMITIVE_TOPOLOGY, VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE,
		VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE, VK_DYNAMIC_STATE_DEPTH_COMPARE_OP, VK_DYNAMIC_STATE_DEPTH_BIAS_ENABLE,
		VK_DYNAMIC_STATE_DEPTH_BIAS, VK_DYNAMIC_STATE_STENCIL_TEST_ENABLE, VK_DYNAMIC_STATE_STENCIL_OP,
		VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK, VK_DYNAMIC_STATE_STENCIL_WRITE_MASK, VK_DYNAMIC_STATE_STENCIL_REFERENCE,
		VK_DYNAMIC_STATE_BLEND_CONSTANTS, VK_DYNAMIC_STATE_VERTEX_INPUT_BINDING_STRIDE};
	VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
	dynamic.dynamicStateCount = uint32_t(std::size(dynamicStates));
	dynamic.pDynamicStates = dynamicStates;

	VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
	rendering.colorAttachmentCount = blend.attachmentCount;
	rendering.pColorAttachmentFormats = &key.color;
	rendering.depthAttachmentFormat = key.depth;
	if (m_depth && m_depth->aspect & VK_IMAGE_ASPECT_STENCIL_BIT)
		rendering.stencilAttachmentFormat = key.depth;

	VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &rendering};
	info.stageCount = pixel ? 2 : 1;
	info.pStages = stages;
	info.pVertexInputState = &vertices;
	info.pInputAssemblyState = &assembly;
	info.pViewportState = &viewport;
	info.pRasterizationState = &raster;
	info.pMultisampleState = &samples;
	info.pDepthStencilState = &depth;
	info.pColorBlendState = &blend;
	info.pDynamicState = &dynamic;
	info.layout = layout;
	VkPipeline pipeline = VK_NULL_HANDLE;
	Check(vkCreateGraphicsPipelines(m_device, m_pipelineCache, 1, &info, nullptr, &pipeline), "vkCreateGraphicsPipelines");
	return pipeline;
}

// Drawing

// Null for what DX11 wouldn't let a shader read: what is written at the same time
VulkanTexture *VulkanDevice::Readable(Stage stage, uint32_t slot, ImageUse& use) {
	VulkanTexture *texture = m_stages[size_t(stage)].textures[slot].Get();
	use = ImageUse::Sampled;
	if (!texture || texture == m_color.Get())
		return nullptr;
	if (texture == m_depth.Get()) {
		use = ImageUse::DepthRead;
		return m_depthReadOnly ? texture : nullptr;
	}
	if (stage == Stage::Compute)
		for (auto& storage : m_storages)
			if (storage.Get() == texture)
				return nullptr;
	return texture;
}

bool VulkanDevice::PrepareImages(Stage stage) {
	auto& shader = m_stages[size_t(stage)].shader;
	if (!shader)
		return false;
	for (ShaderRegister r : shader->registers) {
		ImageUse use = ImageUse::Storage;
		VulkanTexture *texture =
			r.kind == RegisterKind::Texture ? Readable(stage, r.index, use) :
			r.kind == RegisterKind::Storage && stage == Stage::Compute ? m_storages[r.index].Get() : nullptr;
		if (!texture || (use == ImageUse::Storage && !texture->storageView))
			continue;
		if (texture->use != use || use == ImageUse::Storage)
			EndRendering();
		Use(Commands(), *texture, use);
	}
	return true;
}

void VulkanDevice::BeginRendering() {
	VkRenderingInfo info{VK_STRUCTURE_TYPE_RENDERING_INFO};
	VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO}, depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
	info.layerCount = 1;
	info.renderArea.extent = {UINT32_MAX, UINT32_MAX};
	auto attach = [&](VulkanTexture& texture, ImageUse use, VkRenderingAttachmentInfo& attachment, VkAttachmentStoreOp store) {
		Use(Commands(), texture, use);
		attachment.imageView = texture.targetView;
		attachment.imageLayout = describeUse(use).layout;
		attachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
		attachment.storeOp = store;
		info.renderArea.extent.width = std::min(info.renderArea.extent.width, texture.Desc().width);
		info.renderArea.extent.height = std::min(info.renderArea.extent.height, texture.Desc().height);
	};
	if (m_color) {
		attach(*m_color.Get(), ImageUse::Color, color, VK_ATTACHMENT_STORE_OP_STORE);
		info.colorAttachmentCount = 1;
		info.pColorAttachments = &color;
	}
	if (m_depth) {
		attach(*m_depth.Get(), m_depthReadOnly ? ImageUse::DepthRead : ImageUse::Depth, depth,
			m_depthReadOnly ? VK_ATTACHMENT_STORE_OP_NONE : VK_ATTACHMENT_STORE_OP_STORE);
		info.pDepthAttachment = &depth;
		if (m_depth->aspect & VK_IMAGE_ASPECT_STENCIL_BIT)
			info.pStencilAttachment = &depth;
	}
	vkCmdBeginRendering(Commands(), &info);
	m_rendering = true;
}

void VulkanDevice::EndRendering() {
	if (m_rendering)
		vkCmdEndRendering(Commands());
	m_rendering = false;
}

bool VulkanDevice::Describe(Stage stage) {
	auto& state = m_stages[size_t(stage)];
	state.dirty = false;
	state.set = VK_NULL_HANDLE;
	const auto& registers = state.shader->registers;
	if (registers.empty())
		return true;

	Batch& batch = Current();
	VkDescriptorSetAllocateInfo allocate{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
	allocate.descriptorSetCount = 1;
	allocate.pSetLayouts = &state.shader->setLayout;
	for (;; batch.descriptorPool++) {
		const bool isNew = batch.descriptorPool == batch.descriptorPools.size();
		if (isNew) {
			static constexpr VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 8192},
				{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 8192}, {VK_DESCRIPTOR_TYPE_SAMPLER, 8192}, {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 256}};
			VkDescriptorPoolCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
			info.maxSets = 2048;
			info.poolSizeCount = uint32_t(std::size(sizes));
			info.pPoolSizes = sizes;
			VkDescriptorPool pool;
			if (!Check(vkCreateDescriptorPool(m_device, &info, nullptr, &pool), "vkCreateDescriptorPool"))
				return false;
			batch.descriptorPools.push_back(pool);
		}
		allocate.descriptorPool = batch.descriptorPools[batch.descriptorPool];
		const VkResult result = vkAllocateDescriptorSets(m_device, &allocate, &state.set);
		if (result == VK_SUCCESS)
			break;
		if (isNew)
			return Check(result, "vkAllocateDescriptorSets");
	}

	constexpr size_t most = kConstantBuffers + kTextureSlots + kSamplers + kStorageSlots;
	VkWriteDescriptorSet writes[most];
	VkDescriptorBufferInfo buffers[most];
	VkDescriptorImageInfo images[most];
	uint32_t count = 0;
	for (ShaderRegister r : registers) {
		VkWriteDescriptorSet& write = writes[count];
		write = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
		write.dstSet = state.set;
		write.dstBinding = BindingOf(r.kind, r.index);
		write.descriptorCount = 1;
		write.pBufferInfo = &buffers[count];
		write.pImageInfo = &images[count];
		buffers[count] = {VK_NULL_HANDLE, 0, VK_WHOLE_SIZE};
		images[count] = {};
		switch (r.kind) {
		case RegisterKind::ConstantBuffer:
			write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
			if (VulkanBuffer *buffer = state.constants[r.index].Get()) {
				const Slice& slice = SliceOf(*buffer);
				if (!slice.buffer)
					return false;
				buffers[count] = {slice.buffer, slice.offset, std::min(buffer->Size(), m_properties.limits.maxUniformBufferRange)};
			}
			break;
		case RegisterKind::Texture: {
			write.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
			ImageUse use;
			if (VulkanTexture *texture = Readable(stage, r.index, use))
				images[count] = {VK_NULL_HANDLE, texture->sampledView, describeUse(use).layout};
			break;
		}
		case RegisterKind::Sampler:
			write.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
			images[count].sampler = state.samplers[r.index] ? state.samplers[r.index] : m_plainSampler;
			break;
		case RegisterKind::Storage:
			write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
			if (VulkanTexture *texture = m_storages[r.index].Get(); texture && stage == Stage::Compute && texture->storageView)
				images[count] = {VK_NULL_HANDLE, texture->storageView, VK_IMAGE_LAYOUT_GENERAL};
			break;
		}
		count++;
	}
	vkUpdateDescriptorSets(m_device, count, writes, 0, nullptr);
	return true;
}

void VulkanDevice::SetStates() {
	VkCommandBuffer commands = Commands();
	static constexpr VkCullModeFlags culls[] = {VK_CULL_MODE_NONE, VK_CULL_MODE_NONE, VK_CULL_MODE_FRONT_BIT, VK_CULL_MODE_BACK_BIT};
	vkCmdSetCullMode(commands, culls[uint32_t(m_raster.cull) & 3]);
	vkCmdSetFrontFace(commands, m_raster.frontCounterClockwise ? VK_FRONT_FACE_COUNTER_CLOCKWISE : VK_FRONT_FACE_CLOCKWISE);
	vkCmdSetPrimitiveTopology(commands,
		m_topology == PrimitiveTopology::TriangleStrip ? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP :
		m_topology == PrimitiveTopology::LineList ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
	vkCmdSetDepthBiasEnable(commands, m_raster.depthBias || m_raster.slopeScaledDepthBias);
	vkCmdSetDepthBias(commands, float(m_raster.depthBias), m_raster.depthBiasClamp, m_raster.slopeScaledDepthBias);

	auto compare = [](Compare c) { return VkCompareOp(uint32_t(c) - 1); }; // both enums have the same order
	const DepthStencilState& d = m_depthStencil;
	vkCmdSetDepthTestEnable(commands, d.depth && m_depth);
	vkCmdSetDepthWriteEnable(commands, d.depth && d.depthWrite && !m_depthReadOnly);
	vkCmdSetDepthCompareOp(commands, compare(d.depthCompare));
	vkCmdSetStencilTestEnable(commands, d.stencil && m_depth && m_depth->aspect & VK_IMAGE_ASPECT_STENCIL_BIT);
	auto op = [](StencilOp o) { return VkStencilOp(uint32_t(o) - 1); };
	vkCmdSetStencilOp(commands, VK_STENCIL_FACE_FRONT_BIT, op(d.front.fail), op(d.front.pass), op(d.front.depthFail), compare(d.front.compare));
	vkCmdSetStencilOp(commands, VK_STENCIL_FACE_BACK_BIT, op(d.back.fail), op(d.back.pass), op(d.back.depthFail), compare(d.back.compare));
	vkCmdSetStencilCompareMask(commands, VK_STENCIL_FACE_FRONT_AND_BACK, d.stencilReadMask);
	vkCmdSetStencilWriteMask(commands, VK_STENCIL_FACE_FRONT_AND_BACK, m_depthReadOnly ? 0 : d.stencilWriteMask);
	vkCmdSetStencilReference(commands, VK_STENCIL_FACE_FRONT_AND_BACK, d.stencilReference);
	vkCmdSetBlendConstants(commands, m_blendFactors);
}

bool VulkanDevice::Prepare(bool indexed) {
	if (!m_stages[0].shader || (!m_color && !m_depth) || (m_color && !m_color->targetView) || (m_depth && !m_depth->targetView)
		|| m_viewport.width <= 0 || m_viewport.height <= 0 || (indexed && !m_indices))
		return false;
	if (m_imagesSeen != m_imageChanges || m_stages[0].dirty || m_stages[1].dirty) {
		PrepareImages(Stage::Vertex);
		PrepareImages(Stage::Pixel);
	}
	if (!m_rendering)
		BeginRendering();
	m_imagesSeen = m_imageChanges;

	VkCommandBuffer commands = Commands();
	if (m_pipelineDirty) {
		const Pipeline *pipeline = FindPipeline();
		if (!pipeline->pipeline)
			return false;
		if (pipeline != m_pipeline)
			vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->pipeline);
		m_pipeline = pipeline;
		m_pipelineDirty = false;
	}
	const bool rebind = m_boundLayout != m_pipeline->layout;
	for (Stage stage : {Stage::Vertex, Stage::Pixel}) {
		auto& state = m_stages[size_t(stage)];
		if (!state.shader || (!state.dirty && !rebind))
			continue;
		if (state.dirty && !Describe(stage)) {
			state.dirty = true;
			return false;
		}
		if (state.set)
			vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipeline->layout, uint32_t(stage), 1, &state.set, 0, nullptr);
	}
	m_boundLayout = m_pipeline->layout;

	if (m_statesDirty)
		SetStates();
	m_statesDirty = false;
	if (m_viewportDirty) {
		// Upside down, because Vulkan's y goes the other way
		VkViewport viewport{m_viewport.x, m_viewport.y + m_viewport.height, m_viewport.width, -m_viewport.height, m_viewport.minDepth, m_viewport.maxDepth};
		vkCmdSetViewport(commands, 0, 1, &viewport);
		int32_t width = INT32_MAX, height = INT32_MAX;
		for (auto *target : {m_color.Get(), m_depth.Get()})
			if (target) {
				width = std::min(width, int32_t(target->Desc().width));
				height = std::min(height, int32_t(target->Desc().height));
			}
		int32_t left = 0, top = 0, right = width, bottom = height;
		if (m_hasScissor) {
			left = std::clamp(m_scissor.x, 0, width);
			top = std::clamp(m_scissor.y, 0, height);
			right = int32_t(std::clamp<int64_t>(int64_t(m_scissor.x) + m_scissor.width, left, width));
			bottom = int32_t(std::clamp<int64_t>(int64_t(m_scissor.y) + m_scissor.height, top, height));
		}
		VkRect2D scissor{{left, top}, {uint32_t(right - left), uint32_t(bottom - top)}};
		vkCmdSetScissor(commands, 0, 1, &scissor);
		m_viewportDirty = false;
	}
	if (m_verticesDirty) {
		VkBuffer buffers[kVertexSlots + 1];
		VkDeviceSize offsets[kVertexSlots + 1], strides[kVertexSlots + 1];
		for (uint32_t i = 0; i <= kVertexSlots; i++) {
			buffers[i] = m_zeros->buffer;
			offsets[i] = strides[i] = 0;
			if (i == kVertexSlots || !m_vertices[i].buffer || m_vertices[i].offset >= m_vertices[i].buffer->Size())
				continue;
			const Slice& slice = SliceOf(*m_vertices[i].buffer.Get());
			if (!slice.buffer)
				return false;
			buffers[i] = slice.buffer;
			offsets[i] = slice.offset + m_vertices[i].offset;
			strides[i] = m_vertices[i].stride;
		}
		vkCmdBindVertexBuffers2(commands, 0, kVertexSlots + 1, buffers, offsets, nullptr, strides);
		m_verticesDirty = false;
	}
	if (indexed && m_indicesDirty) {
		const Slice& slice = SliceOf(*m_indices.Get());
		if (!slice.buffer)
			return false;
		vkCmdBindIndexBuffer(commands, slice.buffer, slice.offset, VK_INDEX_TYPE_UINT16);
		m_indicesDirty = false;
	}
	return true;
}

void VulkanDevice::Draw(uint32_t vertices, uint32_t firstVertex) {
	if (vertices && Prepare(false))
		vkCmdDraw(Commands(), vertices, 1, firstVertex, 0);
}

void VulkanDevice::DrawIndexed(uint32_t indices, uint32_t firstIndex, int32_t baseVertex) {
	if (indices && Prepare(true))
		vkCmdDrawIndexed(Commands(), indices, 1, firstIndex, baseVertex, 0);
}

void VulkanDevice::Dispatch(uint32_t x, uint32_t y, uint32_t z) {
	auto& state = m_stages[size_t(Stage::Compute)];
	EndRendering();
	if (!PrepareImages(Stage::Compute) || (state.dirty && !Describe(Stage::Compute))) {
		state.dirty = true;
		return;
	}
	VkCommandBuffer commands = Commands();
	vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE, state.shader->pipeline);
	if (state.set)
		vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_COMPUTE, state.shader->pipelineLayout, 0, 1, &state.set, 0, nullptr);
	vkCmdDispatch(commands, x, y, z);
}

void VulkanDevice::ClearPass(VulkanTexture& texture, VkAttachmentLoadOp depth, VkAttachmentLoadOp stencil, const VkClearValue& value) {
	if (!texture.targetView)
		return;
	EndRendering();
	const bool color = texture.aspect == VK_IMAGE_ASPECT_COLOR_BIT;
	const ImageUse use = color ? ImageUse::Color : ImageUse::Depth;
	Use(Commands(), texture, use);
	VkRenderingAttachmentInfo first{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
	first.imageView = texture.targetView;
	first.imageLayout = describeUse(use).layout;
	first.loadOp = depth;
	first.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
	first.clearValue = value;
	VkRenderingAttachmentInfo second = first;
	second.loadOp = stencil;
	VkRenderingInfo info{VK_STRUCTURE_TYPE_RENDERING_INFO};
	info.renderArea.extent = {texture.Desc().width, texture.Desc().height};
	info.layerCount = 1;
	if (color) {
		info.colorAttachmentCount = 1;
		info.pColorAttachments = &first;
	} else {
		info.pDepthAttachment = &first;
		if (texture.aspect & VK_IMAGE_ASPECT_STENCIL_BIT)
			info.pStencilAttachment = &second;
	}
	vkCmdBeginRendering(Commands(), &info);
	vkCmdEndRendering(Commands());
}

void VulkanDevice::ClearColor(Texture *texture, const float color[4]) {
	VkClearValue value{};
	const Format format = texture->Desc().format;
	const bool integer = format == Format::R8Uint || format == Format::RG8Uint || format == Format::RGBA8Uint || format == Format::R16Uint
		|| format == Format::RG16Uint || format == Format::RGBA16Uint || format == Format::R32Uint || format == Format::RGBA32Uint || format == Format::RGB10A2Uint;
	for (int i = 0; i < 4; i++)
		if (integer)
			value.color.uint32[i] = uint32_t(std::max(color[i], 0.f));
		else
			value.color.float32[i] = color[i];
	if (!IsDepth(format))
		ClearPass(static_cast<VulkanTexture&>(*texture), VK_ATTACHMENT_LOAD_OP_CLEAR, VK_ATTACHMENT_LOAD_OP_CLEAR, value);
}

void VulkanDevice::ClearDepth(Texture *texture, bool depth, bool stencil, float depthValue, uint8_t stencilValue) {
	VkClearValue value{};
	value.depthStencil = {std::clamp(depthValue, 0.f, 1.f), stencilValue};
	auto load = [](bool clear) { return clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD; };
	if (IsDepth(texture->Desc().format) && (depth || stencil))
		ClearPass(static_cast<VulkanTexture&>(*texture), load(depth), load(stencil), value);
}

void VulkanDevice::BeginMarker(const char *name) {
	if (!m_messenger || !vkCmdBeginDebugUtilsLabelEXT)
		return;
	EndRendering(); // a label has to begin and end on the same side of a pass
	VkDebugUtilsLabelEXT label{VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT};
	label.pLabelName = name;
	vkCmdBeginDebugUtilsLabelEXT(Commands(), &label);
}

void VulkanDevice::EndMarker() {
	if (!m_messenger || !vkCmdEndDebugUtilsLabelEXT)
		return;
	EndRendering();
	vkCmdEndDebugUtilsLabelEXT(Commands());
}

}

namespace cdc::rhi {

std::unique_ptr<Device> CreateVulkanDevice(std::string& error, bool validate) {
	auto device = std::make_unique<vulkan::VulkanDevice>();
	if (!device->Init(error, validate)) {
		if (error.empty())
			error = "Vulkan can't start";
		return nullptr;
	}
	error.clear();
	return device;
}

}
