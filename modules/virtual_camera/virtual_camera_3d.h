/**************************************************************************/
/*  virtual_camera_3d.h                                                   */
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

#include "scene/3d/node_3d.h"

class CameraBrain3D;

// A camera position and lens that is not rendered itself. A CameraBrain3D picks the virtual camera with
// the highest priority and moves the real Camera3D there, blending between cameras. The virtual camera
// can follow a node, look at a node with a dead zone (the target may move freely inside it) and shake.
// Where no follow or look-at target is set, the node's own transform is used.
class VirtualCamera3D : public Node3D {
	GDCLASS(VirtualCamera3D, Node3D);

	static LocalVector<VirtualCamera3D *> all_cameras;
	static uint64_t activation_counter;

	int priority = 10;
	bool active = true;
	NodePath follow;
	Vector3 follow_offset = Vector3(0, 2, 5);
	bool follow_offset_in_target_space = false;
	float follow_damping = 0.0;
	NodePath look_at;
	Vector3 look_at_offset;
	Vector2 dead_zone = Vector2(); // Degrees, half width and half height.
	float aim_damping = 0.0;
	float fov = 75.0;
	float blend_time = -1.0;
	int blend_style = -1;
	float noise_amplitude = 0.0;
	float noise_frequency = 1.0;

	uint64_t activation_order = 0;
	bool snap_next = true;
	float shake_time = 0.0;
	float shake_duration = 0.0;
	float shake_strength = 0.0;
	float shake_frequency = 15.0;
	float noise_time = 0.0;

	Node3D *_get_target(const NodePath &p_path) const;
	void _update_pose(float p_delta);

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	static const LocalVector<VirtualCamera3D *> &get_all() { return all_cameras; }

	void set_priority(int p_priority);
	int get_priority() const { return priority; }
	void set_active(bool p_active);
	bool is_active() const { return active; }
	void set_follow(const NodePath &p_path);
	NodePath get_follow() const { return follow; }
	void set_follow_offset(const Vector3 &p_offset) { follow_offset = p_offset; }
	Vector3 get_follow_offset() const { return follow_offset; }
	void set_follow_offset_in_target_space(bool p_enable) { follow_offset_in_target_space = p_enable; }
	bool is_follow_offset_in_target_space() const { return follow_offset_in_target_space; }
	void set_follow_damping(float p_seconds) { follow_damping = MAX(p_seconds, 0.0f); }
	float get_follow_damping() const { return follow_damping; }
	void set_look_at(const NodePath &p_path);
	NodePath get_look_at() const { return look_at; }
	void set_look_at_offset(const Vector3 &p_offset) { look_at_offset = p_offset; }
	Vector3 get_look_at_offset() const { return look_at_offset; }
	void set_dead_zone(const Vector2 &p_degrees) { dead_zone = Vector2(MAX(p_degrees.x, 0.0f), MAX(p_degrees.y, 0.0f)); }
	Vector2 get_dead_zone() const { return dead_zone; }
	void set_aim_damping(float p_seconds) { aim_damping = MAX(p_seconds, 0.0f); }
	float get_aim_damping() const { return aim_damping; }
	void set_fov(float p_fov) { fov = CLAMP(p_fov, 1.0f, 179.0f); }
	float get_fov() const { return fov; }
	void set_blend_time(float p_seconds) { blend_time = p_seconds; }
	float get_blend_time() const { return blend_time; }
	void set_blend_style(int p_style) { blend_style = p_style; }
	int get_blend_style() const { return blend_style; }
	void set_noise_amplitude(float p_amplitude) { noise_amplitude = MAX(p_amplitude, 0.0f); }
	float get_noise_amplitude() const { return noise_amplitude; }
	void set_noise_frequency(float p_frequency) { noise_frequency = MAX(p_frequency, 0.0f); }
	float get_noise_frequency() const { return noise_frequency; }

	uint64_t get_activation_order() const { return activation_order; }
	// A short shake (an impact, an explosion). Strength is roughly in meters of movement at the start.
	void shake(float p_strength, float p_duration, float p_frequency = 15.0);
	bool is_shaking() const { return shake_time < shake_duration; }
	// The extra movement of the shake and noise at this moment, in camera space (position and roll).
	Transform3D get_shake_transform() const;
	// Forget the smoothed position and aim and jump to the targets on the next frame.
	void snap_to_targets() { snap_next = true; }

	VirtualCamera3D();
};
