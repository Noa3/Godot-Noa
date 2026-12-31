/**************************************************************************/
/*  precision_editor.cpp                                                  */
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

#include "precision_editor.h"

#include "core/config/engine.h"
#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/os/os.h"
#include "editor/settings/editor_settings.h"

static const char *SETTING_ENABLED = "project_manager/godot_noa/open_with_matching_precision";
static const char *SETTING_PATH = "project_manager/godot_noa/other_precision_editor";

bool PrecisionEditor::is_double_build() {
#ifdef REAL_T_IS_DOUBLE
	return true;
#else
	return false;
#endif
}

bool PrecisionEditor::matching_enabled() {
	if (EditorSettings::get_singleton() && EditorSettings::get_singleton()->has_setting(SETTING_ENABLED)) {
		return EDITOR_GET(SETTING_ENABLED);
	}
	return true;
}

bool PrecisionEditor::project_wants_double(const PackedStringArray &p_features) {
	return p_features.has("Double Precision");
}

bool PrecisionEditor::project_path_wants_double(const String &p_project_path) {
	Ref<ConfigFile> cf;
	cf.instantiate();
	if (cf->load(p_project_path.path_join("project.godot")) != OK) {
		return is_double_build(); // Unreadable: no reason to switch editors.
	}
	return project_wants_double(cf->get_value("application", "config/features", PackedStringArray()));
}

String PrecisionEditor::_find_next_to_this_editor(bool p_double, String *r_looked_for) {
	const String exe = OS::get_singleton()->get_executable_path();
	const String dir = exe.get_base_dir();
	const String file = exe.get_file();
	if (file.is_empty()) {
		return String();
	}

	Vector<String> candidates;
	const String separators = "._-";
	if (p_double) {
		// "godot.linuxbsd.editor.x86_64" -> "godot.linuxbsd.editor.double.x86_64"
		for (int i = 1; i < file.length(); i++) {
			if (separators.find_char(file[i]) < 0) {
				continue;
			}
			for (int s = 0; s < separators.length(); s++) {
				candidates.push_back(file.substr(0, i) + String::chr(separators[s]) + "double" + file.substr(i));
			}
		}
		// "godot-b63-opt" -> "godot-b63-opt-double" (names without an extension: the new word goes at the end)
		for (int s = 0; s < separators.length(); s++) {
			candidates.push_back(file + String::chr(separators[s]) + "double");
		}
	} else {
		// "godot.linuxbsd.editor.double.x86_64" -> "godot.linuxbsd.editor.x86_64"
		for (int s = 0; s < separators.length(); s++) {
			const String token = String::chr(separators[s]) + "double";
			int from = 0;
			while (true) {
				const int at = file.find(token, from);
				if (at < 0) {
					break;
				}
				const int end = at + token.length();
				if (end == file.length() || separators.find_char(file[end]) >= 0) {
					candidates.push_back(file.substr(0, at) + file.substr(end));
				}
				from = at + 1;
			}
		}
	}

	if (r_looked_for) {
		// The name to show in messages: "double" goes before the last dot ("...editor.double.x86_64"), or comes off.
		const int last_dot = file.rfind_char('.');
		if (p_double) {
			*r_looked_for = last_dot > 0 ? file.substr(0, last_dot) + ".double" + file.substr(last_dot) : file + "-double";
		} else {
			*r_looked_for = candidates.is_empty() ? file : candidates[0];
		}
	}
	for (const String &candidate : candidates) {
		const String path = dir.path_join(candidate);
		if (FileAccess::exists(path) && !DirAccess::dir_exists_absolute(path)) {
			return path;
		}
	}
	return String();
}

String PrecisionEditor::find_other_editor(String *r_looked_for) {
	if (EditorSettings::get_singleton() && EditorSettings::get_singleton()->has_setting(SETTING_PATH)) {
		const String configured = EDITOR_GET(SETTING_PATH);
		if (!configured.is_empty()) {
			if (r_looked_for) {
				*r_looked_for = configured;
			}
			return FileAccess::exists(configured) ? configured : String();
		}
	}
	return _find_next_to_this_editor(!is_double_build(), r_looked_for);
}

String PrecisionEditor::get_editor_for_features(const PackedStringArray &p_features, bool *r_missing, String *r_looked_for) {
	if (r_missing) {
		*r_missing = false;
	}
	// A project without any features (new, or from a very old engine) tells nothing: stay in this editor.
	if (p_features.is_empty() || !matching_enabled()) {
		return String();
	}
	if (project_wants_double(p_features) == is_double_build()) {
		return String();
	}
	const String other = find_other_editor(r_looked_for);
	if (other.is_empty() && r_missing) {
		// Only the missing double editor is a problem. A normal project opened in a double editor just works.
		*r_missing = project_wants_double(p_features);
	}
	return other;
}

String PrecisionEditor::get_editor_for_project(const String &p_project_path, bool *r_missing, String *r_looked_for) {
	Ref<ConfigFile> cf;
	cf.instantiate();
	if (cf->load(p_project_path.path_join("project.godot")) != OK) {
		if (r_missing) {
			*r_missing = false;
		}
		return String();
	}
	return get_editor_for_features(cf->get_value("application", "config/features", PackedStringArray()), r_missing, r_looked_for);
}
