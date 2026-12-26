/**************************************************************************/
/*  audio_shape_player_3d_gizmo_plugin.cpp                                */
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

#include "audio_shape_player_3d_gizmo_plugin.h"

#include "../audio_shape_player_3d.h"

#include "core/math/geometry_3d.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/3d/node_3d_editor_plugin.h"
#include "editor/settings/editor_settings.h"

// Handles: Box: 0 = X, 1 = Y, 2 = Z (half of the size). Sphere: 0 = radius. Capsule: 0 = radius, 1 = height.

AudioShapePlayer3DGizmoPlugin::AudioShapePlayer3DGizmoPlugin() {
	Color gizmo_color = EDITOR_GET("editors/3d_gizmos/gizmo_colors/stream_player_3d");

	create_icon_material("audio_shape_icon", EditorNode::get_singleton()->get_editor_theme()->get_icon(SNAME("Gizmo3DSamplePlayer"), EditorStringName(EditorIcons)));
	create_material("audio_shape_material", gizmo_color);
	create_material("audio_shape_material_faint", gizmo_color * Color(1, 1, 1, 0.35));
	create_handle_material("handles");
}

bool AudioShapePlayer3DGizmoPlugin::has_gizmo(Node3D *p_spatial) {
	return Object::cast_to<AudioShapePlayer3D>(p_spatial) != nullptr;
}

String AudioShapePlayer3DGizmoPlugin::get_gizmo_name() const {
	return "AudioShapePlayer3D";
}

int AudioShapePlayer3DGizmoPlugin::get_priority() const {
	return -1;
}

String AudioShapePlayer3DGizmoPlugin::get_handle_name(const EditorNode3DGizmo *p_gizmo, int p_id, bool p_secondary) const {
	AudioShapePlayer3D *player = Object::cast_to<AudioShapePlayer3D>(p_gizmo->get_node_3d());
	switch (player->get_source_shape()) {
		case AudioShapePlayer3D::SHAPE_BOX:
			return p_id == 0 ? TTR("Size X") : (p_id == 1 ? TTR("Size Y") : TTR("Size Z"));
		case AudioShapePlayer3D::SHAPE_CAPSULE:
			return p_id == 0 ? TTR("Radius") : TTR("Height");
		default:
			return TTR("Radius");
	}
}

Variant AudioShapePlayer3DGizmoPlugin::get_handle_value(const EditorNode3DGizmo *p_gizmo, int p_id, bool p_secondary) const {
	AudioShapePlayer3D *player = Object::cast_to<AudioShapePlayer3D>(p_gizmo->get_node_3d());
	switch (player->get_source_shape()) {
		case AudioShapePlayer3D::SHAPE_BOX:
			return player->get_size();
		case AudioShapePlayer3D::SHAPE_CAPSULE:
			return p_id == 0 ? player->get_radius() : player->get_height();
		default:
			return player->get_radius();
	}
}

void AudioShapePlayer3DGizmoPlugin::set_handle(const EditorNode3DGizmo *p_gizmo, int p_id, bool p_secondary, Camera3D *p_camera, const Point2 &p_point) {
	AudioShapePlayer3D *player = Object::cast_to<AudioShapePlayer3D>(p_gizmo->get_node_3d());

	Transform3D gi = player->get_global_transform().affine_inverse();
	Vector3 ray_from = gi.xform(p_camera->project_ray_origin(p_point));
	Vector3 ray_to = ray_from + gi.basis.xform(p_camera->project_ray_normal(p_point)) * 4096;

	// The axis the handle moves along, in the local space of the node.
	Vector3 axis;
	switch (player->get_source_shape()) {
		case AudioShapePlayer3D::SHAPE_BOX:
			axis[p_id] = 1.0f;
			break;
		case AudioShapePlayer3D::SHAPE_CAPSULE:
			axis = p_id == 0 ? Vector3(1, 0, 0) : Vector3(0, 1, 0);
			break;
		default:
			axis = Vector3(1, 0, 0);
			break;
	}

	Vector3 s[2] = { axis * -4096, axis * 4096 };
	Vector3 ra, rb;
	Geometry3D::get_closest_points_between_segments(s[0], s[1], ray_from, ray_to, ra, rb);
	float d = ra.dot(axis);
	if (Node3DEditor::get_singleton()->is_snap_enabled()) {
		d = Math::snapped(d, Node3DEditor::get_singleton()->get_translate_snap());
	}
	d = MAX(d, 0.001f);

	switch (player->get_source_shape()) {
		case AudioShapePlayer3D::SHAPE_BOX: {
			Vector3 size = player->get_size();
			size[p_id] = d * 2.0f;
			player->set_size(size);
		} break;
		case AudioShapePlayer3D::SHAPE_CAPSULE: {
			if (p_id == 0) {
				player->set_radius(d);
			} else {
				player->set_height(d * 2.0f);
			}
		} break;
		default: {
			player->set_radius(d);
		} break;
	}
}

void AudioShapePlayer3DGizmoPlugin::commit_handle(const EditorNode3DGizmo *p_gizmo, int p_id, bool p_secondary, const Variant &p_restore, bool p_cancel) {
	AudioShapePlayer3D *player = Object::cast_to<AudioShapePlayer3D>(p_gizmo->get_node_3d());

	if (p_cancel) {
		switch (player->get_source_shape()) {
			case AudioShapePlayer3D::SHAPE_BOX:
				player->set_size(p_restore);
				break;
			case AudioShapePlayer3D::SHAPE_CAPSULE:
				if (p_id == 0) {
					player->set_radius(p_restore);
				} else {
					player->set_height(p_restore);
				}
				break;
			default:
				player->set_radius(p_restore);
				break;
		}
		return;
	}

	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Change Audio Source Shape"));
	switch (player->get_source_shape()) {
		case AudioShapePlayer3D::SHAPE_BOX:
			ur->add_do_method(player, "set_size", player->get_size());
			ur->add_undo_method(player, "set_size", p_restore);
			break;
		case AudioShapePlayer3D::SHAPE_CAPSULE:
			if (p_id == 0) {
				ur->add_do_method(player, "set_radius", player->get_radius());
				ur->add_undo_method(player, "set_radius", p_restore);
			} else {
				ur->add_do_method(player, "set_height", player->get_height());
				ur->add_undo_method(player, "set_height", p_restore);
			}
			break;
		default:
			ur->add_do_method(player, "set_radius", player->get_radius());
			ur->add_undo_method(player, "set_radius", p_restore);
			break;
	}
	ur->commit_action();
}

static void _add_circle(Vector<Vector3> &r_lines, const Vector3 &p_center, const Vector3 &p_axis_a, const Vector3 &p_axis_b, float p_radius, int p_from_step = 0, int p_to_step = 32) {
	const int steps = 32;
	for (int i = p_from_step; i < p_to_step; i++) {
		const float a0 = Math::TAU * i / steps;
		const float a1 = Math::TAU * (i + 1) / steps;
		r_lines.push_back(p_center + (p_axis_a * Math::cos(a0) + p_axis_b * Math::sin(a0)) * p_radius);
		r_lines.push_back(p_center + (p_axis_a * Math::cos(a1) + p_axis_b * Math::sin(a1)) * p_radius);
	}
}

void AudioShapePlayer3DGizmoPlugin::redraw(EditorNode3DGizmo *p_gizmo) {
	p_gizmo->clear();

	AudioShapePlayer3D *player = Object::cast_to<AudioShapePlayer3D>(p_gizmo->get_node_3d());
	Ref<Material> material = get_material("audio_shape_material", p_gizmo);
	Ref<Material> icon = get_material("audio_shape_icon", p_gizmo);
	Ref<Material> handles_material = get_material("handles");

	Vector<Vector3> lines;
	Vector<Vector3> handles;

	switch (player->get_source_shape()) {
		case AudioShapePlayer3D::SHAPE_BOX: {
			const Vector3 h = player->get_size() * 0.5f;
			AABB aabb(-h, h * 2.0f);
			for (int i = 0; i < 12; i++) {
				Vector3 a, b;
				aabb.get_edge(i, a, b);
				lines.push_back(a);
				lines.push_back(b);
			}
			handles.push_back(Vector3(h.x, 0, 0));
			handles.push_back(Vector3(0, h.y, 0));
			handles.push_back(Vector3(0, 0, h.z));
		} break;
		case AudioShapePlayer3D::SHAPE_SPHERE: {
			const float r = player->get_radius();
			_add_circle(lines, Vector3(), Vector3(1, 0, 0), Vector3(0, 1, 0), r);
			_add_circle(lines, Vector3(), Vector3(1, 0, 0), Vector3(0, 0, 1), r);
			_add_circle(lines, Vector3(), Vector3(0, 1, 0), Vector3(0, 0, 1), r);
			handles.push_back(Vector3(r, 0, 0));
		} break;
		case AudioShapePlayer3D::SHAPE_CAPSULE: {
			const float r = player->get_radius();
			const float half_segment = MAX(player->get_height() * 0.5f - r, 0.0f);
			const Vector3 top(0, half_segment, 0);
			const Vector3 bottom(0, -half_segment, 0);
			_add_circle(lines, top, Vector3(1, 0, 0), Vector3(0, 0, 1), r);
			_add_circle(lines, bottom, Vector3(1, 0, 0), Vector3(0, 0, 1), r);
			// Half circles on the caps.
			_add_circle(lines, top, Vector3(1, 0, 0), Vector3(0, 1, 0), r, 0, 16);
			_add_circle(lines, top, Vector3(0, 0, 1), Vector3(0, 1, 0), r, 0, 16);
			_add_circle(lines, bottom, Vector3(1, 0, 0), Vector3(0, 1, 0), r, 16, 32);
			_add_circle(lines, bottom, Vector3(0, 0, 1), Vector3(0, 1, 0), r, 16, 32);
			for (const Vector3 &d : { Vector3(r, 0, 0), Vector3(-r, 0, 0), Vector3(0, 0, r), Vector3(0, 0, -r) }) {
				lines.push_back(top + d);
				lines.push_back(bottom + d);
			}
			handles.push_back(Vector3(r, 0, 0));
			handles.push_back(Vector3(0, player->get_height() * 0.5f, 0));
		} break;
		case AudioShapePlayer3D::SHAPE_PATH:
		case AudioShapePlayer3D::SHAPE_AREA: {
			// The line or the area is drawn by the Path3D or the Area3D itself.
		} break;
	}

	if (!lines.is_empty()) {
		p_gizmo->add_lines(lines, material);
		p_gizmo->add_collision_segments(lines);
	}
	if (!handles.is_empty()) {
		p_gizmo->add_handles(handles, handles_material);
	}
	p_gizmo->add_unscaled_billboard(icon, 0.05);
}
