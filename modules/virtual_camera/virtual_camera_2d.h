/**************************************************************************/
/*  virtual_camera_2d.h                                                   */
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

#include "scene/2d/node_2d.h"

class CameraBrain2D;

// A 2D camera position and zoom that is not rendered itself. A CameraBrain2D picks the virtual camera with
// the highest priority and moves the real Camera2D there, blending between cameras. The virtual camera can
// follow a node with damping, a dead zone (the target may move freely inside it) and look ahead, can be
// confined to a rectangle, and can shake. Where no follow target is set, the node's own transform is used.
class VirtualCamera2D : public Node2D {
	GDCLASS(VirtualCamera2D, Node2D);

	static LocalVector<VirtualCamera2D *> all_cameras;
	static uint64_t activation_counter;

	int priority = 10;
	bool active = true;
	NodePath follow;
	Vector2 follow_offset;
	float follow_damping = 0.0;
	Vector2 dead_zone; // World units, half width and half height.
	float look_ahead_time = 0.0;
	float look_ahead_smoothing = 0.3;
	float zoom = 1.0;
	bool confine_enabled = false;
	Rect2 confine_rect = Rect2(-1000, -1000, 2000, 2000);
	float blend_time = -1.0;
	int blend_style = -1;
	float noise_amplitude = 0.0;
	float noise_frequency = 1.0;

	uint64_t activation_order = 0;
	bool snap_next = true;
	Vector2 last_target_position;
	Vector2 look_ahead_offset;
	float shake_time = 0.0;
	float shake_duration = 0.0;
	float shake_strength = 0.0;
	float shake_frequency = 15.0;
	float noise_time = 0.0;

	Node2D *_get_target() const;
	Vector2 _get_view_size() const;
	void _update_pose(float p_delta);

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	static const LocalVector<VirtualCamera2D *> &get_all() { return all_cameras; }

	void set_priority(int p_priority) { priority = p_priority; }
	int get_priority() const { return priority; }
	void set_active(bool p_active);
	bool is_active() const { return active; }
	void set_follow(const NodePath &p_path);
	NodePath get_follow() const { return follow; }
	void set_follow_offset(const Vector2 &p_offset) { follow_offset = p_offset; }
	Vector2 get_follow_offset() const { return follow_offset; }
	void set_follow_damping(float p_seconds) { follow_damping = MAX(p_seconds, 0.0f); }
	float get_follow_damping() const { return follow_damping; }
	void set_dead_zone(const Vector2 &p_size) { dead_zone = Vector2(MAX(p_size.x, 0.0f), MAX(p_size.y, 0.0f)); }
	Vector2 get_dead_zone() const { return dead_zone; }
	void set_look_ahead_time(float p_seconds) { look_ahead_time = MAX(p_seconds, 0.0f); }
	float get_look_ahead_time() const { return look_ahead_time; }
	void set_look_ahead_smoothing(float p_seconds) { look_ahead_smoothing = MAX(p_seconds, 0.0f); }
	float get_look_ahead_smoothing() const { return look_ahead_smoothing; }
	void set_zoom(float p_zoom) { zoom = MAX(p_zoom, 0.01f); }
	float get_zoom() const { return zoom; }
	void set_confine_enabled(bool p_enabled) { confine_enabled = p_enabled; }
	bool is_confine_enabled() const { return confine_enabled; }
	void set_confine_rect(const Rect2 &p_rect) { confine_rect = p_rect.abs(); }
	Rect2 get_confine_rect() const { return confine_rect; }
	void set_blend_time(float p_seconds) { blend_time = p_seconds; }
	float get_blend_time() const { return blend_time; }
	void set_blend_style(int p_style) { blend_style = p_style; }
	int get_blend_style() const { return blend_style; }
	void set_noise_amplitude(float p_amplitude) { noise_amplitude = MAX(p_amplitude, 0.0f); }
	float get_noise_amplitude() const { return noise_amplitude; }
	void set_noise_frequency(float p_frequency) { noise_frequency = MAX(p_frequency, 0.0f); }
	float get_noise_frequency() const { return noise_frequency; }

	uint64_t get_activation_order() const { return activation_order; }
	// A short shake (an impact, an explosion). Strength is the movement in pixels at the start.
	void shake(float p_strength, float p_duration, float p_frequency = 15.0);
	bool is_shaking() const { return shake_time < shake_duration; }
	// The extra movement of the shake and noise at this moment, in world units.
	Vector2 get_shake_offset() const;
	// Forget the smoothed position and jump to the target on the next frame.
	void snap_to_target() { snap_next = true; }

	VirtualCamera2D() {}
};
