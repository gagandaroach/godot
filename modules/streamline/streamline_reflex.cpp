#include "streamline_reflex.h"

#ifdef _WIN32

#include "streamline_manager.h"
#include "streamline_vulkan_hooks.h"

#include <sl.h>
#include <sl_consts.h>
#include <sl_reflex.h>
#include <sl_pcl.h>

namespace StreamlineSL {
extern bool is_initialized();
extern sl::Result sl_get_new_frame_token(sl::FrameToken *&token, const uint32_t *frame_index);
extern sl::Result sl_get_feature_function(sl::Feature feature, const char *function_name, void *&function);
} // namespace StreamlineSL

// Cached function pointers (resolved on first use)
static PFun_slReflexSleep *s_slReflexSleep = nullptr;
static PFun_slPCLSetMarker *s_slPCLSetMarker = nullptr;
static bool s_functions_resolved = false;

static void resolve_functions() {
	if (s_functions_resolved) {
		return;
	}
	s_functions_resolved = true;

	void *fn = nullptr;
	if (StreamlineSL::sl_get_feature_function(sl::kFeatureReflex, "slReflexSleep", fn) == sl::Result::eOk) {
		s_slReflexSleep = reinterpret_cast<PFun_slReflexSleep *>(fn);
	}
	fn = nullptr;
	if (StreamlineSL::sl_get_feature_function(sl::kFeaturePCL, "slPCLSetMarker", fn) == sl::Result::eOk) {
		s_slPCLSetMarker = reinterpret_cast<PFun_slPCLSetMarker *>(fn);
	}
}

static sl::FrameToken *get_frame_token(uint32_t p_frame_index) {
	sl::FrameToken *token = nullptr;
	StreamlineSL::sl_get_new_frame_token(token, &p_frame_index);
	return token;
}

void StreamlineReflex::frame_begin(uint32_t p_frame_index) {
	if (!StreamlineSL::is_initialized()) {
		return;
	}
	resolve_functions();

	StreamlineManager *mgr = StreamlineManager::get_singleton();
	if (!mgr || !mgr->is_reflex_available()) {
		return;
	}

	sl::FrameToken *token = get_frame_token(p_frame_index);
	if (token && s_slReflexSleep) {
		s_slReflexSleep(*token);
	}
}

void StreamlineReflex::mark_simulation_start(uint32_t p_frame_index) {
	if (!StreamlineSL::is_initialized() || !s_slPCLSetMarker) {
		return;
	}
	sl::FrameToken *token = get_frame_token(p_frame_index);
	if (token) {
		s_slPCLSetMarker(sl::PCLMarker::eSimulationStart, *token);
	}
}

void StreamlineReflex::mark_simulation_end(uint32_t p_frame_index) {
	if (!StreamlineSL::is_initialized() || !s_slPCLSetMarker) {
		return;
	}
	sl::FrameToken *token = get_frame_token(p_frame_index);
	if (token) {
		s_slPCLSetMarker(sl::PCLMarker::eSimulationEnd, *token);
	}
}

void StreamlineReflex::mark_render_submit_start(uint32_t p_frame_index) {
	if (!StreamlineSL::is_initialized() || !s_slPCLSetMarker) {
		return;
	}
	sl::FrameToken *token = get_frame_token(p_frame_index);
	if (token) {
		s_slPCLSetMarker(sl::PCLMarker::eRenderSubmitStart, *token);
	}
}

void StreamlineReflex::mark_render_submit_end(uint32_t p_frame_index) {
	if (!StreamlineSL::is_initialized() || !s_slPCLSetMarker) {
		return;
	}
	sl::FrameToken *token = get_frame_token(p_frame_index);
	if (token) {
		s_slPCLSetMarker(sl::PCLMarker::eRenderSubmitEnd, *token);
	}
}

void StreamlineReflex::mark_present_start(uint32_t p_frame_index) {
	if (!StreamlineSL::is_initialized() || !s_slPCLSetMarker) {
		return;
	}
	sl::FrameToken *token = get_frame_token(p_frame_index);
	if (token) {
		s_slPCLSetMarker(sl::PCLMarker::ePresentStart, *token);
	}
}

void StreamlineReflex::mark_present_end(uint32_t p_frame_index) {
	if (!StreamlineSL::is_initialized() || !s_slPCLSetMarker) {
		return;
	}
	sl::FrameToken *token = get_frame_token(p_frame_index);
	if (token) {
		s_slPCLSetMarker(sl::PCLMarker::ePresentEnd, *token);
	}
}

#else // !_WIN32

void StreamlineReflex::frame_begin(uint32_t) {}
void StreamlineReflex::mark_simulation_start(uint32_t) {}
void StreamlineReflex::mark_simulation_end(uint32_t) {}
void StreamlineReflex::mark_render_submit_start(uint32_t) {}
void StreamlineReflex::mark_render_submit_end(uint32_t) {}
void StreamlineReflex::mark_present_start(uint32_t) {}
void StreamlineReflex::mark_present_end(uint32_t) {}

#endif // _WIN32
