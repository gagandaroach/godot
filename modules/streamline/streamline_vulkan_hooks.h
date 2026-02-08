#ifndef STREAMLINE_VULKAN_HOOKS_H
#define STREAMLINE_VULKAN_HOOKS_H

#ifdef _WIN32

#include "drivers/vulkan/vulkan_hooks.h"

#include <windows.h>
// Undefine Windows macros that conflict with Godot type names.
#undef MemoryBarrier
#include <vulkan/vulkan.h>

// Streamline Vulkan proxy function pointers.
// These are obtained from sl.interposer.dll and used to route
// mandatory Vulkan calls through Streamline's interception layer.
struct StreamlineVulkanProxies {
	// Instance-level proxies (obtained via vkGetInstanceProcAddrProxy)
	PFN_vkCreateInstance vkCreateInstanceProxy = nullptr;
	PFN_vkCreateDevice vkCreateDeviceProxy = nullptr;
	PFN_vkCreateWin32SurfaceKHR vkCreateWin32SurfaceKHRProxy = nullptr;
	PFN_vkDestroySurfaceKHR vkDestroySurfaceKHRProxy = nullptr;

	// Device-level proxies (obtained via vkGetDeviceProcAddrProxy)
	PFN_vkCreateSwapchainKHR vkCreateSwapchainKHRProxy = nullptr;
	PFN_vkDestroySwapchainKHR vkDestroySwapchainKHRProxy = nullptr;
	PFN_vkGetSwapchainImagesKHR vkGetSwapchainImagesKHRProxy = nullptr;
	PFN_vkAcquireNextImageKHR vkAcquireNextImageKHRProxy = nullptr;
	PFN_vkQueuePresentKHR vkQueuePresentKHRProxy = nullptr;
	PFN_vkDeviceWaitIdle vkDeviceWaitIdleProxy = nullptr;
};

// Implements Godot's VulkanHooks interface to intercept VkInstance/VkDevice
// creation and route them through Streamline's proxy functions.
class StreamlineVulkanHooks : public VulkanHooks {
public:
	// Module lifecycle — called from register_types.cpp
	static void initialize();
	static void shutdown();

	static bool is_available();
	static StreamlineVulkanProxies &get_proxies();

	// VulkanHooks interface
	virtual bool create_vulkan_instance(const VkInstanceCreateInfo *p_vulkan_create_info, VkInstance *r_instance) override;
	virtual bool get_physical_device(VkPhysicalDevice *r_device) override;
	virtual bool create_vulkan_device(const VkDeviceCreateInfo *p_device_create_info, VkDevice *r_device) override;
	virtual void set_direct_queue_family_and_index(uint32_t p_queue_family_index, uint32_t p_queue_index) override;

private:
	static bool sl_initialized;
	static HMODULE sl_interposer_module;
	static StreamlineVulkanProxies proxies;
	static PFN_vkGetInstanceProcAddr vkGetInstanceProcAddrProxy;
	static PFN_vkGetDeviceProcAddr vkGetDeviceProcAddrProxy;
	static VkInstance cached_instance;
	static VkPhysicalDevice cached_physical_device;
	static VkDevice cached_device;
	static uint32_t queue_family_index;
	static uint32_t queue_index;

	static bool load_interposer();
	static bool init_sl();
	static void resolve_device_proxies();
};

#else // !_WIN32

// Stub for non-Windows platforms.
class StreamlineVulkanHooks {
public:
	static void initialize() {}
	static void shutdown() {}
	static bool is_available() { return false; }
};

#endif // _WIN32

#endif // STREAMLINE_VULKAN_HOOKS_H
