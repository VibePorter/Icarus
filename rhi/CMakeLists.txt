target_sources(dxhr PRIVATE
	Format.cpp
	ShaderTranslator.cpp
	vulkan/Memory.cpp
	vulkan/VulkanApi.cpp
	vulkan/VulkanDevice.cpp
	vulkan/VulkanResources.cpp
	vulkan/VulkanScreen.cpp)
target_include_directories(dxhr PRIVATE ../3rdParty/vulkan-headers)
