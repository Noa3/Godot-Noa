/**************************************************************************/
/*  camera_brain_3d.h                                                     */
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

#include "scene/3d/camera_3d.h"
#include "scene/3d/node_3d.h"

class VirtualCamera3D;

// Moves a real Camera3D to the active VirtualCamera3D (the active one with the highest priority; among
// equals the one activated last) and blends when that changes. Put it on the Camera3D or point "camera" to it.
class CameraBrain3D : public Node {
	GDCLASS(CameraBrain3D, Node);

public:
	enum BlendStyle {
		BLEND_CUT,
		BLEND_LINEAR,
		BLEND_EASE_IN,
		BLEND_EASE_OUT,
		BLEND_EASE_IN_OUT,
	};

private:
	struct Pose {
		Transform3D transform;
		float fov = 75.0;
	};

	NodePath camera_path;
	float default_blend_time = 0.5;
	BlendStyle default_blend_style = BLEND_EASE_IN_OUT;
	bool enabled = true;

	ObjectID active_id;
	Pose last_pose; // What the camera got on the last frame, before the shake.
	bool has_last_pose = false;
	Pose blend_from;
	float blend_elapsed = 0.0;
	float blend_duration = 0.0;
	int blend_curve = CameraBrain3D::BLEND_CUT;

	Camera3D *_get_camera() const;
	VirtualCamera3D *_pick() const;
	void _update(float p_delta);

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_camera_path(const NodePath &p_path) { camera_path = p_path; }
	NodePath get_camera_path() const { return camera_path; }
	void set_default_blend_time(float p_seconds) { default_blend_time = MAX(p_seconds, 0.0f); }
	float get_default_blend_time() const { return default_blend_time; }
	void set_default_blend_style(BlendStyle p_style) { default_blend_style = p_style; }
	BlendStyle get_default_blend_style() const { return default_blend_style; }
	void set_enabled(bool p_enabled) { enabled = p_enabled; }
	bool is_enabled() const { return enabled; }

	VirtualCamera3D *get_active_camera() const;
	bool is_blending() const { return blend_duration > 0.0f && blend_elapsed < blend_duration; }
	// 0 at the start of a blend, 1 when it is finished.
	float get_blend_progress() const;
	// Ends a running blend at once.
	void cut();
	// Runs one step (done every frame by itself; useful in tests).
	void update(float p_delta) { _update(p_delta); }

	CameraBrain3D();
};

VARIANT_ENUM_CAST(CameraBrain3D::BlendStyle);
