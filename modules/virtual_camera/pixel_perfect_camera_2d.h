/**************************************************************************/
/*  pixel_perfect_camera_2d.h                                             */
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

#include "scene/main/node.h"

class Camera2D;

// Keeps a 2D camera pixel perfect: the zoom is a whole number (the biggest one at which the reference
// resolution still fits into the window) and the camera position is moved to whole screen pixels, so
// pixel art does not shimmer or get uneven pixel sizes when the camera moves. Put it under the Camera2D
// (or set `camera`). It runs after the scripts and after a camera brain, on the final position, and remembers
// the unrounded position, so whatever moves the camera (script, follow, shake) is not disturbed.
class PixelPerfectCamera2D : public Node {
	GDCLASS(PixelPerfectCamera2D, Node);

	NodePath camera_path;
	Vector2i reference_resolution = Vector2i(320, 180);
	bool integer_zoom = true;
	bool snap_position = true;
	bool enabled = true;

	Vector2 raw_position;
	Vector2 applied_position;
	bool has_applied = false;
	float zoom_value = 1.0;

	Camera2D *_get_camera() const;

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_camera_path(const NodePath &p_path) { camera_path = p_path; }
	NodePath get_camera_path() const { return camera_path; }
	void set_reference_resolution(const Vector2i &p_size);
	Vector2i get_reference_resolution() const { return reference_resolution; }
	void set_integer_zoom(bool p_enable) { integer_zoom = p_enable; }
	bool is_integer_zoom() const { return integer_zoom; }
	void set_snap_position(bool p_enable) { snap_position = p_enable; }
	bool is_snap_position() const { return snap_position; }
	void set_enabled(bool p_enable) { enabled = p_enable; }
	bool is_enabled() const { return enabled; }

	// The zoom applied at the last update.
	float get_effective_zoom() const { return zoom_value; }
	// Applies zoom and snapping now (done every frame by itself).
	void update();

	PixelPerfectCamera2D() {}
};
