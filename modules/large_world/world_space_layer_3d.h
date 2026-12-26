/**************************************************************************/
/*  world_space_layer_3d.h                                                */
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

#include "scene/main/canvas_layer.h"

class Camera3D;
class SubViewport;
class SubViewportContainer;

// Draws another space behind the normal 3D picture, for example a planet that is a million times larger than the ship
// seen from its orbit, or a miniature world seen from a giant's point of view. The other space lives in its own 3D world
// (nodes placed under this node move into it), is seen by its own camera that follows the main camera through
// WorldSpace3D.convert_position, and is composed behind the main view. Numbers inside the other space stay small and
// normal, so nothing jitters, and objects of the near world always cover it.
// The main view needs an Environment with background mode "Canvas" so that canvas layers show behind the 3D picture.
class WorldSpaceLayer3D : public CanvasLayer {
	GDCLASS(WorldSpaceLayer3D, CanvasLayer);

	bool enabled = true;
	int space_id = 1;
	int source_space_id = 0;
	NodePath source_camera_path;
	NodePath origin_path;
	real_t near_distance = 0.05;
	real_t far_distance = 100000.0;

	SubViewportContainer *container = nullptr;
	SubViewport *world_viewport = nullptr;
	Camera3D *layer_camera = nullptr;

	void _build();
	void _adopt_children();
	void _update_camera();

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_enabled(bool p_enabled);
	bool is_enabled() const { return enabled; }
	void set_space_id(int p_id) { space_id = p_id; }
	int get_space_id() const { return space_id; }
	void set_source_space_id(int p_id) { source_space_id = p_id; }
	int get_source_space_id() const { return source_space_id; }
	void set_source_camera(const NodePath &p_path) { source_camera_path = p_path; }
	NodePath get_source_camera() const { return source_camera_path; }
	void set_origin(const NodePath &p_path) { origin_path = p_path; }
	NodePath get_origin() const { return origin_path; }
	void set_near_distance(real_t p_near) { near_distance = p_near; }
	real_t get_near_distance() const { return near_distance; }
	void set_far_distance(real_t p_far) { far_distance = p_far; }
	real_t get_far_distance() const { return far_distance; }

	SubViewport *get_world_viewport() const { return world_viewport; }
	Camera3D *get_layer_camera() const { return layer_camera; }
	Node *get_content_root() const;

	PackedStringArray get_configuration_warnings() const override;
};
