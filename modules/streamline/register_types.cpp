#include "register_types.h"

#include "streamline_manager.h"
#include "streamline_vulkan_hooks.h"

#include "core/config/engine.h"

static StreamlineManager *streamline_manager = nullptr;

void initialize_streamline_module(ModuleInitializationLevel p_level) {
	if (p_level == MODULE_INITIALIZATION_LEVEL_CORE) {
		// Initialize SL before any Vulkan calls happen.
		// StreamlineVulkanHooks::initialize() loads sl.interposer.dll and calls slInit().
		StreamlineVulkanHooks::initialize();
	}

	if (p_level == MODULE_INITIALIZATION_LEVEL_SERVERS) {
		// Register the StreamlineManager singleton so it's accessible from GDScript/C#.
		GDREGISTER_CLASS(StreamlineManager);
		streamline_manager = memnew(StreamlineManager);
		Engine::get_singleton()->add_singleton(Engine::Singleton("StreamlineManager", StreamlineManager::get_singleton()));
	}
}

void uninitialize_streamline_module(ModuleInitializationLevel p_level) {
	if (p_level == MODULE_INITIALIZATION_LEVEL_SERVERS) {
		if (streamline_manager) {
			Engine::get_singleton()->remove_singleton("StreamlineManager");
			memdelete(streamline_manager);
			streamline_manager = nullptr;
		}
	}

	if (p_level == MODULE_INITIALIZATION_LEVEL_CORE) {
		StreamlineVulkanHooks::shutdown();
	}
}
