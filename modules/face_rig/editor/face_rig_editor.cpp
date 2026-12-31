/**************************************************************************/
/*  face_rig_editor.cpp                                                   */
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

#include "face_rig_editor.h"

#include "../face_rig_3d.h"

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/flow_container.h"
#include "scene/gui/label.h"
#include "scene/scene_string_names.h"

// ---------------------------------------------------------------------------------------------------------------
// Inspector panel

bool EditorInspectorPluginFaceRig::can_handle(Object *p_object) {
	return Object::cast_to<FaceRig3D>(p_object) != nullptr;
}

void EditorInspectorPluginFaceRig::parse_begin(Object *p_object) {
	FaceRig3D *rig = Object::cast_to<FaceRig3D>(p_object);
	ERR_FAIL_NULL(rig);
	const ObjectID rig_id = rig->get_instance_id();

	VBoxContainer *box = memnew(VBoxContainer);

	Label *status = memnew(Label);
	status->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	if (rig->is_inside_tree()) {
		const Dictionary report = rig->get_report();
		int blend_shapes = 0;
		for (const Variant &m : (Array)report["meshes"]) {
			blend_shapes += (int)((Dictionary)m)["blend_shapes"];
		}
		const int found = rig->get_matched_shape_count();
		status->set_text(vformat(TTR("%d of %d ARKit face shapes found on %d mesh(es)."), found, FaceRig3D::SHAPE_MAX, ((Array)report["meshes"]).size()));
		if (found == 0) {
			status->add_theme_color_override(SceneStringName(font_color), EditorNode::get_singleton()->get_editor_theme()->get_color(SNAME("warning_color"), EditorStringName(Editor)));
			status->set_text(status->get_text() + " " + vformat(TTR("%d blend shapes exist but none has an ARKit name."), blend_shapes));
		} else {
			const PackedStringArray missing = report["missing_shapes"];
			status->set_tooltip_text(TTR("Not found:") + " " + String(", ").join(missing));
			status->set_mouse_filter(Control::MOUSE_FILTER_PASS);
		}
	} else {
		status->set_text(TTR("Add the node to the scene to see which shapes were found."));
	}
	box->add_child(status);

	Label *title = memnew(Label);
	title->set_text(TTR("Set the Shapes below to an expression:"));
	box->add_child(title);

	HFlowContainer *flow = memnew(HFlowContainer);
	for (const String &name : FaceExpression::get_preset_names()) {
		Button *button = memnew(Button);
		button->set_text(name.capitalize());
		button->set_theme_type_variation("FlatButton");
		button->connect(SceneStringName(pressed), callable_mp(this, &EditorInspectorPluginFaceRig::_expression_pressed).bind(name, rig_id));
		flow->add_child(button);
	}
	box->add_child(flow);

	HBoxContainer *row = memnew(HBoxContainer);
	Button *reset = memnew(Button);
	reset->set_text(TTR("Reset Shapes"));
	reset->connect(SceneStringName(pressed), callable_mp(this, &EditorInspectorPluginFaceRig::_reset_pressed).bind(rig_id));
	row->add_child(reset);
	Button *refresh = memnew(Button);
	refresh->set_text(TTR("Find Meshes and Bones Again"));
	refresh->connect(SceneStringName(pressed), callable_mp(this, &EditorInspectorPluginFaceRig::_refresh_pressed).bind(rig_id));
	row->add_child(refresh);
	box->add_child(row);

	add_custom_control(box);
}

void EditorInspectorPluginFaceRig::_expression_pressed(const String &p_name, ObjectID p_rig) {
	FaceRig3D *rig = Object::cast_to<FaceRig3D>(ObjectDB::get_instance(p_rig));
	ERR_FAIL_NULL(rig);
	Ref<FaceExpression> expression = FaceExpression::create_preset(p_name);
	Dictionary weights;
	if (expression.is_valid()) {
		weights = expression->get_weights();
	}
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTR("Set face expression: %s"), p_name), UndoRedo::MERGE_DISABLE, rig);
	undo_redo->add_do_method(rig, "reset_shapes");
	undo_redo->add_do_method(rig, "set_shape_weights", weights);
	undo_redo->add_undo_method(rig, "reset_shapes");
	undo_redo->add_undo_method(rig, "set_shape_weights", rig->get_shape_weights());
	undo_redo->commit_action();
}

void EditorInspectorPluginFaceRig::_reset_pressed(ObjectID p_rig) {
	FaceRig3D *rig = Object::cast_to<FaceRig3D>(ObjectDB::get_instance(p_rig));
	ERR_FAIL_NULL(rig);
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Reset face shapes"), UndoRedo::MERGE_DISABLE, rig);
	undo_redo->add_do_method(rig, "reset_shapes");
	undo_redo->add_undo_method(rig, "reset_shapes");
	undo_redo->add_undo_method(rig, "set_shape_weights", rig->get_shape_weights());
	undo_redo->commit_action();
}

void EditorInspectorPluginFaceRig::_refresh_pressed(ObjectID p_rig) {
	FaceRig3D *rig = Object::cast_to<FaceRig3D>(ObjectDB::get_instance(p_rig));
	ERR_FAIL_NULL(rig);
	rig->refresh();
	rig->notify_property_list_changed();
}

// ---------------------------------------------------------------------------------------------------------------
// Import

int FaceRigPostImport::count_face_shapes(Node *p_node) {
	bool found[FaceRig3D::SHAPE_MAX] = {};
	LocalVector<Node *> stack;
	stack.push_back(p_node);
	while (!stack.is_empty()) {
		Node *node = stack[stack.size() - 1];
		stack.remove_at(stack.size() - 1);
		if (const MeshInstance3D *mi = Object::cast_to<MeshInstance3D>(node)) {
			if (mi->get_mesh().is_valid()) {
				for (int i = 0; i < mi->get_blend_shape_count(); i++) {
					const int shape = FaceShapes::match_shape(mi->get_mesh()->get_blend_shape_name(i));
					if (shape >= 0) {
						found[shape] = true;
					}
				}
			}
		}
		for (int i = 0; i < node->get_child_count(); i++) {
			stack.push_back(node->get_child(i));
		}
	}
	int count = 0;
	for (bool f : found) {
		count += f ? 1 : 0;
	}
	return count;
}

// Written against the lists directly: the script-facing helpers of the base class work only for plugins written in a script.
void FaceRigPostImport::get_import_options(const String &p_path, List<ResourceImporter::ImportOption> *r_options) {
	r_options->push_back(ResourceImporter::ImportOption(PropertyInfo(Variant::INT, "face_rig/add_node", PROPERTY_HINT_ENUM, "Auto,Always,Never"), (int)MODE_AUTO));
}

void FaceRigPostImport::post_process(Node *p_scene, const HashMap<StringName, Variant> &p_options) {
	const Mode mode = p_options.has("face_rig/add_node") ? (Mode)(int)p_options["face_rig/add_node"] : MODE_AUTO;
	if (mode == MODE_NEVER || !p_scene) {
		return;
	}
	if (!p_scene->find_children("*", "FaceRig3D", true, false).is_empty()) {
		return; // The model already carries one.
	}
	if (mode == MODE_AUTO && count_face_shapes(p_scene) < 10) {
		return;
	}
	FaceRig3D *rig = memnew(FaceRig3D);
	rig->set_name("FaceRig");
	p_scene->add_child(rig, true);
	rig->set_owner(p_scene);
}

// ---------------------------------------------------------------------------------------------------------------

static Ref<FaceRigPostImport> post_import_plugin;

static void _editor_init() {
	Ref<EditorInspectorPluginFaceRig> plugin;
	plugin.instantiate();
	EditorInspector::add_inspector_plugin(plugin);
}

void FaceRigEditor::initialize() {
	post_import_plugin.instantiate();
	ResourceImporterScene::add_post_importer_plugin(post_import_plugin, true);
	EditorNode::add_init_callback(_editor_init);
}

void FaceRigEditor::uninitialize() {
	if (post_import_plugin.is_valid()) {
		ResourceImporterScene::remove_post_importer_plugin(post_import_plugin);
		post_import_plugin.unref();
	}
}
