#include "streamline_manager.h"
#include "streamline_vulkan_hooks.h"

#include "core/string/print_string.h"

#ifdef _WIN32
#include <sl.h>
#include <sl_consts.h>
#include <sl_dlss.h>
#include <sl_dlss_g.h>
#include <sl_reflex.h>
#include <sl_pcl.h>
#endif

StreamlineManager *StreamlineManager::singleton = nullptr;

// Forward declarations for SL wrapper functions in streamline_vulkan_hooks.cpp
#ifdef _WIN32
namespace StreamlineSL {
bool is_initialized();
sl::Result sl_is_feature_supported(sl::Feature feature, const sl::AdapterInfo &adapter_info);
sl::Result sl_get_new_frame_token(sl::FrameToken *&token, const uint32_t *frame_index);
sl::Result sl_set_constants(const sl::Constants &values, const sl::FrameToken &frame, const sl::ViewportHandle &viewport);
sl::Result sl_set_tag(const sl::ViewportHandle &viewport, const sl::ResourceTag *tags, uint32_t num_tags, sl::CommandBuffer *cmd_buffer);
sl::Result sl_evaluate_feature(sl::Feature feature, const sl::FrameToken &frame, const sl::BaseStructure **inputs, uint32_t num_inputs, sl::CommandBuffer *cmd_buffer);
sl::Result sl_get_feature_function(sl::Feature feature, const char *function_name, void *&function);
sl::Result sl_get_feature_requirements(sl::Feature feature, sl::FeatureRequirements &requirements);
sl::Result sl_free_resources(sl::Feature feature, const sl::ViewportHandle &viewport);
} // namespace StreamlineSL
#endif

void StreamlineManager::_bind_methods() {
	// Availability
	ClassDB::bind_method(D_METHOD("is_streamline_available"), &StreamlineManager::is_streamline_available);
	ClassDB::bind_method(D_METHOD("is_dlss_fg_available"), &StreamlineManager::is_dlss_fg_available);
	ClassDB::bind_method(D_METHOD("is_dlss_sr_available"), &StreamlineManager::is_dlss_sr_available);
	ClassDB::bind_method(D_METHOD("is_reflex_available"), &StreamlineManager::is_reflex_available);

	// DLSS Frame Generation
	ClassDB::bind_method(D_METHOD("set_dlss_fg_enabled", "enabled"), &StreamlineManager::set_dlss_fg_enabled);
	ClassDB::bind_method(D_METHOD("get_dlss_fg_enabled"), &StreamlineManager::get_dlss_fg_enabled);
	ClassDB::bind_method(D_METHOD("get_dlss_fg_status"), &StreamlineManager::get_dlss_fg_status);

	// DLSS Super Resolution
	ClassDB::bind_method(D_METHOD("set_dlss_sr_mode", "mode"), &StreamlineManager::set_dlss_sr_mode);
	ClassDB::bind_method(D_METHOD("get_dlss_sr_mode"), &StreamlineManager::get_dlss_sr_mode);
	ClassDB::bind_method(D_METHOD("get_dlss_sr_optimal_settings", "mode"), &StreamlineManager::get_dlss_sr_optimal_settings);

	// Reflex
	ClassDB::bind_method(D_METHOD("set_reflex_mode", "mode"), &StreamlineManager::set_reflex_mode);
	ClassDB::bind_method(D_METHOD("get_reflex_mode"), &StreamlineManager::get_reflex_mode);
	ClassDB::bind_method(D_METHOD("get_reflex_stats"), &StreamlineManager::get_reflex_stats);

	// Constants for modes
	BIND_CONSTANT(0); // Off mode is 0 for all features

	ADD_SIGNAL(MethodInfo("feature_availability_changed"));
}

StreamlineManager::StreamlineManager() {
	singleton = this;
}

StreamlineManager::~StreamlineManager() {
#ifdef _WIN32
	if (StreamlineSL::is_initialized()) {
		sl::ViewportHandle viewport(0);
		StreamlineSL::sl_free_resources(sl::kFeatureDLSS, viewport);
		StreamlineSL::sl_free_resources(sl::kFeatureDLSS_G, viewport);
	}
#endif
	singleton = nullptr;
}

void StreamlineManager::query_feature_availability() {
#ifdef _WIN32
	if (features_queried || !StreamlineSL::is_initialized()) {
		return;
	}

	sl::AdapterInfo adapter_info{};
	// Use default adapter (no LUID specified = check general compatibility)

	dlss_fg_available = (StreamlineSL::sl_is_feature_supported(sl::kFeatureDLSS_G, adapter_info) == sl::Result::eOk);
	dlss_sr_available = (StreamlineSL::sl_is_feature_supported(sl::kFeatureDLSS, adapter_info) == sl::Result::eOk);
	reflex_available = (StreamlineSL::sl_is_feature_supported(sl::kFeatureReflex, adapter_info) == sl::Result::eOk);
	pcl_available = (StreamlineSL::sl_is_feature_supported(sl::kFeaturePCL, adapter_info) == sl::Result::eOk);
	features_queried = true;

	print_verbose(String("Streamline features - DLSS-FG: ") + (dlss_fg_available ? "available" : "unavailable") +
			", DLSS-SR: " + (dlss_sr_available ? "available" : "unavailable") +
			", Reflex: " + (reflex_available ? "available" : "unavailable") +
			", PCL: " + (pcl_available ? "available" : "unavailable"));
#endif
}

bool StreamlineManager::is_streamline_available() const {
#ifdef _WIN32
	return StreamlineVulkanHooks::is_available();
#else
	return false;
#endif
}

bool StreamlineManager::is_dlss_fg_available() {
	query_feature_availability();
	return dlss_fg_available;
}

bool StreamlineManager::is_dlss_sr_available() {
	query_feature_availability();
	return dlss_sr_available;
}

bool StreamlineManager::is_reflex_available() {
	query_feature_availability();
	return reflex_available;
}

// --- DLSS Frame Generation ---

void StreamlineManager::set_dlss_fg_enabled(bool p_enabled) {
#ifdef _WIN32
	if (!StreamlineSL::is_initialized()) {
		return;
	}
	query_feature_availability();
	if (!dlss_fg_available) {
		WARN_PRINT("Streamline: DLSS Frame Generation is not available on this system.");
		return;
	}

	dlss_fg_enabled = p_enabled;

	// DLSS-FG requires Reflex to be active
	if (p_enabled && reflex_mode == 0) {
		set_reflex_mode(1); // Enable low latency mode
	}

	// Set DLSS-G options via feature function
	void *fn = nullptr;
	if (StreamlineSL::sl_get_feature_function(sl::kFeatureDLSS_G, "slDLSSGSetOptions", fn) == sl::Result::eOk && fn) {
		auto slDLSSGSetOptions_fn = reinterpret_cast<PFun_slDLSSGSetOptions *>(fn);

		sl::DLSSGOptions opts{};
		opts.mode = p_enabled ? sl::DLSSGMode::eOn : sl::DLSSGMode::eOff;
		opts.numFramesToGenerate = 1; // 2x frame multiplier
		opts.flags |= sl::DLSSGFlags::eRetainResourcesWhenOff;

		sl::ViewportHandle viewport(0);
		sl::Result result = slDLSSGSetOptions_fn(viewport, opts);
		if (result != sl::Result::eOk) {
			ERR_PRINT(String("Streamline: slDLSSGSetOptions failed with result ") + itos((int)result));
		} else {
			print_verbose(String("Streamline: DLSS-FG ") + (p_enabled ? "enabled" : "disabled"));
		}
	}
#endif
}

bool StreamlineManager::get_dlss_fg_enabled() const {
	return dlss_fg_enabled;
}

Dictionary StreamlineManager::get_dlss_fg_status() {
	Dictionary result;
#ifdef _WIN32
	if (!StreamlineSL::is_initialized() || !dlss_fg_available) {
		result["available"] = false;
		result["enabled"] = false;
		result["status"] = "unavailable";
		return result;
	}

	void *fn = nullptr;
	if (StreamlineSL::sl_get_feature_function(sl::kFeatureDLSS_G, "slDLSSGGetState", fn) == sl::Result::eOk && fn) {
		auto slDLSSGGetState_fn = reinterpret_cast<PFun_slDLSSGGetState *>(fn);

		sl::DLSSGState state{};
		sl::ViewportHandle viewport(0);
		slDLSSGGetState_fn(viewport, state, nullptr);

		result["available"] = true;
		result["enabled"] = dlss_fg_enabled;
		result["estimatedVRAMUsageMB"] = (int)(state.estimatedVRAMUsageInBytes / (1024 * 1024));
		result["minWidthOrHeight"] = (int)state.minWidthOrHeight;
		result["numFramesActuallyPresented"] = (int)state.numFramesActuallyPresented;
		result["numFramesToGenerateMax"] = (int)state.numFramesToGenerateMax;
		result["status_code"] = (int)state.status;
		result["status"] = ((int)state.status == 0) ? "ok" : "error";
	} else {
		result["available"] = dlss_fg_available;
		result["enabled"] = dlss_fg_enabled;
		result["status"] = "query_failed";
	}
#else
	result["available"] = false;
	result["enabled"] = false;
	result["status"] = "not_windows";
#endif
	return result;
}

// --- DLSS Super Resolution ---

void StreamlineManager::set_dlss_sr_mode(int p_mode) {
#ifdef _WIN32
	if (!StreamlineSL::is_initialized()) {
		return;
	}
	query_feature_availability();
	if (!dlss_sr_available && p_mode != 0) {
		WARN_PRINT("Streamline: DLSS Super Resolution is not available on this system.");
		return;
	}

	dlss_sr_mode = p_mode;

	void *fn = nullptr;
	if (StreamlineSL::sl_get_feature_function(sl::kFeatureDLSS, "slDLSSSetOptions", fn) == sl::Result::eOk && fn) {
		auto slDLSSSetOptions_fn = reinterpret_cast<PFun_slDLSSSetOptions *>(fn);

		sl::DLSSOptions opts{};
		opts.mode = static_cast<sl::DLSSMode>(p_mode);

		// Get display size from the viewport (for output dimensions)
		// These will be set properly when the resource tagger runs
		opts.outputWidth = sl::INVALID_UINT;
		opts.outputHeight = sl::INVALID_UINT;
		opts.colorBuffersHDR = sl::Boolean::eFalse;

		sl::ViewportHandle viewport(0);
		sl::Result result = slDLSSSetOptions_fn(viewport, opts);
		if (result != sl::Result::eOk) {
			ERR_PRINT(String("Streamline: slDLSSSetOptions failed with result ") + itos((int)result));
		} else {
			print_verbose(String("Streamline: DLSS-SR mode set to ") + itos(p_mode));
		}
	}
#endif
}

int StreamlineManager::get_dlss_sr_mode() const {
	return dlss_sr_mode;
}

Dictionary StreamlineManager::get_dlss_sr_optimal_settings(int p_mode) {
	Dictionary result;
#ifdef _WIN32
	if (!StreamlineSL::is_initialized() || !dlss_sr_available) {
		result["supported"] = false;
		return result;
	}

	void *fn = nullptr;
	if (StreamlineSL::sl_get_feature_function(sl::kFeatureDLSS, "slDLSSGetOptimalSettings", fn) == sl::Result::eOk && fn) {
		auto slDLSSGetOptimalSettings_fn = reinterpret_cast<PFun_slDLSSGetOptimalSettings *>(fn);

		sl::DLSSOptions opts{};
		opts.mode = static_cast<sl::DLSSMode>(p_mode);
		// Caller should set outputWidth/outputHeight for meaningful results
		// For now return what SL gives us with defaults

		sl::DLSSOptimalSettings settings{};
		sl::Result res = slDLSSGetOptimalSettings_fn(opts, settings);

		if (res == sl::Result::eOk) {
			result["supported"] = true;
			result["optimalRenderWidth"] = (int)settings.optimalRenderWidth;
			result["optimalRenderHeight"] = (int)settings.optimalRenderHeight;
			result["optimalSharpness"] = settings.optimalSharpness;
			result["renderWidthMin"] = (int)settings.renderWidthMin;
			result["renderHeightMin"] = (int)settings.renderHeightMin;
			result["renderWidthMax"] = (int)settings.renderWidthMax;
			result["renderHeightMax"] = (int)settings.renderHeightMax;
		} else {
			result["supported"] = false;
		}
	} else {
		result["supported"] = false;
	}
#else
	result["supported"] = false;
#endif
	return result;
}

// --- Reflex ---

void StreamlineManager::set_reflex_mode(int p_mode) {
#ifdef _WIN32
	if (!StreamlineSL::is_initialized()) {
		return;
	}
	query_feature_availability();
	if (!reflex_available && p_mode != 0) {
		WARN_PRINT("Streamline: Reflex is not available on this system.");
		return;
	}

	reflex_mode = p_mode;

	void *fn = nullptr;
	if (StreamlineSL::sl_get_feature_function(sl::kFeatureReflex, "slReflexSetOptions", fn) == sl::Result::eOk && fn) {
		auto slReflexSetOptions_fn = reinterpret_cast<PFun_slReflexSetOptions *>(fn);

		sl::ReflexOptions opts{};
		opts.mode = static_cast<sl::ReflexMode>(p_mode);
		opts.useMarkersToOptimize = true;

		sl::Result result = slReflexSetOptions_fn(opts);
		if (result != sl::Result::eOk) {
			ERR_PRINT(String("Streamline: slReflexSetOptions failed with result ") + itos((int)result));
		} else {
			print_verbose(String("Streamline: Reflex mode set to ") + itos(p_mode));
		}
	}
#endif
}

int StreamlineManager::get_reflex_mode() const {
	return reflex_mode;
}

Dictionary StreamlineManager::get_reflex_stats() {
	Dictionary result;
#ifdef _WIN32
	if (!StreamlineSL::is_initialized() || !reflex_available) {
		result["available"] = false;
		return result;
	}

	void *fn = nullptr;
	if (StreamlineSL::sl_get_feature_function(sl::kFeatureReflex, "slReflexGetState", fn) == sl::Result::eOk && fn) {
		auto slReflexGetState_fn = reinterpret_cast<PFun_slReflexGetState *>(fn);

		sl::ReflexState state{};
		sl::Result res = slReflexGetState_fn(state);

		if (res == sl::Result::eOk) {
			result["available"] = true;
			result["lowLatencyAvailable"] = state.lowLatencyAvailable;
			result["latencyReportAvailable"] = state.latencyReportAvailable;
			result["flashIndicatorDriverControlled"] = state.flashIndicatorDriverControlled;

			// Return the most recent frame report
			if (state.latencyReportAvailable) {
				const sl::ReflexReport &report = state.frameReport[0];
				result["frameID"] = (int)report.frameID;
				result["gpuActiveRenderTimeUs"] = (int)report.gpuActiveRenderTimeUs;
				result["gpuFrameTimeUs"] = (int)report.gpuFrameTimeUs;
			}
		} else {
			result["available"] = false;
		}
	} else {
		result["available"] = false;
	}
#else
	result["available"] = false;
#endif
	return result;
}
