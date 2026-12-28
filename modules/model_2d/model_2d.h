/**************************************************************************/
/*  model_2d.h                                                            */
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
#include "scene/main/viewport.h"
#include "scene/resources/packed_scene.h"

class Camera3D;
class DirectionalLight3D;
class Node3D;
class Sprite2D;
class SubViewport;
class WorldEnvironment;

// Shows a 3D model among 2D nodes. The model is drawn by a camera into a small hidden viewport with a
// transparent background; the result is a normal 2D sprite, so it sorts (z_index, y-sort, tree order)
// and is lit by Light2D like any sprite.
//
// Cost of each Model2D: one viewport (a render target of width x height x 4 bytes, plus depth, times
// the antialiasing samples) and one 3D render pass per update. Updates happen only as often as
// update_mode says; many models that do not move can use UPDATE_ON_CHANGE and cost nothing between changes.
class Model2D : public Node2D {
	GDCLASS(Model2D, Node2D);

public:
	enum UpdateMode {
		UPDATE_ALWAYS,
		UPDATE_WHEN_VISIBLE,
		UPDATE_ON_CHANGE,
	};

private:
	Ref<PackedScene> model;
	Vector3 camera_rotation = Vector3(-35.264, 45, 0); // Degrees. Isometric view.
	float pixels_per_unit = 64.0;
	int padding = 2;
	UpdateMode update_mode = UPDATE_WHEN_VISIBLE;
	Viewport::MSAA antialiasing = Viewport::MSAA_4X;
	bool use_default_light = true;
	Color ambient_color = Color(0.6, 0.6, 0.6);

	SubViewport *viewport = nullptr;
	Node3D *model_root = nullptr;
	Camera3D *camera = nullptr;
	DirectionalLight3D *light = nullptr;
	WorldEnvironment *environment = nullptr;
	Sprite2D *sprite = nullptr;
	Node *model_instance = nullptr;
	Vector2i current_size;
	bool refresh_queued = false;

	void _queue_refresh();
	void _refresh();
	void _apply_update_mode();

protected:
	static void _bind_methods();

public:
	// The size of the image, the camera placement and the sprite offset for a model that fills p_aabb.
	// Entries: size (Vector2i), camera_position (Vector3), camera_size (float, height in units), sprite_offset (Vector2).
	static Dictionary compute_layout(const AABB &p_aabb, const Vector3 &p_rotation_degrees, float p_pixels_per_unit, int p_padding);

	void set_model(const Ref<PackedScene> &p_model);
	Ref<PackedScene> get_model() const { return model; }
	void set_camera_rotation(const Vector3 &p_degrees);
	Vector3 get_camera_rotation() const { return camera_rotation; }
	void set_pixels_per_unit(float p_ppu);
	float get_pixels_per_unit() const { return pixels_per_unit; }
	void set_padding(int p_padding);
	int get_padding() const { return padding; }
	void set_update_mode(UpdateMode p_mode);
	UpdateMode get_update_mode() const { return update_mode; }
	void set_antialiasing(Viewport::MSAA p_msaa);
	Viewport::MSAA get_antialiasing() const { return antialiasing; }
	void set_use_default_light(bool p_use);
	bool get_use_default_light() const { return use_default_light; }
	void set_ambient_color(const Color &p_color);
	Color get_ambient_color() const { return ambient_color; }

	Node *get_model_instance() const { return model_instance; }
	Vector2i get_image_size() const { return current_size; }
	// Draws the model again once (for UPDATE_ON_CHANGE, after the model was moved or animated by code).
	void request_update();
	// Approximate memory of the render target in bytes (color + depth, times the antialiasing samples).
	int64_t get_estimated_memory_bytes() const;

	Model2D();
};

VARIANT_ENUM_CAST(Model2D::UpdateMode);
