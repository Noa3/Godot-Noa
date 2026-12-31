/**************************************************************************/
/*  editor_crash_report_hint.cpp                                        */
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

#include "editor_crash_report_hint.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/object/callable_mp.h"
#include "core/os/crash_report.h"
#include "core/os/os.h"
#include "core/string/translation_server.h"
#include "editor/file_system/editor_paths.h"
#include "editor/gui/editor_toaster.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/label.h"
#include "scene/scene_string_names.h"

String EditorCrashReportHint::get_editor_report_dir() {
	return EditorPaths::get_singleton()->get_data_dir().path_join("crash_reports");
}

Vector<String> EditorCrashReportHint::get_report_dirs() {
	Vector<String> dirs;
	dirs.push_back(get_editor_report_dir());
	const String project_dir = OS::get_singleton()->get_user_data_dir().path_join("crash_reports");
	if (!dirs.has(project_dir)) {
		dirs.push_back(project_dir);
	}
	return dirs;
}

void EditorCrashReportHint::open_folder() {
	const String dir = get_editor_report_dir();
	DirAccess::make_dir_recursive_absolute(dir);
	OS::get_singleton()->shell_show_in_file_manager(dir, true);
}

void EditorCrashReportHint::show_file(const String &p_path) {
	OS::get_singleton()->shell_show_in_file_manager(p_path, false);
}

void EditorCrashReportHint::show_if_new() {
	// The time of the newest report that was already shown is kept next to the editor's reports.
	const String marker_path = get_editor_report_dir().path_join("last_shown.txt");
	uint64_t last_shown = 0;
	if (FileAccess::exists(marker_path)) {
		last_shown = FileAccess::get_file_as_string(marker_path).strip_edges().to_int();
	}

	uint64_t newest_time = 0;
	String newest_path;
	for (const String &dir : get_report_dirs()) {
		const Vector<String> reports = CrashReport::list_reports(dir);
		if (reports.is_empty()) {
			continue;
		}
		const String path = dir.path_join(reports[0]);
		const uint64_t time = FileAccess::get_modified_time(path);
		if (time > newest_time) {
			newest_time = time;
			newest_path = path;
		}
	}
	if (newest_time == 0 || newest_time <= last_shown) {
		return;
	}

	DirAccess::make_dir_recursive_absolute(get_editor_report_dir());
	Ref<FileAccess> marker = FileAccess::open(marker_path, FileAccess::WRITE);
	if (marker.is_valid()) {
		marker->store_string(String::num_uint64(newest_time));
	}

	HBoxContainer *box = memnew(HBoxContainer);
	Label *label = memnew(Label);
	label->set_text(vformat(TTR("The editor or a game closed unexpectedly. A crash report was saved on this computer (nothing was sent): %s"), newest_path.get_file()));
	label->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	label->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	label->set_custom_minimum_size(Size2(360, 0));
	box->add_child(label);
	Button *show = memnew(Button);
	show->set_text(TTR("Show Report"));
	show->connect(SceneStringName(pressed), callable_mp_static(&EditorCrashReportHint::show_file).bind(newest_path));
	box->add_child(show);
	EditorToaster::get_singleton()->popup(box, EditorToaster::SEVERITY_WARNING, 60.0, newest_path);
}
