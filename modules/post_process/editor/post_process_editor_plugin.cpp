/**************************************************************************/
/*  post_process_editor_plugin.cpp                                        */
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

#ifdef TOOLS_ENABLED

#include "post_process_editor_plugin.h"

#include "../post_process.h"
#include "../post_process_volume.h"

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/scene/3d/gizmos/gizmo_3d_helper.h"
#include "editor/scene/3d/node_3d_editor_plugin.h"
#include "editor/scene/3d/node_3d_editor_viewport.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/button.h"

/* Gizmo */

PostProcessVolumeGizmoPlugin::PostProcessVolumeGizmoPlugin() {
	helper.instantiate();
	create_material("box_material", Color(0.95, 0.78, 0.25));
	create_material("blend_material", Color(0.95, 0.78, 0.25, 0.35));
	create_icon_material("volume_icon", EditorNode::get_singleton()->get_editor_theme()->get_icon(SNAME("Environment"), EditorStringName(EditorIcons)));
	create_handle_material("handles");
}

bool PostProcessVolumeGizmoPlugin::has_gizmo(Node3D *p_spatial) {
	return Object::cast_to<PostProcessVolume3D>(p_spatial) != nullptr;
}

String PostProcessVolumeGizmoPlugin::get_gizmo_name() const {
	return "PostProcessVolume3D";
}

int PostProcessVolumeGizmoPlugin::get_priority() const {
	return -1;
}

String PostProcessVolumeGizmoPlugin::get_handle_name(const EditorNode3DGizmo *p_gizmo, int p_id, bool p_secondary) const {
	return helper->box_get_handle_name(p_id);
}

Variant PostProcessVolumeGizmoPlugin::get_handle_value(const EditorNode3DGizmo *p_gizmo, int p_id, bool p_secondary) const {
	return Object::cast_to<PostProcessVolume3D>(p_gizmo->get_node_3d())->get_size();
}

void PostProcessVolumeGizmoPlugin::begin_handle_action(const EditorNode3DGizmo *p_gizmo, int p_id, bool p_secondary) {
	helper->initialize_handle_action(get_handle_value(p_gizmo, p_id, p_secondary), p_gizmo->get_node_3d()->get_global_transform());
}

void PostProcessVolumeGizmoPlugin::set_handle(const EditorNode3DGizmo *p_gizmo, int p_id, bool p_secondary, Camera3D *p_camera, const Point2 &p_point) {
	PostProcessVolume3D *volume = Object::cast_to<PostProcessVolume3D>(p_gizmo->get_node_3d());
	Vector3 size = volume->get_size();

	Vector3 sg[2];
	helper->get_segment(p_camera, p_point, sg);

	Vector3 position;
	helper->box_set_handle(sg, p_id, size, position);
	volume->set_size(size);
	volume->set_global_position(position);
}

void PostProcessVolumeGizmoPlugin::commit_handle(const EditorNode3DGizmo *p_gizmo, int p_id, bool p_secondary, const Variant &p_restore, bool p_cancel) {
	helper->box_commit_handle(TTR("Change Post-Process Volume Size"), p_cancel, p_gizmo->get_node_3d());
}

static void _add_box_lines(const Vector3 &p_size, Vector<Vector3> &r_lines) {
	AABB aabb;
	aabb.size = p_size;
	aabb.position = p_size / -2;
	for (int i = 0; i < 12; i++) {
		Vector3 a, b;
		aabb.get_edge(i, a, b);
		r_lines.push_back(a);
		r_lines.push_back(b);
	}
}

void PostProcessVolumeGizmoPlugin::redraw(EditorNode3DGizmo *p_gizmo) {
	PostProcessVolume3D *volume = Object::cast_to<PostProcessVolume3D>(p_gizmo->get_node_3d());

	p_gizmo->clear();
	p_gizmo->add_unscaled_billboard(get_material("volume_icon", p_gizmo), 0.05);

	if (volume->is_global()) {
		return;
	}

	Vector<Vector3> lines;
	_add_box_lines(volume->get_size(), lines);
	p_gizmo->add_lines(lines, get_material("box_material", p_gizmo));
	p_gizmo->add_collision_segments(lines);

	// The outer box shows where the effect has faded out completely.
	if (volume->get_blend_distance() > 0.0f) {
		Vector<Vector3> outer;
		_add_box_lines(volume->get_size() + Vector3(1, 1, 1) * (volume->get_blend_distance() * 2.0f), outer);
		p_gizmo->add_lines(outer, get_material("blend_material", p_gizmo));
	}

	p_gizmo->add_handles(helper->box_get_handles(volume->get_size()), get_material("handles"));
}

/* Plugin */

void PostProcessEditorPlugin::_register_cameras(bool p_register) {
	PostProcess *post_process = PostProcess::get_singleton();
	Node3DEditor *editor = Node3DEditor::get_singleton();
	if (!post_process || !editor || cameras_registered == p_register) {
		return;
	}
	for (int i = 0; i < 4; i++) {
		Node3DEditorViewport *viewport = editor->get_editor_viewport(i);
		Camera3D *camera = viewport ? viewport->get_camera_3d() : nullptr;
		if (!camera) {
			continue;
		}
		if (p_register) {
			post_process->add_preview_camera(camera);
		} else {
			post_process->remove_preview_camera(camera);
		}
	}
	cameras_registered = p_register;
}

void PostProcessEditorPlugin::_preview_toggled(bool p_pressed) {
	if (PostProcess::get_singleton()) {
		PostProcess::get_singleton()->set_editor_preview(p_pressed);
	}
	EditorSettings::get_singleton()->set_project_metadata("post_process", "editor_preview", p_pressed);
}

void PostProcessEditorPlugin::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			const bool preview = EditorSettings::get_singleton()->get_project_metadata("post_process", "editor_preview", true);
			preview_button->set_pressed_no_signal(preview);
			preview_button->set_button_icon(EditorNode::get_singleton()->get_editor_theme()->get_icon(SNAME("Environment"), EditorStringName(EditorIcons)));
			if (PostProcess::get_singleton()) {
				PostProcess::get_singleton()->set_editor_preview(preview);
			}
			_register_cameras(true);
		} break;
		case NOTIFICATION_EXIT_TREE: {
			_register_cameras(false);
		} break;
	}
}

PostProcessEditorPlugin::PostProcessEditorPlugin() {
	preview_button = memnew(Button);
	preview_button->set_toggle_mode(true);
	preview_button->set_theme_type_variation(SceneStringName(FlatButton));
	preview_button->set_text(TTR("Post-Processing"));
	preview_button->set_tooltip_text(TTR("Show the post-processing volumes of the scene in the 3D views."));
	preview_button->set_accessibility_name(TTRC("Post-Processing"));
	preview_button->connect(SceneStringName(toggled), callable_mp(this, &PostProcessEditorPlugin::_preview_toggled));
	add_control_to_container(CONTAINER_SPATIAL_EDITOR_MENU, preview_button);

	gizmo_plugin.instantiate();
	Node3DEditor::get_singleton()->add_gizmo_plugin(gizmo_plugin);
}

#endif // TOOLS_ENABLED
