/**************************************************************************/
/*  dynamic_resolution.cpp                                                */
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

#include "dynamic_resolution.h"

#include "core/config/project_settings.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "servers/rendering/frame_timing.h"
#include "servers/rendering/rendering_server.h"

DynamicResolution *DynamicResolution::singleton = nullptr;

// Samples with a time of 0 mean the renderer cannot measure GPU time (for example the Compatibility renderer).
static constexpr int MISSING_SAMPLES_LIMIT = 120;

void DynamicResolution::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_enabled", "enabled"), &DynamicResolution::set_enabled);
	ClassDB::bind_method(D_METHOD("is_enabled"), &DynamicResolution::is_enabled);
	ClassDB::bind_method(D_METHOD("set_target_fps", "fps"), &DynamicResolution::set_target_fps);
	ClassDB::bind_method(D_METHOD("get_target_fps"), &DynamicResolution::get_target_fps);
	ClassDB::bind_method(D_METHOD("set_min_scale", "scale"), &DynamicResolution::set_min_scale);
	ClassDB::bind_method(D_METHOD("get_min_scale"), &DynamicResolution::get_min_scale);
	ClassDB::bind_method(D_METHOD("set_max_scale", "scale"), &DynamicResolution::set_max_scale);
	ClassDB::bind_method(D_METHOD("get_max_scale"), &DynamicResolution::get_max_scale);
	ClassDB::bind_method(D_METHOD("set_step", "step"), &DynamicResolution::set_step);
	ClassDB::bind_method(D_METHOD("get_step"), &DynamicResolution::get_step);
	ClassDB::bind_method(D_METHOD("set_scale_cap", "scale"), &DynamicResolution::set_scale_cap);
	ClassDB::bind_method(D_METHOD("get_scale_cap"), &DynamicResolution::get_scale_cap);
	ClassDB::bind_method(D_METHOD("get_user_scale"), &DynamicResolution::get_user_scale);
	ClassDB::bind_method(D_METHOD("get_current_scale"), &DynamicResolution::get_current_scale);
	ClassDB::bind_method(D_METHOD("get_smoothed_gpu_time"), &DynamicResolution::get_smoothed_gpu_time);
	ClassDB::bind_method(D_METHOD("is_gpu_timing_available"), &DynamicResolution::is_gpu_timing_available);
	ClassDB::bind_method(D_METHOD("is_using_frame_time"), &DynamicResolution::is_using_frame_time);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "target_fps", PROPERTY_HINT_RANGE, "10,500,0.1,or_greater"), "set_target_fps", "get_target_fps");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "min_scale", PROPERTY_HINT_RANGE, "0.25,1,0.01"), "set_min_scale", "get_min_scale");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_scale", PROPERTY_HINT_RANGE, "0.25,2,0.01"), "set_max_scale", "get_max_scale");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "step", PROPERTY_HINT_RANGE, "0.01,0.25,0.01"), "set_step", "get_step");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "scale_cap", PROPERTY_HINT_RANGE, "0,2,0.01"), "set_scale_cap", "get_scale_cap");

	ADD_SIGNAL(MethodInfo("scale_changed", PropertyInfo(Variant::FLOAT, "scale")));
}

void DynamicResolution::_apply_config() {
	config.target_ms = 1000.0f / MAX(target_fps, 1.0f);
	// The measured time arrives a few frames late, so wait a little longer than the controller default.
	config.lower_cooldown_frames = 6;
	// The upper limit is the lowest of: max_scale, the scale the player chose, and the cap of another system.
	DynamicResolutionController::Config effective = config;
	if (enabled) {
		effective.max_scale = MIN(effective.max_scale, user_scale);
	}
	if (scale_cap > 0.0f) {
		effective.max_scale = MIN(effective.max_scale, scale_cap);
	}
	effective.min_scale = MIN(effective.min_scale, effective.max_scale);
	controller.set_config(effective);
}

void DynamicResolution::_apply_scale(Viewport *p_viewport, float p_scale) {
	last_applied = p_scale;
	p_viewport->set_scaling_3d_scale(p_scale);
	emit_signal(SNAME("scale_changed"), p_scale);
}

// Applies new limits at once: the scale never stays above the upper limit.
void DynamicResolution::_refresh_limits() {
	const float before = controller.get_scale();
	_apply_config();
	if (!enabled) {
		return;
	}
	SceneTree *tree = SceneTree::get_singleton();
	if (tree && tree->get_root() && controller.get_scale() != before) {
		controller.reset(controller.get_scale());
		_apply_scale(tree->get_root(), controller.get_scale());
	}
}

void DynamicResolution::_start() {
	started = true;
	target_fps = GLOBAL_DEF(PropertyInfo(Variant::FLOAT, "rendering/scaling_3d/dynamic_resolution/target_fps", PROPERTY_HINT_RANGE, "10,500,0.1,or_greater"), 60.0);
	config.min_scale = GLOBAL_DEF(PropertyInfo(Variant::FLOAT, "rendering/scaling_3d/dynamic_resolution/min_scale", PROPERTY_HINT_RANGE, "0.25,1,0.01"), 0.5);
	config.max_scale = GLOBAL_DEF(PropertyInfo(Variant::FLOAT, "rendering/scaling_3d/dynamic_resolution/max_scale", PROPERTY_HINT_RANGE, "0.25,2,0.01"), 1.0);
	config.step = GLOBAL_DEF(PropertyInfo(Variant::FLOAT, "rendering/scaling_3d/dynamic_resolution/step", PROPERTY_HINT_RANGE, "0.01,0.25,0.01"), 0.05);
	_apply_config();
	if (bool(GLOBAL_GET("rendering/scaling_3d/dynamic_resolution/enabled")) && !enabled) {
		set_enabled(true);
	}
}

void DynamicResolution::idle_callback() {
	if (!singleton) {
		return;
	}
	if (!singleton->started) {
		singleton->_start();
	}
	if (singleton->enabled) {
		singleton->_update();
	}
}

void DynamicResolution::_update() {
	SceneTree *tree = SceneTree::get_singleton();
	if (!tree || !tree->get_root() || !RenderingServer::get_singleton()) {
		return;
	}
	Viewport *viewport = tree->get_root();
	const RID rid = viewport->get_viewport_rid();

	// Somebody else (the player's graphics menu, a script) set the scale: that is the new upper limit.
	const float current = viewport->get_scaling_3d_scale();
	if (!Math::is_equal_approx(current, last_applied)) {
		user_scale = current;
		last_applied = current;
		_apply_config();
		controller.reset(MIN(current, controller.get_config().max_scale));
		if (!Math::is_equal_approx(controller.get_scale(), current)) {
			_apply_scale(viewport, controller.get_scale());
		}
	}

	// Set every frame: RenderQuality (BBLight GI budget) shares this switch and turns it off when its budget stops.
	RenderingServer::get_singleton()->viewport_set_measure_render_time(rid, true);
	if (!measuring) {
		measuring = true;
		return; // The first measurement arrives with the next frames.
	}

	double gpu_ms = RenderingServer::get_singleton()->viewport_get_measured_render_time_gpu(rid);
	const uint64_t now = OS::get_singleton()->get_ticks_usec();
	const float wall_ms = last_ticks ? float(now - last_ticks) / 1000.0f : 0.0f;
	last_ticks = now;
	if (gpu_ms <= 0.0) {
		if (++missing_samples >= MISSING_SAMPLES_LIMIT) {
			gpu_timing_available = false;
		}
		if (gpu_timing_available || wall_ms <= 0.0f) {
			return;
		}
		// The driver reports no GPU time (RADV on integrated graphics): judge from the frame time. Only frames of a
		// window in front count, and a long hitch (loading) does not.
		if (!FrameTiming::is_window_active() || wall_ms > 250.0f) {
			return;
		}
		const float target_ms = FrameTiming::get_target_ms(target_fps);
		const GpuTimeFallback::State state = wall_fallback.update(wall_ms, FrameTiming::get_cpu_ms(rid), target_ms);
		if (state == GpuTimeFallback::STATE_CPU_LIMITED) {
			return; // Lowering the resolution would not help a game that waits for its own code.
		}
		// Fine: hold the scale (a value between "raise" and "lower"). Too slow because of the GPU: the frame time.
		gpu_ms = state == GpuTimeFallback::STATE_FINE ? controller.get_config().target_ms * 0.9f : wall_fallback.get_wall_ms();
	} else {
		missing_samples = 0;
		gpu_timing_available = true;
		wall_fallback.reset();
	}

	const float before = controller.get_scale();
	const float next = controller.update(gpu_ms);
	if (next != before) {
		_apply_scale(viewport, next);
	}
}

void DynamicResolution::set_enabled(bool p_enabled) {
	if (enabled == p_enabled) {
		return;
	}
	SceneTree *tree = SceneTree::get_singleton();
	Viewport *viewport = tree ? tree->get_root() : nullptr;
	enabled = p_enabled;
	if (p_enabled) {
		started = true; // A script that enables it before the first frame keeps its own values.
		user_scale = viewport ? viewport->get_scaling_3d_scale() : 1.0f;
		last_applied = user_scale;
		_apply_config();
		controller.reset(MIN(user_scale, controller.get_config().max_scale));
		measuring = false;
		missing_samples = 0;
		if (viewport && !Math::is_equal_approx(controller.get_scale(), user_scale)) {
			_apply_scale(viewport, controller.get_scale());
		}
	} else {
		if (viewport && Math::is_equal_approx(viewport->get_scaling_3d_scale(), last_applied)) {
			// Give back the scale the player had chosen (unless something else changed it meanwhile).
			viewport->set_scaling_3d_scale(user_scale);
		}
		_apply_config();
	}
}

bool DynamicResolution::is_enabled() const {
	return enabled;
}

void DynamicResolution::set_target_fps(float p_fps) {
	target_fps = CLAMP(p_fps, 10.0f, 1000.0f);
	_apply_config();
}

float DynamicResolution::get_target_fps() const {
	return target_fps;
}

void DynamicResolution::set_min_scale(float p_scale) {
	config.min_scale = p_scale;
	_refresh_limits();
}

float DynamicResolution::get_min_scale() const {
	return config.min_scale;
}

void DynamicResolution::set_max_scale(float p_scale) {
	config.max_scale = p_scale;
	_refresh_limits();
}

float DynamicResolution::get_max_scale() const {
	return config.max_scale;
}

void DynamicResolution::set_step(float p_step) {
	config.step = p_step;
	_refresh_limits();
}

float DynamicResolution::get_step() const {
	return config.step;
}

void DynamicResolution::set_scale_cap(float p_scale) {
	scale_cap = p_scale <= 0.0f ? 0.0f : CLAMP(p_scale, 0.1f, 2.0f);
	_refresh_limits();
}

float DynamicResolution::get_scale_cap() const {
	return scale_cap;
}

float DynamicResolution::get_user_scale() const {
	return user_scale;
}

float DynamicResolution::get_current_scale() const {
	return controller.get_scale();
}

float DynamicResolution::get_smoothed_gpu_time() const {
	return controller.get_smoothed_ms();
}

bool DynamicResolution::is_gpu_timing_available() const {
	return gpu_timing_available;
}

bool DynamicResolution::is_using_frame_time() const {
	return enabled && !gpu_timing_available;
}

DynamicResolution::DynamicResolution() {
	singleton = this;
	// Defined here so the settings show in the editor even before the first frame.
	GLOBAL_DEF("rendering/scaling_3d/dynamic_resolution/enabled", false);
	GLOBAL_DEF(PropertyInfo(Variant::FLOAT, "rendering/scaling_3d/dynamic_resolution/target_fps", PROPERTY_HINT_RANGE, "10,500,0.1,or_greater"), 60.0);
	GLOBAL_DEF(PropertyInfo(Variant::FLOAT, "rendering/scaling_3d/dynamic_resolution/min_scale", PROPERTY_HINT_RANGE, "0.25,1,0.01"), 0.5);
	GLOBAL_DEF(PropertyInfo(Variant::FLOAT, "rendering/scaling_3d/dynamic_resolution/max_scale", PROPERTY_HINT_RANGE, "0.25,2,0.01"), 1.0);
	GLOBAL_DEF(PropertyInfo(Variant::FLOAT, "rendering/scaling_3d/dynamic_resolution/step", PROPERTY_HINT_RANGE, "0.01,0.25,0.01"), 0.05);
	controller.set_config(config);
}

DynamicResolution::~DynamicResolution() {
	singleton = nullptr;
}
