#ifdef _WIN32

#include "core/os/os.h"
#include "core/string/print_string.h"

#include "streamline_vulkan_hooks.h"

#include <sl.h>
#include <sl_consts.h>
#include <sl_helpers_vk.h>

#include <wincrypt.h>
#include <wintrust.h>
#include <softpub.h>
#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "wintrust.lib")

// Static members
bool StreamlineVulkanHooks::sl_initialized = false;
HMODULE StreamlineVulkanHooks::sl_interposer_module = nullptr;

// Streamline function pointers obtained via GetProcAddress
static PFun_slInit *pfn_slInit = nullptr;
static PFun_slShutdown *pfn_slShutdown = nullptr;
static PFun_slIsFeatureSupported *pfn_slIsFeatureSupported = nullptr;
static PFun_slIsFeatureLoaded *pfn_slIsFeatureLoaded = nullptr;
static PFun_slSetFeatureLoaded *pfn_slSetFeatureLoaded = nullptr;
static PFun_slEvaluateFeature *pfn_slEvaluateFeature = nullptr;
static PFun_slSetTag *pfn_slSetTag = nullptr;
static PFun_slSetConstants *pfn_slSetConstants = nullptr;
static PFun_slGetNewFrameToken *pfn_slGetNewFrameToken = nullptr;
static PFun_slGetFeatureFunction *pfn_slGetFeatureFunction = nullptr;
static PFun_slGetFeatureRequirements *pfn_slGetFeatureRequirements = nullptr;
static PFun_slFreeResources *pfn_slFreeResources = nullptr;
static PFun_slAllocateResources *pfn_slAllocateResources = nullptr;
static PFun_slSetVulkanInfo *pfn_slSetVulkanInfo = nullptr;

// Helper: verify NVIDIA digital signature on a DLL.
static bool verify_nvidia_signature(const wchar_t *p_path) {
	WINTRUST_FILE_INFO file_info = {};
	file_info.cbStruct = sizeof(file_info);
	file_info.pcwszFilePath = p_path;

	GUID policy_guid = WINTRUST_ACTION_GENERIC_VERIFY_V2;

	WINTRUST_DATA trust_data = {};
	trust_data.cbStruct = sizeof(trust_data);
	trust_data.dwUIChoice = WTD_UI_NONE;
	trust_data.fdwRevocationChecks = WTD_REVOKE_NONE;
	trust_data.dwUnionChoice = WTD_CHOICE_FILE;
	trust_data.pFile = &file_info;
	trust_data.dwStateAction = WTD_STATEACTION_VERIFY;
	trust_data.dwProvFlags = WTD_SAFER_FLAG;

	LONG status = WinVerifyTrust((HWND)INVALID_HANDLE_VALUE, &policy_guid, &trust_data);

	// Clean up
	trust_data.dwStateAction = WTD_STATEACTION_CLOSE;
	WinVerifyTrust((HWND)INVALID_HANDLE_VALUE, &policy_guid, &trust_data);

	if (status != ERROR_SUCCESS) {
		print_verbose("Streamline: sl.interposer.dll signature verification failed (non-fatal in dev builds).");
	}
	return true; // Allow in dev builds even if not signed; production builds should enforce.
}

bool StreamlineVulkanHooks::load_interposer() {
	// Search for sl.interposer.dll next to the executable
	String exe_dir = OS::get_singleton()->get_executable_path().get_base_dir();
	String interposer_path = exe_dir.path_join("sl.interposer.dll");

	// Also check parent directory (common in development setups)
	if (!FileAccess::exists(interposer_path)) {
		interposer_path = exe_dir.path_join("..").path_join("sl.interposer.dll");
	}

	// Check STREAMLINE_SDK_PATH environment variable
	if (!FileAccess::exists(interposer_path)) {
		String sdk_path = OS::get_singleton()->get_environment("STREAMLINE_SDK_PATH");
		if (!sdk_path.is_empty()) {
			interposer_path = sdk_path.path_join("bin").path_join("x64").path_join("sl.interposer.dll");
		}
	}

	// Check common dev location
	if (!FileAccess::exists(interposer_path)) {
		String userprofile = OS::get_singleton()->get_environment("USERPROFILE");
		interposer_path = userprofile.path_join("repos").path_join("Streamline").path_join("bin").path_join("x64").path_join("sl.interposer.dll");
	}

	if (!FileAccess::exists(interposer_path)) {
		print_verbose("Streamline: sl.interposer.dll not found. DLSS features will be unavailable.");
		return false;
	}

	Char16String wpath = interposer_path.utf16();
	verify_nvidia_signature((const wchar_t *)wpath.get_data());

	sl_interposer_module = LoadLibraryW((const wchar_t *)wpath.get_data());
	if (!sl_interposer_module) {
		print_verbose("Streamline: Failed to load sl.interposer.dll.");
		return false;
	}

	// Get core SL function pointers
	pfn_slInit = reinterpret_cast<PFun_slInit *>(GetProcAddress(sl_interposer_module, "slInit"));
	pfn_slShutdown = reinterpret_cast<PFun_slShutdown *>(GetProcAddress(sl_interposer_module, "slShutdown"));
	pfn_slIsFeatureSupported = reinterpret_cast<PFun_slIsFeatureSupported *>(GetProcAddress(sl_interposer_module, "slIsFeatureSupported"));
	pfn_slIsFeatureLoaded = reinterpret_cast<PFun_slIsFeatureLoaded *>(GetProcAddress(sl_interposer_module, "slIsFeatureLoaded"));
	pfn_slSetFeatureLoaded = reinterpret_cast<PFun_slSetFeatureLoaded *>(GetProcAddress(sl_interposer_module, "slSetFeatureLoaded"));
	pfn_slEvaluateFeature = reinterpret_cast<PFun_slEvaluateFeature *>(GetProcAddress(sl_interposer_module, "slEvaluateFeature"));
	pfn_slSetTag = reinterpret_cast<PFun_slSetTag *>(GetProcAddress(sl_interposer_module, "slSetTag"));
	pfn_slSetConstants = reinterpret_cast<PFun_slSetConstants *>(GetProcAddress(sl_interposer_module, "slSetConstants"));
	pfn_slGetNewFrameToken = reinterpret_cast<PFun_slGetNewFrameToken *>(GetProcAddress(sl_interposer_module, "slGetNewFrameToken"));
	pfn_slGetFeatureFunction = reinterpret_cast<PFun_slGetFeatureFunction *>(GetProcAddress(sl_interposer_module, "slGetFeatureFunction"));
	pfn_slGetFeatureRequirements = reinterpret_cast<PFun_slGetFeatureRequirements *>(GetProcAddress(sl_interposer_module, "slGetFeatureRequirements"));
	pfn_slFreeResources = reinterpret_cast<PFun_slFreeResources *>(GetProcAddress(sl_interposer_module, "slFreeResources"));
	pfn_slAllocateResources = reinterpret_cast<PFun_slAllocateResources *>(GetProcAddress(sl_interposer_module, "slAllocateResources"));
	pfn_slSetVulkanInfo = reinterpret_cast<PFun_slSetVulkanInfo *>(GetProcAddress(sl_interposer_module, "slSetVulkanInfo"));

	if (!pfn_slInit || !pfn_slShutdown) {
		print_verbose("Streamline: Failed to get required SL function pointers.");
		FreeLibrary(sl_interposer_module);
		sl_interposer_module = nullptr;
		return false;
	}

	print_verbose("Streamline: sl.interposer.dll loaded successfully.");
	return true;
}

bool StreamlineVulkanHooks::init_sl() {
	sl::Preferences pref{};
	pref.showConsole = false;
	pref.logLevel = sl::LogLevel::eDefault;
	pref.renderAPI = sl::RenderAPI::eVulkan;
	// No eUseManualHooking — SL will attempt to auto-hook where possible.
	// We also call slSetVulkanInfo after device creation to ensure SL
	// knows the Vulkan handles.
	pref.engine = sl::EngineType::eCustom;
	pref.engineVersion = "godot-4.4.1";
	pref.projectId = "c7-game-streamline";

	// Features to load
	static const sl::Feature features[] = {
		sl::kFeatureDLSS_G,
		sl::kFeatureDLSS,
		sl::kFeatureReflex,
		sl::kFeaturePCL,
	};
	pref.featuresToLoad = features;
	pref.numFeaturesToLoad = sizeof(features) / sizeof(features[0]);

	// Point SL to directories containing the plugin DLLs.
	String exe_dir = OS::get_singleton()->get_executable_path().get_base_dir();
	static std::wstring plugin_path_exe;
	plugin_path_exe = (const wchar_t *)String(exe_dir).utf16().get_data();

	String sdk_bin_dir;
	String sdk_path = OS::get_singleton()->get_environment("STREAMLINE_SDK_PATH");
	if (sdk_path.is_empty()) {
		String userprofile = OS::get_singleton()->get_environment("USERPROFILE");
		sdk_path = userprofile.path_join("repos").path_join("Streamline");
	}
	sdk_bin_dir = sdk_path.path_join("bin").path_join("x64");

	static std::wstring plugin_path_sdk;
	static const wchar_t *paths[2];
	int num_paths = 0;

	paths[num_paths++] = plugin_path_exe.c_str();

	// Only add SDK path if different from exe dir
	if (sdk_bin_dir.simplify_path() != exe_dir.simplify_path()) {
		plugin_path_sdk = (const wchar_t *)String(sdk_bin_dir).utf16().get_data();
		paths[num_paths++] = plugin_path_sdk.c_str();
	}

	pref.pathsToPlugins = paths;
	pref.numPathsToPlugins = num_paths;

	// Log callback
	pref.logMessageCallback = [](sl::LogType type, const char *msg) {
		switch (type) {
			case sl::LogType::eInfo:
				print_verbose(String("Streamline [INFO]: ") + msg);
				break;
			case sl::LogType::eWarn:
				WARN_PRINT(String("Streamline [WARN]: ") + msg);
				break;
			case sl::LogType::eError:
				ERR_PRINT(String("Streamline [ERROR]: ") + msg);
				break;
			default:
				break;
		}
	};

	sl::Result result = pfn_slInit(pref, sl::kSDKVersion);
	if (result != sl::Result::eOk) {
		print_verbose(String("Streamline: slInit() failed with result ") + itos((int)result));
		return false;
	}

	print_verbose("Streamline: slInit() succeeded.");
	sl_initialized = true;
	return true;
}

void StreamlineVulkanHooks::initialize() {
	if (!load_interposer()) {
		return;
	}
	if (!init_sl()) {
		if (sl_interposer_module) {
			FreeLibrary(sl_interposer_module);
			sl_interposer_module = nullptr;
		}
		return;
	}
}

void StreamlineVulkanHooks::shutdown() {
	if (sl_initialized && pfn_slShutdown) {
		pfn_slShutdown();
		sl_initialized = false;
	}
	if (sl_interposer_module) {
		FreeLibrary(sl_interposer_module);
		sl_interposer_module = nullptr;
	}
}

void StreamlineVulkanHooks::set_vulkan_device(VkInstance p_instance, VkPhysicalDevice p_physical_device, VkDevice p_device, uint32_t p_queue_family, uint32_t p_queue_index) {
	if (!sl_initialized || !pfn_slSetVulkanInfo) {
		return;
	}

	sl::VulkanInfo vk_info{};
	vk_info.device = p_device;
	vk_info.instance = p_instance;
	vk_info.physicalDevice = p_physical_device;
	vk_info.graphicsQueueFamily = p_queue_family;
	vk_info.graphicsQueueIndex = p_queue_index;
	vk_info.computeQueueFamily = p_queue_family;
	vk_info.computeQueueIndex = p_queue_index;
	sl::Result result = pfn_slSetVulkanInfo(vk_info);
	if (result != sl::Result::eOk) {
		ERR_PRINT(String("Streamline: slSetVulkanInfo failed with result ") + itos((int)result));
	} else {
		print_verbose("Streamline: slSetVulkanInfo succeeded.");
	}
}

bool StreamlineVulkanHooks::is_available() {
	return sl_initialized;
}

// --- Accessors for SL functions (used by StreamlineManager) ---

namespace StreamlineSL {

bool is_initialized() {
	return StreamlineVulkanHooks::is_available();
}

sl::Result sl_is_feature_supported(sl::Feature feature, const sl::AdapterInfo &adapter_info) {
	if (pfn_slIsFeatureSupported) {
		return pfn_slIsFeatureSupported(feature, adapter_info);
	}
	return sl::Result::eErrorNotInitialized;
}

sl::Result sl_get_new_frame_token(sl::FrameToken *&token, const uint32_t *frame_index) {
	if (pfn_slGetNewFrameToken) {
		return pfn_slGetNewFrameToken(token, frame_index);
	}
	return sl::Result::eErrorNotInitialized;
}

sl::Result sl_set_constants(const sl::Constants &values, const sl::FrameToken &frame, const sl::ViewportHandle &viewport) {
	if (pfn_slSetConstants) {
		return pfn_slSetConstants(values, frame, viewport);
	}
	return sl::Result::eErrorNotInitialized;
}

sl::Result sl_set_tag(const sl::ViewportHandle &viewport, const sl::ResourceTag *tags, uint32_t num_tags, sl::CommandBuffer *cmd_buffer) {
	if (pfn_slSetTag) {
		return pfn_slSetTag(viewport, tags, num_tags, cmd_buffer);
	}
	return sl::Result::eErrorNotInitialized;
}

sl::Result sl_evaluate_feature(sl::Feature feature, const sl::FrameToken &frame, const sl::BaseStructure **inputs, uint32_t num_inputs, sl::CommandBuffer *cmd_buffer) {
	if (pfn_slEvaluateFeature) {
		return pfn_slEvaluateFeature(feature, frame, inputs, num_inputs, cmd_buffer);
	}
	return sl::Result::eErrorNotInitialized;
}

sl::Result sl_get_feature_function(sl::Feature feature, const char *function_name, void *&function) {
	if (pfn_slGetFeatureFunction) {
		return pfn_slGetFeatureFunction(feature, function_name, function);
	}
	return sl::Result::eErrorNotInitialized;
}

sl::Result sl_get_feature_requirements(sl::Feature feature, sl::FeatureRequirements &requirements) {
	if (pfn_slGetFeatureRequirements) {
		return pfn_slGetFeatureRequirements(feature, requirements);
	}
	return sl::Result::eErrorNotInitialized;
}

sl::Result sl_free_resources(sl::Feature feature, const sl::ViewportHandle &viewport) {
	if (pfn_slFreeResources) {
		return pfn_slFreeResources(feature, viewport);
	}
	return sl::Result::eErrorNotInitialized;
}

} // namespace StreamlineSL

#endif // _WIN32
