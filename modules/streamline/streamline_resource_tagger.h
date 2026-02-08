#ifndef STREAMLINE_RESOURCE_TAGGER_H
#define STREAMLINE_RESOURCE_TAGGER_H

#ifdef _WIN32

#include "core/typedefs.h"

// Forward declarations to avoid pulling in Vulkan/SL headers everywhere.
// The .cpp file includes the actual headers.
typedef struct VkImage_T *VkImage;
typedef struct VkImageView_T *VkImageView;
typedef uint64_t VkDeviceSize;

class RenderSceneBuffersRD;
class RenderingDevice;

// Tags Godot rendering resources for Streamline consumption.
// Called from engine patch points (after depth/mvec passes, before UI).
class StreamlineResourceTagger {
public:
	// Tag depth + motion vectors after the geometry pass.
	// Called from render_forward_clustered.cpp after depth and velocity are ready.
	static void tag_depth_and_motion_vectors(RenderSceneBuffersRD *p_buffers, RenderingDevice *p_rd);

	// Tag HUD-less color after post-processing but before UI.
	// Called from the compositor after tone mapping / post-FX.
	static void tag_hudless_color(RenderSceneBuffersRD *p_buffers, RenderingDevice *p_rd);

	// Tag DLSS-SR input/output color buffers.
	static void tag_scaling_buffers(RenderSceneBuffersRD *p_buffers, RenderingDevice *p_rd);

	// Set common constants (camera matrices, jitter, etc.) for the current frame.
	static void set_frame_constants(RenderSceneBuffersRD *p_buffers);

	// Evaluate DLSS-SR at the upscale point in the pipeline.
	static void evaluate_dlss_sr(RenderingDevice *p_rd);
};

#else // !_WIN32

class RenderSceneBuffersRD;
class RenderingDevice;

class StreamlineResourceTagger {
public:
	static void tag_depth_and_motion_vectors(RenderSceneBuffersRD *, RenderingDevice *) {}
	static void tag_hudless_color(RenderSceneBuffersRD *, RenderingDevice *) {}
	static void tag_scaling_buffers(RenderSceneBuffersRD *, RenderingDevice *) {}
	static void set_frame_constants(RenderSceneBuffersRD *) {}
	static void evaluate_dlss_sr(RenderingDevice *) {}
};

#endif // _WIN32

#endif // STREAMLINE_RESOURCE_TAGGER_H
