#ifndef STREAMLINE_VULKAN_HOOKS_H
#define STREAMLINE_VULKAN_HOOKS_H

#ifdef _WIN32

#include <windows.h>
// Undefine Windows macros that conflict with Godot type names.
#undef MemoryBarrier
#include <vulkan/vulkan.h>

// Manages Streamline SDK lifecycle.
// Loads sl.interposer.dll, calls slInit, and provides Vulkan device info
// to SL via slSetVulkanInfo after Godot creates the Vulkan device.
class StreamlineVulkanHooks {
public:
	// Module lifecycle — called from register_types.cpp
	static void initialize();
	static void shutdown();

	static bool is_available();

	// Call after Godot's Vulkan device is created to inform Streamline.
	static void set_vulkan_device(VkInstance p_instance, VkPhysicalDevice p_physical_device, VkDevice p_device, uint32_t p_queue_family, uint32_t p_queue_index);

private:
	static bool sl_initialized;
	static HMODULE sl_interposer_module;

	static bool load_interposer();
	static bool init_sl();
};

#else // !_WIN32

// Stub for non-Windows platforms.
class StreamlineVulkanHooks {
public:
	static void initialize() {}
	static void shutdown() {}
	static bool is_available() { return false; }
	static void set_vulkan_device(void *, void *, void *, unsigned, unsigned) {}
};

#endif // _WIN32

#endif // STREAMLINE_VULKAN_HOOKS_H
