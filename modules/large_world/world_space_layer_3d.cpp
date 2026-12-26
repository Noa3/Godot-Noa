/**************************************************************************/
/*  world_space_layer_3d.cpp                                              */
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

#include "world_space_layer_3d.h"

#include "floating_origin.h"
#include "world_position.h"
#include "world_space_3d.h"

#include "core/config/engine.h"
#include "core/object/class_db.h"
#include "scene/3d/camera_3d.h"
#include "scene/gui/control.h"
#include "scene/gui/subviewport_container.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"

void WorldSpaceLayer3D::set_enabled(bool p_enabled) {
	enabled = p_enabled;
	if (container) {
		container->set_visible(enabled);
	}
	if (world_viewport) {
		world_viewport->set_update_mode(enabled ? SubViewport::UPDATE_ALWAYS : SubViewport::UPDATE_DISABLED);
	}
}

Node *WorldSpaceLayer3D::get_content_root() const {
	return world_viewport;
}

void WorldSpaceLayer3D::_build() {
	if (container) {
		return;
	}
	container = memnew(SubViewportContainer);
	container->set_name("WorldSpaceLayerContainer");
	container->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	container->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	container->set_stretch(true);
	add_child(container, false, INTERNAL_MODE_FRONT);

	world_viewport = memnew(SubViewport);
	world_viewport->set_name("WorldSpaceLayerViewport");
	world_viewport->set_use_own_world_3d(true);
	world_viewport->set_transparent_background(true);
	world_viewport->set_handle_input_locally(false);
	world_viewport->set_disable_input(true);
	container->add_child(world_viewport);

	layer_camera = memnew(Camera3D);
	layer_camera->set_name("WorldSpaceLayerCamera");
	world_viewport->add_child(layer_camera);
	layer_camera->make_current();

	set_enabled(enabled);
}

void WorldSpaceLayer3D::_adopt_children() {
	// Everything the developer puts under this node belongs to the other space and moves into its own 3D world.
	if (get_child_count(false) == 0) {
		return;
	}
	Vector<Node *> to_move;
	for (int i = 0; i < get_child_count(false); i++) {
		to_move.push_back(get_child(i, false));
	}
	for (Node *n : to_move) {
		n->reparent(world_viewport, false);
	}
}

void WorldSpaceLayer3D::_update_camera() {
	if (!enabled || !layer_camera || !is_inside_tree()) {
		return;
	}
	Camera3D *source = nullptr;
	if (!source_camera_path.is_empty()) {
		source = Object::cast_to<Camera3D>(get_node_or_null(source_camera_path));
	}
	if (!source) {
		Viewport *main_vp = Node::get_viewport();
		source = main_vp ? main_vp->get_camera_3d() : nullptr;
	}
	if (!source || !source->is_inside_tree()) {
		return;
	}
	FloatingOrigin *origin = nullptr;
	if (!origin_path.is_empty()) {
		origin = Object::cast_to<FloatingOrigin>(get_node_or_null(origin_path));
	}
	if (!origin) {
		origin = Object::cast_to<FloatingOrigin>(get_tree()->get_first_node_in_group("floating_origin"));
	}

	const Transform3D xf = source->is_physics_interpolated_and_enabled() ? source->get_global_transform_interpolated() : source->get_global_transform();
	Ref<WorldPosition> position;
	if (origin) {
		position = origin->to_world_position(xf.origin);
		if (position.is_valid() && position->get_space_id() != source_space_id) {
			double w[3];
			position->get_doubles(w);
			position = WorldPosition::from_doubles(w[0], w[1], w[2], source_space_id);
		}
	} else {
		position = WorldPosition::from_doubles(xf.origin.x, xf.origin.y, xf.origin.z, source_space_id);
	}
	if (position.is_null()) {
		return;
	}
	if (source_space_id != space_id) {
		if (!WorldSpace3D::has_space(space_id) || (source_space_id != 0 && !WorldSpace3D::has_space(source_space_id))) {
			return; // Not in the tree (yet).
		}
		position = WorldSpace3D::convert_position(position, space_id);
		if (position.is_null()) {
			return;
		}
	}
	double d[3];
	position->get_doubles(d);

	Transform3D layer_xf;
	layer_xf.basis = xf.basis.orthonormalized();
	layer_xf.origin = Vector3(d[0], d[1], d[2]);
	layer_camera->set_global_transform(layer_xf);

	layer_camera->set_projection(source->get_projection());
	layer_camera->set_fov(source->get_fov());
	layer_camera->set_size(source->get_size());
	layer_camera->set_keep_aspect_mode(source->get_keep_aspect_mode());
	layer_camera->set_h_offset(source->get_h_offset());
	layer_camera->set_v_offset(source->get_v_offset());
	layer_camera->set_frustum_offset(source->get_frustum_offset());
	layer_camera->set_near(near_distance);
	layer_camera->set_far(far_distance);
}

void WorldSpaceLayer3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			if (Engine::get_singleton()->is_editor_hint()) {
				return;
			}
			_build();
			if (get_layer() == 1) {
				set_layer(-10);
			}
			set_process_priority(1000);
			set_process_internal(true);
		} break;
		case NOTIFICATION_INTERNAL_PROCESS: {
			if (!world_viewport) {
				return;
			}
			_adopt_children();
			_update_camera();
		} break;
	}
}

PackedStringArray WorldSpaceLayer3D::get_configuration_warnings() const {
	PackedStringArray warnings = CanvasLayer::get_configuration_warnings();
	if (get_layer() >= 0) {
		warnings.push_back(RTR("Use a negative layer so that this space is drawn behind the main 3D view, and set the Environment background of the main view to Canvas."));
	}
	return warnings;
}

void WorldSpaceLayer3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_enabled", "enabled"), &WorldSpaceLayer3D::set_enabled);
	ClassDB::bind_method(D_METHOD("is_enabled"), &WorldSpaceLayer3D::is_enabled);
	ClassDB::bind_method(D_METHOD("set_space_id", "space_id"), &WorldSpaceLayer3D::set_space_id);
	ClassDB::bind_method(D_METHOD("get_space_id"), &WorldSpaceLayer3D::get_space_id);
	ClassDB::bind_method(D_METHOD("set_source_space_id", "space_id"), &WorldSpaceLayer3D::set_source_space_id);
	ClassDB::bind_method(D_METHOD("get_source_space_id"), &WorldSpaceLayer3D::get_source_space_id);
	ClassDB::bind_method(D_METHOD("set_source_camera", "path"), &WorldSpaceLayer3D::set_source_camera);
	ClassDB::bind_method(D_METHOD("get_source_camera"), &WorldSpaceLayer3D::get_source_camera);
	ClassDB::bind_method(D_METHOD("set_origin", "path"), &WorldSpaceLayer3D::set_origin);
	ClassDB::bind_method(D_METHOD("get_origin"), &WorldSpaceLayer3D::get_origin);
	ClassDB::bind_method(D_METHOD("set_near_distance", "near"), &WorldSpaceLayer3D::set_near_distance);
	ClassDB::bind_method(D_METHOD("get_near_distance"), &WorldSpaceLayer3D::get_near_distance);
	ClassDB::bind_method(D_METHOD("set_far_distance", "far"), &WorldSpaceLayer3D::set_far_distance);
	ClassDB::bind_method(D_METHOD("get_far_distance"), &WorldSpaceLayer3D::get_far_distance);
	ClassDB::bind_method(D_METHOD("get_world_viewport"), &WorldSpaceLayer3D::get_world_viewport);
	ClassDB::bind_method(D_METHOD("get_layer_camera"), &WorldSpaceLayer3D::get_layer_camera);
	ClassDB::bind_method(D_METHOD("get_content_root"), &WorldSpaceLayer3D::get_content_root);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "space_id", PROPERTY_HINT_RANGE, "0,1000000,1,or_greater"), "set_space_id", "get_space_id");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "source_space_id", PROPERTY_HINT_RANGE, "0,1000000,1,or_greater"), "set_source_space_id", "get_source_space_id");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "source_camera", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Camera3D"), "set_source_camera", "get_source_camera");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "origin", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "FloatingOrigin"), "set_origin", "get_origin");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "near_distance", PROPERTY_HINT_RANGE, "0.000001,1000000,0.000001,or_greater,exp"), "set_near_distance", "get_near_distance");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "far_distance", PROPERTY_HINT_RANGE, "0.001,100000000,0.001,or_greater,exp"), "set_far_distance", "get_far_distance");
}
