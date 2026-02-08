#ifndef STREAMLINE_REFLEX_H
#define STREAMLINE_REFLEX_H

#include "core/typedefs.h"

// Provides Reflex PCL marker placement for Godot's main loop.
// Markers are placed around simulation, render, and present phases.
class StreamlineReflex {
public:
	// Call at the beginning of each frame (before simulation).
	// Obtains a new frame token and calls slReflexSleep().
	static void frame_begin(uint32_t p_frame_index);

	// PCL markers for the main loop phases.
	static void mark_simulation_start(uint32_t p_frame_index);
	static void mark_simulation_end(uint32_t p_frame_index);
	static void mark_render_submit_start(uint32_t p_frame_index);
	static void mark_render_submit_end(uint32_t p_frame_index);
	static void mark_present_start(uint32_t p_frame_index);
	static void mark_present_end(uint32_t p_frame_index);
};

#endif // STREAMLINE_REFLEX_H
