/**************************************************************************/
/*  unity_input.cpp                                                       */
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

#include "unity_input.h"

#include "unity_yaml.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/variant/variant_parser.h"

Error UnityInput::convert_axes_text(const String &p_text, Result &r_result) {
	Vector<UnityYAML::Document> docs;
	if (UnityYAML::parse_documents(p_text, docs) != OK) {
		return ERR_PARSE_ERROR;
	}
	bool found = false;
	for (const UnityYAML::Document &doc : docs) {
		if (doc.type_name != "InputManager") {
			continue;
		}
		found = true;
		const Array axes = doc.data.get("m_Axes", Array());
		for (const Variant &entry : axes) {
			const Dictionary src = entry;
			Dictionary d;
			d["name"] = String(src.get("m_Name", "")).strip_edges();
			if (String(d["name"]).is_empty()) {
				continue;
			}
			d["descriptive_name"] = String(src.get("descriptiveName", ""));
			d["descriptive_negative_name"] = String(src.get("descriptiveNegativeName", ""));
			d["negative_button"] = String(src.get("negativeButton", ""));
			d["positive_button"] = String(src.get("positiveButton", ""));
			d["alt_negative_button"] = String(src.get("altNegativeButton", ""));
			d["alt_positive_button"] = String(src.get("altPositiveButton", ""));
			d["gravity"] = UnityYAML::to_float(src.get("gravity", 0));
			d["dead"] = UnityYAML::to_float(src.get("dead", 0));
			d["sensitivity"] = UnityYAML::to_float(src.get("sensitivity", 1));
			d["snap"] = UnityYAML::to_int(src.get("snap", 0)) != 0;
			d["invert"] = UnityYAML::to_int(src.get("invert", 0)) != 0;
			// Unity: 0 key or mouse button, 1 mouse movement, 2 joystick axis. The module uses the same numbers.
			d["type"] = (int)UnityYAML::to_int(src.get("type", 0));
			// Unity counts the axis from 0 (X axis); the module does the same.
			d["axis"] = (int)UnityYAML::to_int(src.get("axis", 0));
			// Unity: 0 = every joystick, 1..N = that joystick. The module uses the same numbers.
			d["joy_num"] = (int)UnityYAML::to_int(src.get("joyNum", 0));
			r_result.axes.push_back(d);
		}
	}
	return found ? OK : ERR_PARSE_ERROR;
}

Error UnityInput::convert_axes_file(const String &p_path, Result &r_result) {
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::READ);
	if (f.is_null()) {
		return ERR_FILE_CANT_OPEN;
	}
	return convert_axes_text(f->get_as_utf8_string(), r_result);
}

static void _find_actions(const String &p_dir, const String &p_res, Vector<String> &r_found) {
	Ref<DirAccess> da = DirAccess::open(p_dir);
	if (da.is_null()) {
		return;
	}
	da->list_dir_begin();
	for (String name = da->get_next(); !name.is_empty(); name = da->get_next()) {
		if (name.begins_with(".")) {
			continue;
		}
		if (da->current_is_dir()) {
			_find_actions(p_dir.path_join(name), p_res + "/" + name, r_found);
		} else if (name.get_extension().to_lower() == "inputactions") {
			r_found.push_back(p_res + "/" + name);
		}
	}
	da->list_dir_end();
}

String UnityInput::find_project_actions(const String &p_project_dir) {
	Vector<String> found;
	_find_actions(p_project_dir.path_join("Assets"), "res://Assets", found);
	for (const String &path : found) {
		if (path.get_file() == "InputSystem_Actions.inputactions") {
			return path;
		}
	}
	return found.size() == 1 ? found[0] : String();
}

Vector<String> UnityInput::make_project_settings(const String &p_project_dir, Vector<String> &r_warnings) {
	Vector<String> lines;
	Result result;
	const String manager_file = p_project_dir.path_join("ProjectSettings/InputManager.asset");
	if (FileAccess::exists(manager_file)) {
		if (convert_axes_file(manager_file, result) == OK && !result.axes.is_empty()) {
			lines.push_back("[input_manager]");
			lines.push_back("");
			String text;
			VariantWriter::write_to_string(result.axes, text);
			lines.push_back("axes=" + text);
			lines.push_back("");
		} else {
			r_warnings.push_back("ProjectSettings/InputManager.asset could not be read, the default axes are used.");
		}
	}
	const String actions = find_project_actions(p_project_dir);
	if (!actions.is_empty()) {
		lines.push_back("[input_actions]");
		lines.push_back("");
		lines.push_back("project_actions=\"" + actions.c_escape() + "\"");
		lines.push_back("");
	}
	return lines;
}
