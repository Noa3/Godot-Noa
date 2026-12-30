/**************************************************************************/
/*  frame_timing.h                                                        */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#pragma once

#include "core/config/engine.h"
#include "core/os/os.h"
#include "main/performance.h"
#include "servers/display/display_server.h"
#include "servers/rendering/rendering_server.h"

// What the engine measures about a frame, for the judgement in gpu_time_fallback.h. Only used by the quality level and
// dynamic resolution when the graphics driver reports no GPU time.
namespace FrameTiming {

// The time the game's code and the render setup took, in milliseconds. The process and physics times are the largest
// values of the last second (the engine publishes them once a second), so the number is too high rather than too low.
// That errs towards "CPU limited", where the graphics are not lowered.
inline float get_cpu_ms(RID p_viewport) {
	Performance *performance = Performance::get_singleton();
	double cpu = 0.0;
	if (performance) {
		cpu += performance->get_monitor(Performance::TIME_PROCESS) + performance->get_monitor(Performance::TIME_PHYSICS_PROCESS);
		cpu *= 1000.0;
	}
	cpu += RenderingServer::get_singleton()->viewport_get_measured_render_time_cpu(p_viewport);
	return float(cpu);
}

// The frame time that is wanted: the target frame rate, or the frame limit of the game if that is lower.
inline float get_target_ms(float p_target_fps) {
	float fps = MAX(p_target_fps, 1.0f);
	const int max_fps = Engine::get_singleton()->get_max_fps();
	if (max_fps > 0) {
		fps = MIN(fps, float(max_fps));
	}
	return 1000.0f / fps;
}

// The game window is in front. A window that is not focused or minimised runs at its own limit (see
// Engine.max_fps_unfocused) and its frames say nothing about the graphics.
inline bool is_window_active() {
	DisplayServer *display = DisplayServer::get_singleton();
	if (!display) {
		return true;
	}
	return display->window_is_focused(DisplayServerEnums::MAIN_WINDOW_ID) && display->window_get_mode(DisplayServerEnums::MAIN_WINDOW_ID) != DisplayServerEnums::WINDOW_MODE_MINIMIZED;
}

// The number of pipelines compiled so far. Frames in which it grows are shader compilation hitches.
inline uint64_t get_pipeline_compilations() {
	RenderingServer *rs = RenderingServer::get_singleton();
	return rs->get_rendering_info(RSE::RENDERING_INFO_PIPELINE_COMPILATIONS_CANVAS) + rs->get_rendering_info(RSE::RENDERING_INFO_PIPELINE_COMPILATIONS_MESH) + rs->get_rendering_info(RSE::RENDERING_INFO_PIPELINE_COMPILATIONS_SURFACE) + rs->get_rendering_info(RSE::RENDERING_INFO_PIPELINE_COMPILATIONS_DRAW) + rs->get_rendering_info(RSE::RENDERING_INFO_PIPELINE_COMPILATIONS_SPECIALIZATION);
}

} // namespace FrameTiming
