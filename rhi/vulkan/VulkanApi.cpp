#include "VulkanApi.h"
#include <cstdio>
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace cdc::rhi::vulkan {

#define X(name) PFN_##name name = nullptr;
VULKAN_GLOBAL_FUNCTIONS(X)
VULKAN_INSTANCE_FUNCTIONS(X)
VULKAN_OPTIONAL_INSTANCE_FUNCTIONS(X)
VULKAN_DEVICE_FUNCTIONS(X)
VULKAN_OPTIONAL_DEVICE_FUNCTIONS(X)
#undef X
PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr = nullptr;

bool LoadGlobalFunctions() {
	if (vkGetInstanceProcAddr)
		return true;
#ifdef _WIN32
	HMODULE loader = LoadLibraryExA("vulkan-1.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
	if (!loader)
		return false;
	auto find = reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(loader, "vkGetInstanceProcAddr"));
#else
	void *loader = dlopen("libvulkan.so.1", RTLD_NOW);
	if (!loader)
		return false;
	auto find = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(loader, "vkGetInstanceProcAddr"));
#endif
	if (!find)
		return false;
#define X(name) name = reinterpret_cast<PFN_##name>(find(nullptr, #name)); if (!name) return false;
	VULKAN_GLOBAL_FUNCTIONS(X)
#undef X
	vkGetInstanceProcAddr = find;
	return true;
}

bool LoadInstanceFunctions(VkInstance instance) {
#define X(name) name = reinterpret_cast<PFN_##name>(vkGetInstanceProcAddr(instance, #name)); if (!name) return false;
	VULKAN_INSTANCE_FUNCTIONS(X)
#undef X
#define X(name) name = reinterpret_cast<PFN_##name>(vkGetInstanceProcAddr(instance, #name));
	VULKAN_OPTIONAL_INSTANCE_FUNCTIONS(X)
#undef X
	return true;
}

bool LoadDeviceFunctions(VkDevice device) {
#define X(name) name = reinterpret_cast<PFN_##name>(vkGetDeviceProcAddr(device, #name)); if (!name) { std::fprintf(stderr, "Vulkan: no %s\n", #name); return false; }
	VULKAN_DEVICE_FUNCTIONS(X)
#undef X
#define X(name) name = reinterpret_cast<PFN_##name>(vkGetDeviceProcAddr(device, #name));
	VULKAN_OPTIONAL_DEVICE_FUNCTIONS(X)
#undef X
	return true;
}

const char *ResultName(VkResult result) {
	switch (result) {
#define X(name) case name: return #name;
	X(VK_SUCCESS) X(VK_NOT_READY) X(VK_TIMEOUT) X(VK_INCOMPLETE) X(VK_SUBOPTIMAL_KHR)
	X(VK_ERROR_OUT_OF_HOST_MEMORY) X(VK_ERROR_OUT_OF_DEVICE_MEMORY) X(VK_ERROR_INITIALIZATION_FAILED)
	X(VK_ERROR_DEVICE_LOST) X(VK_ERROR_MEMORY_MAP_FAILED) X(VK_ERROR_LAYER_NOT_PRESENT)
	X(VK_ERROR_EXTENSION_NOT_PRESENT) X(VK_ERROR_FEATURE_NOT_PRESENT) X(VK_ERROR_INCOMPATIBLE_DRIVER)
	X(VK_ERROR_TOO_MANY_OBJECTS) X(VK_ERROR_FORMAT_NOT_SUPPORTED) X(VK_ERROR_OUT_OF_POOL_MEMORY)
	X(VK_ERROR_SURFACE_LOST_KHR) X(VK_ERROR_OUT_OF_DATE_KHR) X(VK_ERROR_NATIVE_WINDOW_IN_USE_KHR)
#undef X
	default: return "an unknown error";
	}
}

bool Check(VkResult result, const char *call) {
	if (result >= 0)
		return true;
	std::fprintf(stderr, "Vulkan: %s failed with %s (%d)\n", call, ResultName(result), int(result));
	return false;
}

}
