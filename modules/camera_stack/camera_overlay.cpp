/**************************************************************************/
/*  camera_overlay.cpp                                                    */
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

#include "camera_overlay.h"

#include "core/object/class_db.h"

void CameraOverlay::set_camera(const NodePath &p_camera) {
	if (camera == p_camera) {
		return;
	}
	camera = p_camera;
	emit_changed();
}

void CameraOverlay::set_enabled(bool p_enabled) {
	if (enabled == p_enabled) {
		return;
	}
	enabled = p_enabled;
	emit_changed();
}

void CameraOverlay::set_clear_depth(bool p_clear) {
	if (clear_depth == p_clear) {
		return;
	}
	clear_depth = p_clear;
	if (!clear_depth) {
		WARN_PRINT_ONCE("CameraOverlay.clear_depth = false is not supported yet: an overlay always draws on top of the view below it.");
	}
	emit_changed();
}

void CameraOverlay::set_render_shadows(bool p_render) {
	if (render_shadows == p_render) {
		return;
	}
	render_shadows = p_render;
	emit_changed();
}

void CameraOverlay::set_base_lighting(bool p_inherit) {
	if (base_lighting == p_inherit) {
		return;
	}
	base_lighting = p_inherit;
	emit_changed();
}

void CameraOverlay::set_msaa_3d(int p_msaa) {
	p_msaa = CLAMP(p_msaa, -1, 3);
	if (msaa_3d == p_msaa) {
		return;
	}
	msaa_3d = p_msaa;
	emit_changed();
}

void CameraOverlay::set_canvas_cull_mask(uint32_t p_mask) {
	if (canvas_cull_mask == p_mask) {
		return;
	}
	canvas_cull_mask = p_mask;
	emit_changed();
}

void CameraOverlay::set_draw_canvas_items(bool p_draw) {
	if (draw_canvas_items == p_draw) {
		return;
	}
	draw_canvas_items = p_draw;
	emit_changed();
}

void CameraOverlay::set_canvas_pixels_per_unit(float p_ppu) {
	p_ppu = MAX(p_ppu, 0.0001f);
	if (canvas_pixels_per_unit == p_ppu) {
		return;
	}
	canvas_pixels_per_unit = p_ppu;
	emit_changed();
}

void CameraOverlay::set_material(const Ref<Material> &p_material) {
	if (material == p_material) {
		return;
	}
	material = p_material;
	emit_changed();
}

void CameraOverlay::set_canvas_layers(const TypedArray<NodePath> &p_layers) {
	canvas_layers.clear();
	for (int i = 0; i < p_layers.size(); i++) {
		canvas_layers.push_back(p_layers[i]);
	}
	emit_changed();
}

TypedArray<NodePath> CameraOverlay::get_canvas_layers() const {
	TypedArray<NodePath> ret;
	for (const NodePath &path : canvas_layers) {
		ret.push_back(path);
	}
	return ret;
}

void CameraOverlay::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_camera", "camera"), &CameraOverlay::set_camera);
	ClassDB::bind_method(D_METHOD("get_camera"), &CameraOverlay::get_camera);
	ClassDB::bind_method(D_METHOD("set_enabled", "enabled"), &CameraOverlay::set_enabled);
	ClassDB::bind_method(D_METHOD("is_enabled"), &CameraOverlay::is_enabled);
	ClassDB::bind_method(D_METHOD("set_clear_depth", "clear_depth"), &CameraOverlay::set_clear_depth);
	ClassDB::bind_method(D_METHOD("is_clear_depth"), &CameraOverlay::is_clear_depth);
	ClassDB::bind_method(D_METHOD("set_render_shadows", "render_shadows"), &CameraOverlay::set_render_shadows);
	ClassDB::bind_method(D_METHOD("is_rendering_shadows"), &CameraOverlay::is_rendering_shadows);
	ClassDB::bind_method(D_METHOD("set_base_lighting", "base_lighting"), &CameraOverlay::set_base_lighting);
	ClassDB::bind_method(D_METHOD("is_using_base_lighting"), &CameraOverlay::is_using_base_lighting);
	ClassDB::bind_method(D_METHOD("set_msaa_3d", "msaa"), &CameraOverlay::set_msaa_3d);
	ClassDB::bind_method(D_METHOD("get_msaa_3d"), &CameraOverlay::get_msaa_3d);
	ClassDB::bind_method(D_METHOD("set_canvas_cull_mask", "mask"), &CameraOverlay::set_canvas_cull_mask);
	ClassDB::bind_method(D_METHOD("get_canvas_cull_mask"), &CameraOverlay::get_canvas_cull_mask);
	ClassDB::bind_method(D_METHOD("set_draw_canvas_items", "draw"), &CameraOverlay::set_draw_canvas_items);
	ClassDB::bind_method(D_METHOD("is_drawing_canvas_items"), &CameraOverlay::is_drawing_canvas_items);
	ClassDB::bind_method(D_METHOD("set_canvas_pixels_per_unit", "pixels_per_unit"), &CameraOverlay::set_canvas_pixels_per_unit);
	ClassDB::bind_method(D_METHOD("get_canvas_pixels_per_unit"), &CameraOverlay::get_canvas_pixels_per_unit);
	ClassDB::bind_method(D_METHOD("set_material", "material"), &CameraOverlay::set_material);
	ClassDB::bind_method(D_METHOD("get_material"), &CameraOverlay::get_material);
	ClassDB::bind_method(D_METHOD("set_canvas_layers", "layers"), &CameraOverlay::set_canvas_layers);
	ClassDB::bind_method(D_METHOD("get_canvas_layers"), &CameraOverlay::get_canvas_layers);

	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "camera", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Camera2D,Camera3D"), "set_camera", "get_camera");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "clear_depth"), "set_clear_depth", "is_clear_depth");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "render_shadows"), "set_render_shadows", "is_rendering_shadows");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "base_lighting"), "set_base_lighting", "is_using_base_lighting");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "msaa_3d", PROPERTY_HINT_ENUM, "Inherit:-1,Disabled:0,2x:1,4x:2,8x:3"), "set_msaa_3d", "get_msaa_3d");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "draw_canvas_items"), "set_draw_canvas_items", "is_drawing_canvas_items");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "canvas_pixels_per_unit", PROPERTY_HINT_RANGE, "0.01,10000,0.01,or_greater"), "set_canvas_pixels_per_unit", "get_canvas_pixels_per_unit");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "canvas_cull_mask", PROPERTY_HINT_LAYERS_2D_RENDER), "set_canvas_cull_mask", "get_canvas_cull_mask");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "material", PROPERTY_HINT_RESOURCE_TYPE, "CanvasItemMaterial,ShaderMaterial"), "set_material", "get_material");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "canvas_layers", PROPERTY_HINT_TYPE_STRING, itos(Variant::NODE_PATH) + ":"), "set_canvas_layers", "get_canvas_layers");
}
