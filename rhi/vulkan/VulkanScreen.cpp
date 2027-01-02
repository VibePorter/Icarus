#ifdef _WIN32
#include <windows.h>
#endif
#include "VulkanDevice.h"
#ifdef _WIN32
#include "3rdParty/vulkan-headers/vulkan/vulkan_win32.h"
#endif
#include <algorithm>
#include <cstdio>

namespace cdc::rhi::vulkan {

void ChangeUse(VkCommandBuffer commands, VkImage image, VkImageAspectFlags aspect, ImageUse from, ImageUse to);

class VulkanScreen final : public Screen {
public:
	explicit VulkanScreen(VulkanDevice& device) : m_device(device) {}
	~VulkanScreen() override {
		m_device.WaitIdle();
		DestroySwapchain();
		if (m_surface)
			vkDestroySurfaceKHR(m_device.Instance(), m_surface, nullptr);
	}

	bool Init(void *window, uint32_t width, uint32_t height);
	Texture *Image() override { return m_image.Get(); }
	bool Resize(uint32_t width, uint32_t height) override;
	bool Present(bool vsync) override;

private:
	bool CreateSwapchain(bool vsync);
	void DestroySwapchain();

	VulkanDevice& m_device;
	VkSurfaceKHR m_surface = VK_NULL_HANDLE;
	VkSwapchainKHR m_swapchain = VK_NULL_HANDLE;
	VkExtent2D m_extent{};
	bool m_vsync = true;
	std::vector<VkImage> m_images;
	std::vector<VkSemaphore> m_rendered; // one for each image
	Ref<Texture> m_image;
};

bool VulkanScreen::Init(void *window, uint32_t width, uint32_t height) {
#ifdef _WIN32
	auto create = reinterpret_cast<PFN_vkCreateWin32SurfaceKHR>(vkGetInstanceProcAddr(m_device.Instance(), "vkCreateWin32SurfaceKHR"));
	if (!create || !vkCreateSwapchainKHR) {
		std::fprintf(stderr, "Vulkan: the driver can't show windows\n");
		return false;
	}
	VkWin32SurfaceCreateInfoKHR info{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
	info.hinstance = GetModuleHandleA(nullptr);
	info.hwnd = static_cast<HWND>(window);
	if (!Check(create(m_device.Instance(), &info, nullptr, &m_surface), "vkCreateWin32SurfaceKHR"))
		return false;
	VkBool32 supported = VK_FALSE;
	vkGetPhysicalDeviceSurfaceSupportKHR(m_device.Physical(), m_device.Family(), m_surface, &supported);
	if (!supported) {
		std::fprintf(stderr, "Vulkan: the graphics card can't show this window\n");
		return false;
	}
	return Resize(width, height);
#else
	return false;
#endif
}

bool VulkanScreen::Resize(uint32_t width, uint32_t height) {
	TextureDesc desc;
	desc.width = std::max(width, 1u);
	desc.height = std::max(height, 1u);
	desc.format = Format::BGRA8Unorm;
	desc.target = true;
	if (m_image && m_image->Desc().width == desc.width && m_image->Desc().height == desc.height)
		return true;
	auto image = Ref<Texture>::Own(m_device.CreateTexture(desc, nullptr));
	if (!image)
		return false;
	m_image = std::move(image);
	return true;
}

void VulkanScreen::DestroySwapchain() {
	for (VkSemaphore semaphore : m_rendered)
		vkDestroySemaphore(m_device.Handle(), semaphore, nullptr);
	m_rendered.clear();
	m_images.clear();
	if (m_swapchain)
		vkDestroySwapchainKHR(m_device.Handle(), m_swapchain, nullptr);
	m_swapchain = VK_NULL_HANDLE;
}

// False too while the window has no size
bool VulkanScreen::CreateSwapchain(bool vsync) {
	m_device.WaitIdle();
	DestroySwapchain();
	VkPhysicalDevice physical = m_device.Physical();
	VkSurfaceCapabilitiesKHR capabilities;
	if (!Check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical, m_surface, &capabilities), "vkGetPhysicalDeviceSurfaceCapabilitiesKHR"))
		return false;
	m_extent = capabilities.currentExtent;
	if (m_extent.width == UINT32_MAX)
		m_extent = {m_image->Desc().width, m_image->Desc().height};
	if (!m_extent.width || !m_extent.height)
		return false;

	uint32_t count = 0;
	vkGetPhysicalDeviceSurfaceFormatsKHR(physical, m_surface, &count, nullptr);
	std::vector<VkSurfaceFormatKHR> formats(count);
	vkGetPhysicalDeviceSurfaceFormatsKHR(physical, m_surface, &count, formats.data());
	if (formats.empty())
		return false;
	VkSurfaceFormatKHR format = formats[0];
	for (VkFormat wanted : {VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_B8G8R8A8_UNORM})
		for (auto& f : formats)
			if (f.format == wanted && f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
				format = f;
	vkGetPhysicalDeviceSurfacePresentModesKHR(physical, m_surface, &count, nullptr);
	std::vector<VkPresentModeKHR> modes(count);
	vkGetPhysicalDeviceSurfacePresentModesKHR(physical, m_surface, &count, modes.data());
	VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR; // always there
	if (!vsync)
		for (VkPresentModeKHR wanted : {VK_PRESENT_MODE_MAILBOX_KHR, VK_PRESENT_MODE_IMMEDIATE_KHR})
			if (std::find(modes.begin(), modes.end(), wanted) != modes.end())
				mode = wanted;

	VkSwapchainCreateInfoKHR info{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
	info.surface = m_surface;
	info.minImageCount = std::max(capabilities.minImageCount, 3u);
	if (capabilities.maxImageCount)
		info.minImageCount = std::min(info.minImageCount, capabilities.maxImageCount);
	info.imageFormat = format.format;
	info.imageColorSpace = format.colorSpace;
	info.imageExtent = m_extent;
	info.imageArrayLayers = 1;
	info.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	info.preTransform = capabilities.currentTransform;
	info.compositeAlpha = capabilities.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR
		? VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR : VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
	info.presentMode = mode;
	info.clipped = VK_TRUE;
	if (!Check(vkCreateSwapchainKHR(m_device.Handle(), &info, nullptr, &m_swapchain), "vkCreateSwapchainKHR"))
		return false;
	vkGetSwapchainImagesKHR(m_device.Handle(), m_swapchain, &count, nullptr);
	m_images.resize(count);
	vkGetSwapchainImagesKHR(m_device.Handle(), m_swapchain, &count, m_images.data());
	for (uint32_t i = 0; i < count; i++) {
		VkSemaphoreCreateInfo semaphore{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
		VkSemaphore rendered = VK_NULL_HANDLE;
		if (!Check(vkCreateSemaphore(m_device.Handle(), &semaphore, nullptr, &rendered), "vkCreateSemaphore"))
			return false;
		m_rendered.push_back(rendered);
	}
	m_vsync = vsync;
	return true;
}

bool VulkanScreen::Present(bool vsync) {
	m_device.EndRendering();
	VkSurfaceCapabilitiesKHR capabilities{};
	vkGetPhysicalDeviceSurfaceCapabilitiesKHR(m_device.Physical(), m_surface, &capabilities);
	const VkExtent2D now = capabilities.currentExtent;
	if (!now.width || !now.height) { // minimized
		m_device.Flush();
		return true;
	}
	const bool changed = now.width != UINT32_MAX && (now.width != m_extent.width || now.height != m_extent.height);
	if ((!m_swapchain || changed || vsync != m_vsync) && !CreateSwapchain(vsync))
		return false;

	uint32_t index = 0;
	VkSemaphore acquired = m_device.Current().acquired;
	VkResult result = vkAcquireNextImageKHR(m_device.Handle(), m_swapchain, UINT64_MAX, acquired, VK_NULL_HANDLE, &index);
	if (result == VK_ERROR_OUT_OF_DATE_KHR) {
		if (!CreateSwapchain(vsync))
			return false;
		acquired = m_device.Current().acquired; // that began a new batch
		result = vkAcquireNextImageKHR(m_device.Handle(), m_swapchain, UINT64_MAX, acquired, VK_NULL_HANDLE, &index);
	}
	if (!Check(result, "vkAcquireNextImageKHR")) {
		m_device.Flush();
		return false;
	}

	VkCommandBuffer commands = m_device.Commands();
	auto& image = static_cast<VulkanTexture&>(*m_image.Get());
	m_device.Use(commands, image, ImageUse::CopyFrom);
	ChangeUse(commands, m_images[index], VK_IMAGE_ASPECT_COLOR_BIT, ImageUse::None, ImageUse::CopyTo);
	VkImageBlit region{};
	region.srcSubresource = region.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
	region.srcOffsets[1] = {int32_t(image.Desc().width), int32_t(image.Desc().height), 1};
	region.dstOffsets[1] = {int32_t(m_extent.width), int32_t(m_extent.height), 1};
	vkCmdBlitImage(commands, image.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, m_images[index], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
		1, &region, VK_FILTER_LINEAR);
	ChangeUse(commands, m_images[index], VK_IMAGE_ASPECT_COLOR_BIT, ImageUse::CopyTo, ImageUse::Present);

	const VulkanDevice::Presenting presenting{acquired, m_rendered[index]};
	if (!m_device.Submit(&presenting))
		return false;
	VkPresentInfoKHR info{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
	info.waitSemaphoreCount = 1;
	info.pWaitSemaphores = &presenting.rendered;
	info.swapchainCount = 1;
	info.pSwapchains = &m_swapchain;
	info.pImageIndices = &index;
	result = vkQueuePresentKHR(m_device.Queue(), &info);
	if (result == VK_ERROR_OUT_OF_DATE_KHR) {
		m_extent = {}; // the next one makes a new swapchain
		return true;
	}
	return Check(result, "vkQueuePresentKHR");
}

std::unique_ptr<Screen> VulkanDevice::CreateScreen(void *window, uint32_t width, uint32_t height) {
	auto screen = std::make_unique<VulkanScreen>(*this);
	if (!screen->Init(window, width, height))
		return nullptr;
	return screen;
}

}
