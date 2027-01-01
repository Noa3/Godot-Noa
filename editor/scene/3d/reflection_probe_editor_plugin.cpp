/**************************************************************************/
/*  reflection_probe_editor_plugin.cpp                                    */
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

#include "reflection_probe_editor_plugin.h"

#include "core/io/file_access.h"
#include "core/io/resource_saver.h"
#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/label.h"
#include "scene/gui/option_button.h"
#include "scene/main/scene_tree.h"

void ReflectionProbeEditorPlugin::_bake() {
	if (!probe) {
		return;
	}
	if (probe->get_update_mode() == ReflectionProbe::UPDATE_ALWAYS) {
		EditorNode::get_singleton()->show_warning(TTR("A reflection probe in Always mode captures every frame and has nothing to bake. Set the update mode to Baked first."));
		return;
	}
	const String scene_path = get_tree()->get_edited_scene_root() ? get_tree()->get_edited_scene_root()->get_scene_file_path() : String();
	if (scene_path.is_empty() && (probe->get_baked_data().is_null() || !probe->get_baked_data()->get_path().is_resource_file())) {
		EditorNode::get_singleton()->show_warning(TTR("Save the scene first. The baked data is stored in a file next to the scene."));
		return;
	}
	if (probe->is_baking()) {
		return;
	}
	if (!probe->is_connected("bake_finished", callable_mp(this, &ReflectionProbeEditorPlugin::_bake_finished))) {
		probe->connect("bake_finished", callable_mp(this, &ReflectionProbeEditorPlugin::_bake_finished), CONNECT_ONE_SHOT);
	}
	bake->set_disabled(true);
	status->set_text(TTR("Baking…"));
	if (probe->bake(ReflectionProbeData::Compression(compression->get_selected_id())) != OK) {
		bake->set_disabled(false);
		_update_status();
	}
}

void ReflectionProbeEditorPlugin::_bake_finished(const Ref<ReflectionProbeData> &p_data) {
	bake->set_disabled(false);
	if (!probe || p_data.is_null()) {
		if (probe) {
			EditorNode::get_singleton()->show_warning(TTR("Baking the reflection probe failed. It needs the Forward+ or Mobile renderer."));
		}
		return;
	}
	// Store the data as a file next to the scene, like VoxelGI does: the scene file stays small and the file is shipped with the export.
	Ref<ReflectionProbeData> old_data = probe->get_baked_data();
	String path;
	const String scene_path = get_tree()->get_edited_scene_root() ? get_tree()->get_edited_scene_root()->get_scene_file_path() : String();
	if (!scene_path.is_empty()) {
		path = scene_path.get_basename() + "." + String(probe->get_name()) + "_reflection.res";
	}
	if (!path.is_empty()) {
		p_data->set_path(path, true); // The scene then refers to the file and not to a copy inside the scene.
		Error err = ResourceSaver::save(p_data, path);
		if (err != OK) {
			EditorNode::get_singleton()->show_warning(vformat(TTR("Could not save the baked data to %s."), path));
		}
	}
	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Bake Reflection Probe"));
	ur->add_do_property(probe, "update_mode", ReflectionProbe::UPDATE_BAKED);
	ur->add_undo_property(probe, "update_mode", probe->get_update_mode());
	ur->add_do_property(probe, "baked_data", p_data);
	ur->add_undo_property(probe, "baked_data", Variant());
	ur->commit_action();
	_update_status();
}

void ReflectionProbeEditorPlugin::_update_status() {
	if (!probe) {
		return;
	}
	if (probe->is_baking()) {
		status->set_text(TTR("Baking…"));
		return;
	}
	Ref<ReflectionProbeData> data = probe->get_baked_data();
	if (data.is_null() || data->is_empty()) {
		status->set_text(TTR("Not baked"));
		status->remove_theme_color_override(SceneStringName(font_color));
		return;
	}
	const String size_text = String::humanize_size(data->get_data_size());
	if (probe->is_baked_data_outdated()) {
		status->set_text(vformat(TTR("Baked data (%s) is out of date. Bake again."), size_text));
		status->add_theme_color_override(SceneStringName(font_color), Color(1.0, 0.7, 0.2));
	} else {
		status->set_text(vformat(TTR("Baked, up to date (%s)"), size_text));
		status->remove_theme_color_override(SceneStringName(font_color));
	}
}

void ReflectionProbeEditorPlugin::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_PROCESS: {
			// The scene hash walks the scene, so the status is only refreshed a few times per second.
			status_timer -= get_process_delta_time();
			if (status_timer <= 0.0) {
				status_timer = 0.75;
				_update_status();
			}
		} break;
	}
}

void ReflectionProbeEditorPlugin::edit(Object *p_object) {
	ReflectionProbe *p = Object::cast_to<ReflectionProbe>(p_object);
	if (!p) {
		return;
	}
	probe = p;
	status_timer = 0.0;
}

bool ReflectionProbeEditorPlugin::handles(Object *p_object) const {
	return p_object->is_class("ReflectionProbe");
}

void ReflectionProbeEditorPlugin::make_visible(bool p_visible) {
	if (p_visible) {
		bake_hb->show();
		set_process(true);
	} else {
		bake_hb->hide();
		set_process(false);
		probe = nullptr;
	}
}

ReflectionProbeEditorPlugin::ReflectionProbeEditorPlugin() {
	bake_hb = memnew(HBoxContainer);
	bake_hb->hide();

	bake = memnew(Button);
	bake->set_theme_type_variation(SceneStringName(FlatButton));
	bake->set_button_icon(EditorNode::get_singleton()->get_editor_theme()->get_icon(SNAME("Bake"), EditorStringName(EditorIcons)));
	bake->set_text(TTR("Bake Reflection Probe"));
	bake->set_tooltip_text(TTR("Captures the probe once, filters it for every roughness and stores the result in a file next to the scene. The probe then shows this file (update mode Baked) and captures nothing when the scene loads."));
	bake->connect(SceneStringName(pressed), callable_mp(this, &ReflectionProbeEditorPlugin::_bake));
	bake_hb->add_child(bake);

	compression = memnew(OptionButton);
	compression->add_item(TTR("No compression"), ReflectionProbeData::COMPRESSION_NONE);
	compression->add_item(TTR("BC6H (HDR)"), ReflectionProbeData::COMPRESSION_BPTC);
	compression->add_item(TTR("ASTC 6x6 (HDR, smallest)"), ReflectionProbeData::COMPRESSION_ASTC);
	compression->select(1);
	compression->set_tooltip_text(TTR("How the baked levels are stored in the file. The renderer decodes them when the probe loads, so every platform can use every format."));
	bake_hb->add_child(compression);

	status = memnew(Label);
	bake_hb->add_child(status);

	add_control_to_container(CONTAINER_SPATIAL_EDITOR_MENU, bake_hb);
}
