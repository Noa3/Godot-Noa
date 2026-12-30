/**************************************************************************/
/*  unity_camera_stack.cpp                                                */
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

#include "unity_camera_stack.h"

#include "unity_import_report.h"

#include "core/object/class_db.h"
#include "scene/2d/camera_2d.h"
#include "scene/3d/camera_3d.h"
#include "scene/main/canvas_layer.h"

namespace {

void _collect(Node *p_node, HashMap<int64_t, Node *> &r_cameras, Vector<Node *> &r_bases, HashMap<int64_t, Vector<CanvasLayer *>> &r_canvases) {
	if (Object::cast_to<Camera2D>(p_node) || Object::cast_to<Camera3D>(p_node)) {
		if (p_node->has_meta("unity_camera")) {
			const Dictionary info = p_node->get_meta("unity_camera");
			if (info.has("file_id")) {
				r_cameras[int64_t(info["file_id"])] = p_node;
			}
			if (!(bool)info.get("overlay", false) && info.has("stack")) {
				r_bases.push_back(p_node);
			}
		}
	}
	if (CanvasLayer *cl = Object::cast_to<CanvasLayer>(p_node)) {
		if (cl->has_meta("unity_canvas_camera")) {
			r_canvases[int64_t(cl->get_meta("unity_canvas_camera"))].push_back(cl);
		}
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_collect(p_node->get_child(i), r_cameras, r_bases, r_canvases);
	}
}

} // namespace

int UnityCameraStacks::build(Node *p_root) {
	if (!p_root) {
		return 0;
	}
	HashMap<int64_t, Node *> cameras;
	Vector<Node *> bases;
	HashMap<int64_t, Vector<CanvasLayer *>> canvases;
	_collect(p_root, cameras, bases, canvases);
	if (bases.is_empty()) {
		return 0;
	}
	if (!ClassDB::class_exists("CameraStack") || !ClassDB::class_exists("CameraOverlay")) {
		UnityImportReport::count("warning:URP camera stack: the camera_stack module is not in this build, overlay cameras stay off");
		return 0;
	}
	int built = 0;
	for (Node *base : bases) {
		const Dictionary base_info = base->get_meta("unity_camera");
		const Array ids = base_info["stack"];
		Node *stack = Object::cast_to<Node>(ClassDB::instantiate("CameraStack"));
		if (!stack) {
			continue;
		}
		stack->set_name("CameraStack");
		base->add_child(stack, true);
		Array overlays;
		PackedInt64Array masks;
		for (int i = 0; i < ids.size(); i++) {
			Node **camera = cameras.getptr(int64_t(ids[i]));
			if (!camera) {
				UnityImportReport::count("warning:URP camera stack: an overlay camera of the stack is not in the file (a camera of another scene or prefab)");
				continue;
			}
			const Dictionary info = (*camera)->get_meta("unity_camera");
			Ref<Resource> overlay = Object::cast_to<Resource>(ClassDB::instantiate("CameraOverlay"));
			overlay->set("camera", stack->get_path_to(*camera));
			overlay->set("clear_depth", info.get("clear_depth", true));
			overlay->set("render_shadows", info.get("render_shadows", true));
			masks.push_back(info.has("culling_mask") ? (int64_t(info["culling_mask"]) & 0xFFFFFFFF) : int64_t(-1));
			Array layers;
			if (const Vector<CanvasLayer *> *bound = canvases.getptr(int64_t(info.get("file_id", 0)))) {
				for (CanvasLayer *cl : *bound) {
					layers.push_back(stack->get_path_to(cl));
				}
			}
			overlay->set("canvas_layers", layers);
			overlays.push_back(overlay);
			if (!(bool)info.get("clear_depth", true)) {
				UnityImportReport::count("warning:URP overlay camera with Clear Depth off: drawn on top of the view below it (depth is always cleared)");
			}
		}
		stack->set("overlays", overlays);
		if (base_info.has("culling_mask")) {
			// Unity's culling masks decide what each camera draws, also of the 2D sprites: layers only an overlay camera has are drawn
			// by that overlay and left out of the base view.
			stack->call("apply_culling_masks", int64_t(base_info["culling_mask"]) & 0xFFFFFFFF, masks);
		}
		UnityImportReport::count("converted:URP camera stack -> CameraStack node with " + itos(overlays.size()) + " overlay(s)");
		built++;
	}
	return built;
}
