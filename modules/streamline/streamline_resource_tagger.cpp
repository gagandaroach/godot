#ifdef _WIN32

#include "streamline_resource_tagger.h"
#include "streamline_manager.h"

#include "core/string/print_string.h"
#include "servers/rendering/renderer_rd/storage_rd/render_scene_buffers_rd.h"
#include "servers/rendering/rendering_device.h"

#include "streamline_vulkan_hooks.h"

#include <sl.h>
#include <sl_consts.h>
#include <sl_dlss.h>

#include <vulkan/vulkan.h>

namespace StreamlineSL {
extern bool is_initialized();
extern sl::Result sl_set_tag(const sl::ViewportHandle &viewport, const sl::ResourceTag *tags, uint32_t num_tags, sl::CommandBuffer *cmd_buffer);
extern sl::Result sl_set_constants(const sl::Constants &values, const sl::FrameToken &frame, const sl::ViewportHandle &viewport);
extern sl::Result sl_get_new_frame_token(sl::FrameToken *&token, const uint32_t *frame_index);
extern sl::Result sl_evaluate_feature(sl::Feature feature, const sl::FrameToken &frame, const sl::BaseStructure **inputs, uint32_t num_inputs, sl::CommandBuffer *cmd_buffer);
} // namespace StreamlineSL

// Helper: Build an sl::Resource from Godot's RenderingDevice texture RID.
// This extracts the Vulkan-native handles (VkImage, VkImageView, format, etc.)
// needed by Streamline's manual hooking resource tagging.
static bool build_sl_resource(sl::Resource &r_resource, RenderingDevice *p_rd, RID p_texture) {
	if (!p_rd || !p_texture.is_valid()) {
		return false;
	}

	// Get native Vulkan handles from Godot's RenderingDevice.
	// These methods are available on RenderingDeviceDriverVulkan.
	uint64_t vk_image = p_rd->texture_get_native_handle(p_texture);
	if (vk_image == 0) {
		return false;
	}

	// Get texture info
	RenderingDevice::TextureFormat fmt = p_rd->texture_get_format(p_texture);

	r_resource = sl::Resource(sl::ResourceType::eTex2d, reinterpret_cast<void *>(vk_image), (uint32_t)VK_IMAGE_LAYOUT_GENERAL);
	r_resource.width = fmt.width;
	r_resource.height = fmt.height;
	r_resource.nativeFormat = (uint32_t)fmt.format; // This is Godot's format; we may need VK format mapping
	r_resource.mipLevels = fmt.mipmaps;
	r_resource.arrayLayers = fmt.array_layers;

	return true;
}

void StreamlineResourceTagger::tag_depth_and_motion_vectors(RenderSceneBuffersRD *p_buffers, RenderingDevice *p_rd) {
	if (!StreamlineSL::is_initialized() || !p_buffers || !p_rd) {
		return;
	}

	sl::ViewportHandle viewport(0);

	// Tag depth buffer
	RID depth_rid = p_buffers->get_depth_texture();
	if (depth_rid.is_valid()) {
		sl::Resource depth_res{};
		if (build_sl_resource(depth_res, p_rd, depth_rid)) {
			Size2i size = p_buffers->get_internal_size();
			sl::Extent extent{ 0, 0, (uint32_t)size.x, (uint32_t)size.y };
			sl::ResourceTag depth_tag(&depth_res, sl::kBufferTypeDepth, sl::ResourceLifecycle::eValidUntilPresent, &extent);
			StreamlineSL::sl_set_tag(viewport, &depth_tag, 1, nullptr);
		}
	}

	// Tag motion vectors (velocity buffer)
	RID velocity_rid = p_buffers->has_velocity_buffer(false) ? p_buffers->get_velocity_buffer(false) : RID();
	if (velocity_rid.is_valid()) {
		sl::Resource mvec_res{};
		if (build_sl_resource(mvec_res, p_rd, velocity_rid)) {
			Size2i size = p_buffers->get_internal_size();
			sl::Extent extent{ 0, 0, (uint32_t)size.x, (uint32_t)size.y };
			sl::ResourceTag mvec_tag(&mvec_res, sl::kBufferTypeMotionVectors, sl::ResourceLifecycle::eValidUntilPresent, &extent);
			StreamlineSL::sl_set_tag(viewport, &mvec_tag, 1, nullptr);
		}
	}
}

void StreamlineResourceTagger::tag_hudless_color(RenderSceneBuffersRD *p_buffers, RenderingDevice *p_rd) {
	if (!StreamlineSL::is_initialized() || !p_buffers || !p_rd) {
		return;
	}

	sl::ViewportHandle viewport(0);

	// HUD-less color: the internal color buffer after post-processing but before UI.
	RID color_rid = p_buffers->get_internal_texture();
	if (color_rid.is_valid()) {
		sl::Resource color_res{};
		if (build_sl_resource(color_res, p_rd, color_rid)) {
			Size2i size = p_buffers->get_target_size();
			sl::Extent extent{ 0, 0, (uint32_t)size.x, (uint32_t)size.y };
			sl::ResourceTag color_tag(&color_res, sl::kBufferTypeHUDLessColor, sl::ResourceLifecycle::eValidUntilPresent, &extent);
			StreamlineSL::sl_set_tag(viewport, &color_tag, 1, nullptr);
		}
	}
}

void StreamlineResourceTagger::tag_scaling_buffers(RenderSceneBuffersRD *p_buffers, RenderingDevice *p_rd) {
	if (!StreamlineSL::is_initialized() || !p_buffers || !p_rd) {
		return;
	}

	StreamlineManager *mgr = StreamlineManager::get_singleton();
	if (!mgr || mgr->get_dlss_sr_mode() == 0) {
		return; // DLSS-SR is off
	}

	sl::ViewportHandle viewport(0);

	// Scaling input: lower-res render target (internal resolution)
	RID input_rid = p_buffers->get_internal_texture();
	if (input_rid.is_valid()) {
		sl::Resource input_res{};
		if (build_sl_resource(input_res, p_rd, input_rid)) {
			Size2i size = p_buffers->get_internal_size();
			sl::Extent extent{ 0, 0, (uint32_t)size.x, (uint32_t)size.y };
			sl::ResourceTag input_tag(&input_res, sl::kBufferTypeScalingInputColor, sl::ResourceLifecycle::eValidUntilPresent, &extent);
			StreamlineSL::sl_set_tag(viewport, &input_tag, 1, nullptr);
		}
	}

	// Scaling output: full-res output target
	// In Godot, this would be the upscaled texture target.
	RID output_rid = p_buffers->get_upscaled_texture();
	if (output_rid.is_valid()) {
		sl::Resource output_res{};
		if (build_sl_resource(output_res, p_rd, output_rid)) {
			Size2i size = p_buffers->get_target_size();
			sl::Extent extent{ 0, 0, (uint32_t)size.x, (uint32_t)size.y };
			sl::ResourceTag output_tag(&output_res, sl::kBufferTypeScalingOutputColor, sl::ResourceLifecycle::eValidUntilPresent, &extent);
			StreamlineSL::sl_set_tag(viewport, &output_tag, 1, nullptr);
		}
	}
}

void StreamlineResourceTagger::set_frame_constants(RenderSceneBuffersRD *p_buffers) {
	if (!StreamlineSL::is_initialized() || !p_buffers) {
		return;
	}

	// Get a frame token for the current frame
	sl::FrameToken *frame_token = nullptr;
	if (StreamlineSL::sl_get_new_frame_token(frame_token, nullptr) != sl::Result::eOk || !frame_token) {
		return;
	}

	sl::Constants consts{};

	// TODO: Extract camera matrices from the current view.
	// This requires access to the camera's projection and view matrices
	// which are available in the render scene data. For now, set basic flags.
	consts.depthInverted = sl::Boolean::eTrue; // Godot uses reverse-Z by default
	consts.cameraMotionIncluded = sl::Boolean::eTrue;
	consts.motionVectors3D = sl::Boolean::eFalse;
	consts.reset = sl::Boolean::eFalse;
	consts.motionVectorsDilated = sl::Boolean::eFalse;
	consts.motionVectorsJittered = sl::Boolean::eFalse;
	consts.orthographicProjection = sl::Boolean::eFalse;

	// Motion vector scale: Godot outputs motion vectors in pixel space
	Size2i internal_size = p_buffers->get_internal_size();
	if (internal_size.x > 0 && internal_size.y > 0) {
		consts.mvecScale = sl::float2(1.0f / internal_size.x, 1.0f / internal_size.y);
	}

	sl::ViewportHandle viewport(0);
	StreamlineSL::sl_set_constants(consts, *frame_token, viewport);
}

void StreamlineResourceTagger::evaluate_dlss_sr(RenderingDevice *p_rd) {
	if (!StreamlineSL::is_initialized() || !p_rd) {
		return;
	}

	StreamlineManager *mgr = StreamlineManager::get_singleton();
	if (!mgr || mgr->get_dlss_sr_mode() == 0) {
		return; // DLSS-SR is off
	}

	sl::FrameToken *frame_token = nullptr;
	if (StreamlineSL::sl_get_new_frame_token(frame_token, nullptr) != sl::Result::eOk || !frame_token) {
		return;
	}

	sl::ViewportHandle viewport(0);
	const sl::BaseStructure *inputs[] = { &viewport };

	// The command buffer should be the currently active Vulkan command buffer.
	// In Godot's RD, we can pass nullptr and let SL use its internal tracking,
	// but for proper integration we should extract the native VkCommandBuffer.
	sl::Result result = StreamlineSL::sl_evaluate_feature(
			sl::kFeatureDLSS, *frame_token, inputs, 1, nullptr);

	if (result != sl::Result::eOk) {
		print_verbose(String("Streamline: DLSS-SR evaluation failed with result ") + itos((int)result));
	}
}

#endif // _WIN32
