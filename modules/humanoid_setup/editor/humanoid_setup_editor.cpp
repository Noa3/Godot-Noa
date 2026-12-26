/**************************************************************************/
/*  humanoid_setup_editor.cpp                                             */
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

#include "humanoid_setup_editor.h"

#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "editor/import/3d/scene_import_settings.h"
#include "editor/scene/3d/bone_map_editor_plugin.h"
#include "scene/3d/skeleton_3d.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/label.h"
#include "scene/resources/bone_map.h"
#include "scene/resources/skeleton_profile.h"

static const char *BONE_MAP_PROPERTY = "retarget/bone_map";

static Skeleton3D *_get_selected_skeleton() {
	SceneImportSettingsDialog *dialog = SceneImportSettingsDialog::get_singleton();
	if (!dialog || !dialog->is_visible()) {
		return nullptr;
	}
	return Object::cast_to<Skeleton3D>(dialog->get_selected_node());
}

HumanoidSetupInspectorPlugin::Result HumanoidSetupInspectorPlugin::evaluate(const Ref<BoneMap> &p_bone_map) {
	Result result;
	if (p_bone_map.is_null() || p_bone_map->get_profile().is_null()) {
		return result;
	}
	Ref<SkeletonProfile> profile = p_bone_map->get_profile();
	result.total = profile->get_bone_size();
	for (int i = 0; i < result.total; i++) {
		const StringName profile_bone = profile->get_bone_name(i);
		if (p_bone_map->get_skeleton_bone_name(profile_bone) != StringName()) {
			result.mapped++;
		} else {
			result.missing.push_back(profile_bone);
		}
	}
	return result;
}

String HumanoidSetupInspectorPlugin::describe(const Result &p_result) {
	if (p_result.total == 0) {
		return TTR("No humanoid mapping yet.");
	}
	String text = vformat(TTR("%d of %d humanoid bones found."), p_result.mapped, p_result.total);
	if (!p_result.missing.is_empty()) {
		const int shown = MIN(p_result.missing.size(), 6);
		PackedStringArray names;
		for (int i = 0; i < shown; i++) {
			names.push_back(p_result.missing[i]);
		}
		text += "\n" + vformat(TTR("Missing: %s"), String(", ").join(names));
		if (p_result.missing.size() > shown) {
			text += vformat(TTR(" and %d more"), p_result.missing.size() - shown);
		}
		text += "\n" + TTR("Pick the missing bones by hand in the Bone Map below.");
	}
	return text;
}

bool HumanoidSetupInspectorPlugin::can_handle(Object *p_object) {
	// The Advanced Import Settings edit a private data object, found by its class name.
	return p_object && p_object->get_class() == "SceneImportSettingsData" && _get_selected_skeleton() != nullptr;
}

void HumanoidSetupInspectorPlugin::parse_begin(Object *p_object) {
	Ref<BoneMap> current = p_object->get(BONE_MAP_PROPERTY);
	HumanoidSetupButton *control = memnew(HumanoidSetupButton);
	control->setup(p_object, current);
	add_custom_control(control);
}

void HumanoidSetupButton::_pressed() {
	Object *data_obj = ObjectDB::get_instance(data_object);
	Skeleton3D *skeleton = _get_selected_skeleton();
	if (!data_obj || !skeleton) {
		return;
	}
	Ref<BoneMap> bone_map;
	bone_map.instantiate();
	Ref<SkeletonProfileHumanoid> profile;
	profile.instantiate();
	bone_map->set_profile(profile);
	BoneMapper::run_auto_mapping(skeleton, bone_map);

	// Goes through the data object, so the import settings store the map like any other edit.
	data_obj->set(BONE_MAP_PROPERTY, bone_map);
	data_obj->notify_property_list_changed();

	status_label->set_text(HumanoidSetupInspectorPlugin::describe(HumanoidSetupInspectorPlugin::evaluate(bone_map)));
}

void HumanoidSetupButton::setup(Object *p_data, const Ref<BoneMap> &p_current) {
	data_object = p_data->get_instance_id();

	button = memnew(Button);
	button->set_text(TTR("Set Up Humanoid"));
	button->set_tooltip_text(TTR("Creates a Bone Map with the humanoid profile and guesses the bones from their names. Animations of other humanoid models can then be used on this one."));
	button->connect(SceneStringName(pressed), callable_mp(this, &HumanoidSetupButton::_pressed));
	add_child(button);

	status_label = memnew(Label);
	status_label->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	status_label->set_text(HumanoidSetupInspectorPlugin::describe(HumanoidSetupInspectorPlugin::evaluate(p_current)));
	add_child(status_label);
}

void HumanoidSetupEditorPlugin::register_classes() {
	GDREGISTER_ABSTRACT_CLASS(HumanoidSetupInspectorPlugin);
	GDREGISTER_ABSTRACT_CLASS(HumanoidSetupButton);
	GDREGISTER_ABSTRACT_CLASS(HumanoidSetupEditorPlugin);
}

HumanoidSetupEditorPlugin::HumanoidSetupEditorPlugin() {
	Ref<HumanoidSetupInspectorPlugin> inspector_plugin;
	inspector_plugin.instantiate();
	add_inspector_plugin(inspector_plugin);
}

#endif // TOOLS_ENABLED
