/**************************************************************************/
/*  camera_overlay.h                                                      */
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

#include "core/io/resource.h"
#include "core/string/node_path.h"
#include "core/variant/typed_array.h"
#include "scene/resources/material.h"

// One entry of a CameraStack: which camera is drawn on top of the base view and how.
class CameraOverlay : public Resource {
	GDCLASS(CameraOverlay, Resource);

	NodePath camera;
	bool enabled = true;
	bool clear_depth = true;
	bool render_shadows = true;
	bool base_lighting = true;
	int msaa_3d = -1;
	uint32_t canvas_cull_mask = 0xFFFFFFFF;
	bool draw_canvas_items = false;
	float canvas_pixels_per_unit = 100.0;
	Ref<Material> material;
	Vector<NodePath> canvas_layers;

protected:
	static void _bind_methods();

public:
	void set_camera(const NodePath &p_camera);
	NodePath get_camera() const { return camera; }

	void set_enabled(bool p_enabled);
	bool is_enabled() const { return enabled; }

	void set_clear_depth(bool p_clear);
	bool is_clear_depth() const { return clear_depth; }

	void set_render_shadows(bool p_render);
	bool is_rendering_shadows() const { return render_shadows; }

	void set_base_lighting(bool p_inherit);
	bool is_using_base_lighting() const { return base_lighting; }

	void set_msaa_3d(int p_msaa);
	int get_msaa_3d() const { return msaa_3d; }

	void set_canvas_cull_mask(uint32_t p_mask);
	uint32_t get_canvas_cull_mask() const { return canvas_cull_mask; }

	void set_draw_canvas_items(bool p_draw);
	bool is_drawing_canvas_items() const { return draw_canvas_items; }

	void set_canvas_pixels_per_unit(float p_ppu);
	float get_canvas_pixels_per_unit() const { return canvas_pixels_per_unit; }

	void set_material(const Ref<Material> &p_material);
	Ref<Material> get_material() const { return material; }

	void set_canvas_layers(const TypedArray<NodePath> &p_layers);
	TypedArray<NodePath> get_canvas_layers() const;
	Vector<NodePath> get_canvas_layer_paths() const { return canvas_layers; }
};
