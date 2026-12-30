/**************************************************************************/
/*  unity_import_hint.cpp                                                 */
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

#include "unity_import_hint.h"

#include "unity_import_report.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/settings/editor_settings.h"
#include "scene/gui/dialogs.h"
#include "servers/display/display_server.h"

namespace {

bool checked = false;
ConfirmationDialog *dialog = nullptr;

void _turn_on() {
	// The same setting the converter writes; the version is unknown for files that were copied by hand.
	ProjectSettings::get_singleton()->set_setting("unity_import/source_unity_version", "unknown");
	ProjectSettings::get_singleton()->save();
	if (EditorFileSystem::get_singleton()) {
		EditorFileSystem::get_singleton()->scan();
	}
}

void _dismiss(const String &p_action) {
	if (p_action == "dont_ask") {
		EditorSettings::get_singleton()->set_project_metadata("unity_import", "hint_dismissed", true);
		dialog->hide();
	}
}

void _on_filesystem_changed() {
	if (checked) {
		return;
	}
	checked = true;
	if (UnityImportReport::is_active() || DisplayServer::get_singleton()->get_name() == "headless") {
		return;
	}
	if (bool(EditorSettings::get_singleton()->get_project_metadata("unity_import", "hint_dismissed", false))) {
		return;
	}
	int budget = 50000;
	String example;
	if (!UnityImportHint::contains_unity_files("res://", budget, &example)) {
		return;
	}
	dialog = memnew(ConfirmationDialog);
	dialog->set_title(TTR("Unity files found"));
	dialog->set_text(vformat(TTR("This project has files from Unity (for example %s), but it was not converted from Unity, so they are not imported.\n\nTurn on Unity import for this project? This adds the setting unity_import/source_unity_version to project.godot and imports those files. Nothing is changed unless you press the button."), example.get_file()));
	dialog->set_ok_button_text(TTR("Turn on Unity import"));
	dialog->set_cancel_button_text(TTR("Not now"));
	dialog->add_button(TTR("Don't ask again"), true, "dont_ask");
	dialog->connect(SceneStringName(confirmed), callable_mp_static(&_turn_on));
	dialog->connect("custom_action", callable_mp_static(&_dismiss));
	EditorNode::get_singleton()->get_gui_base()->add_child(dialog);
	dialog->popup_centered(Size2(560, 0));
}

} // namespace

bool UnityImportHint::contains_unity_files(const String &p_dir, int &p_budget, String *r_example) {
	Ref<DirAccess> da = DirAccess::open(p_dir);
	if (da.is_null() || FileAccess::exists(p_dir.path_join(".gdignore"))) {
		return false;
	}
	for (const String &f : da->get_files()) {
		if (--p_budget < 0) {
			return false;
		}
		const String ext = f.get_extension().to_lower();
		const bool unity_only = ext == "unity" || ext == "prefab" || ext == "mixer";
		const bool with_meta = (ext == "mat" || ext == "asset") && FileAccess::exists(p_dir.path_join(f) + ".meta");
		if (unity_only || with_meta) {
			if (r_example) {
				*r_example = p_dir.path_join(f);
			}
			return true;
		}
	}
	for (const String &d : da->get_directories()) {
		if (d.begins_with(".") || p_budget < 0) {
			continue;
		}
		if (contains_unity_files(p_dir.path_join(d), p_budget, r_example)) {
			return true;
		}
	}
	return false;
}

void UnityImportHint::start() {
	if (EditorFileSystem::get_singleton()) {
		EditorFileSystem::get_singleton()->connect("filesystem_changed", callable_mp_static(&_on_filesystem_changed));
	}
}
