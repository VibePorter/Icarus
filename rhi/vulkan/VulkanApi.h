#pragma once
#define VK_NO_PROTOTYPES
#include "3rdParty/vulkan-headers/vulkan/vulkan_core.h"

// Vulkan's functions, found at run time so that the game starts without Vulkan too.

#define VULKAN_GLOBAL_FUNCTIONS(X) \
	X(vkCreateInstance) X(vkEnumerateInstanceLayerProperties) X(vkEnumerateInstanceVersion) \
	X(vkEnumerateInstanceExtensionProperties)

#define VULKAN_INSTANCE_FUNCTIONS(X) \
	X(vkDestroyInstance) X(vkEnumeratePhysicalDevices) X(vkGetPhysicalDeviceProperties) \
	X(vkGetPhysicalDeviceFeatures2) X(vkGetPhysicalDeviceMemoryProperties) X(vkGetPhysicalDeviceFormatProperties) \
	X(vkGetPhysicalDeviceQueueFamilyProperties) X(vkEnumerateDeviceExtensionProperties) X(vkCreateDevice) \
	X(vkGetDeviceProcAddr)

// Null without the extensions that have them
#define VULKAN_OPTIONAL_INSTANCE_FUNCTIONS(X) \
	X(vkDestroySurfaceKHR) X(vkGetPhysicalDeviceSurfaceSupportKHR) X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) \
	X(vkGetPhysicalDeviceSurfaceFormatsKHR) X(vkGetPhysicalDeviceSurfacePresentModesKHR) \
	X(vkCreateDebugUtilsMessengerEXT) X(vkDestroyDebugUtilsMessengerEXT) \
	X(vkCmdBeginDebugUtilsLabelEXT) X(vkCmdEndDebugUtilsLabelEXT)

#define VULKAN_DEVICE_FUNCTIONS(X) \
	X(vkDestroyDevice) X(vkGetDeviceQueue) X(vkDeviceWaitIdle) X(vkQueueSubmit2) \
	X(vkAllocateMemory) X(vkFreeMemory) X(vkMapMemory) \
	X(vkCreateBuffer) X(vkDestroyBuffer) X(vkGetBufferMemoryRequirements) X(vkBindBufferMemory) \
	X(vkCreateImage) X(vkDestroyImage) X(vkGetImageMemoryRequirements) X(vkBindImageMemory) \
	X(vkCreateImageView) X(vkDestroyImageView) X(vkCreateSampler) X(vkDestroySampler) \
	X(vkCreateShaderModule) X(vkDestroyShaderModule) \
	X(vkCreateDescriptorSetLayout) X(vkDestroyDescriptorSetLayout) X(vkCreatePipelineLayout) X(vkDestroyPipelineLayout) \
	X(vkCreateDescriptorPool) X(vkDestroyDescriptorPool) X(vkResetDescriptorPool) \
	X(vkAllocateDescriptorSets) X(vkUpdateDescriptorSets) \
	X(vkCreatePipelineCache) X(vkDestroyPipelineCache) \
	X(vkCreateGraphicsPipelines) X(vkCreateComputePipelines) X(vkDestroyPipeline) \
	X(vkCreateCommandPool) X(vkDestroyCommandPool) X(vkResetCommandPool) X(vkAllocateCommandBuffers) \
	X(vkBeginCommandBuffer) X(vkEndCommandBuffer) \
	X(vkCreateFence) X(vkDestroyFence) X(vkWaitForFences) X(vkResetFences) X(vkCreateSemaphore) X(vkDestroySemaphore) \
	X(vkCmdPipelineBarrier2) X(vkCmdBeginRendering) X(vkCmdEndRendering) \
	X(vkCmdCopyBuffer) X(vkCmdCopyBufferToImage) X(vkCmdCopyImageToBuffer) X(vkCmdBlitImage) X(vkCmdClearColorImage) X(vkCmdClearDepthStencilImage) \
	X(vkCmdBindPipeline) X(vkCmdBindDescriptorSets) X(vkCmdBindVertexBuffers2) X(vkCmdBindIndexBuffer) \
	X(vkCmdDraw) X(vkCmdDrawIndexed) X(vkCmdDispatch) \
	X(vkCmdSetViewport) X(vkCmdSetScissor) X(vkCmdSetCullMode) X(vkCmdSetFrontFace) X(vkCmdSetPrimitiveTopology) \
	X(vkCmdSetDepthTestEnable) X(vkCmdSetDepthWriteEnable) X(vkCmdSetDepthCompareOp) X(vkCmdSetDepthBiasEnable) \
	X(vkCmdSetDepthBias) X(vkCmdSetStencilTestEnable) X(vkCmdSetStencilOp) X(vkCmdSetStencilCompareMask) \
	X(vkCmdSetStencilWriteMask) X(vkCmdSetStencilReference) X(vkCmdSetBlendConstants)

#define VULKAN_OPTIONAL_DEVICE_FUNCTIONS(X) \
	X(vkCreateSwapchainKHR) X(vkDestroySwapchainKHR) X(vkGetSwapchainImagesKHR) X(vkAcquireNextImageKHR) X(vkQueuePresentKHR)

namespace cdc::rhi::vulkan {

#define X(name) extern PFN_##name name;
VULKAN_GLOBAL_FUNCTIONS(X)
VULKAN_INSTANCE_FUNCTIONS(X)
VULKAN_OPTIONAL_INSTANCE_FUNCTIONS(X)
VULKAN_DEVICE_FUNCTIONS(X)
VULKAN_OPTIONAL_DEVICE_FUNCTIONS(X)
#undef X
extern PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr;

bool LoadGlobalFunctions(); // false without a Vulkan driver
bool LoadInstanceFunctions(VkInstance instance);
bool LoadDeviceFunctions(VkDevice device);

const char *ResultName(VkResult result);
// Says which call failed on stderr. True if it worked.
bool Check(VkResult result, const char *call);

}
