/**************************************************************************/
/*  project_checker_dialog.cpp                                            */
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

#include "project_checker_dialog.h"

#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "core/string/translation_server.h"
#include "editor/editor_interface.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/check_box.h"
#include "scene/gui/label.h"
#include "scene/gui/rich_text_label.h"
#include "scene/gui/split_container.h"
#include "scene/gui/tree.h"
#include "scene/main/scene_tree.h"
#include "scene/main/timer.h"
#include "servers/display/display_server.h"

void ProjectCheckerDialog::_progress(const String &p_step, int p_index, int p_count, void *p_userdata) {
	EditorProgress *progress = static_cast<EditorProgress *>(p_userdata);
	if (progress) {
		progress->step(p_step, p_index, true);
	}
}

int ProjectCheckerDialog::_selected_index() const {
	TreeItem *item = tree->get_selected();
	if (!item) {
		return -1;
	}
	return item->get_metadata(0);
}

void ProjectCheckerDialog::_run() {
	{
		EditorProgress progress("project_checker", TTR("Checking the project"), 10);
		ProjectChecker::Options options = ProjectChecker::options_from_project_settings();
		options.console_checks = console_checks->is_pressed();
		options.progress = _progress;
		options.progress_userdata = &progress;
		findings = ProjectChecker::run(options);
	}
	fixed.clear();
	applied.clear();
	_refresh_list();
}

void ProjectCheckerDialog::_refresh_list() {
	tree->clear();
	TreeItem *root = tree->create_item();
	int errors = 0;
	int warnings = 0;
	int infos = 0;
	for (int i = 0; i < findings.size(); i++) {
		const ProjectChecker::Finding &f = findings[i];
		if (fixed.has(i)) {
			continue;
		}
		switch (f.severity) {
			case ProjectChecker::SEVERITY_ERROR:
				errors++;
				break;
			case ProjectChecker::SEVERITY_WARNING:
				warnings++;
				break;
			default:
				infos++;
				break;
		}
		if ((f.severity == ProjectChecker::SEVERITY_ERROR && !show_errors->is_pressed()) ||
				(f.severity == ProjectChecker::SEVERITY_WARNING && !show_warnings->is_pressed()) ||
				(f.severity == ProjectChecker::SEVERITY_INFO && !show_infos->is_pressed())) {
			continue;
		}
		TreeItem *item = tree->create_item(root);
		item->set_metadata(0, i);
		switch (f.severity) {
			case ProjectChecker::SEVERITY_ERROR:
				item->set_icon(0, get_editor_theme_icon(SNAME("StatusError")));
				item->set_text(0, TTR("Error"));
				break;
			case ProjectChecker::SEVERITY_WARNING:
				item->set_icon(0, get_editor_theme_icon(SNAME("StatusWarning")));
				item->set_text(0, TTR("Warning"));
				break;
			default:
				item->set_icon(0, get_editor_theme_icon(SNAME("NodeInfo")));
				item->set_text(0, TTR("Info"));
				break;
		}
		item->set_text(1, f.title);
		item->set_tooltip_text(1, f.explanation);
		String where = f.path;
		if (f.line > 0) {
			where += ":" + itos(f.line);
		}
		item->set_text(2, where);
		item->set_tooltip_text(2, where);
	}
	show_errors->set_text(vformat(TTR("Errors (%d)"), errors));
	show_warnings->set_text(vformat(TTR("Warnings (%d)"), warnings));
	show_infos->set_text(vformat(TTR("Info (%d)"), infos));
	if (findings.is_empty()) {
		summary->set_text(TTR("Press \"Run Checks\" to look through the project. Nothing is changed unless you press a fix button."));
	} else if (errors + warnings + infos == 0) {
		summary->set_text(TTR("No problems found."));
	} else {
		int64_t saves = 0;
		for (int i = 0; i < findings.size(); i++) {
			if (!fixed.has(i) && findings[i].severity >= ProjectChecker::SEVERITY_WARNING) {
				saves += findings[i].saves_bytes;
			}
		}
		summary->set_text(saves > 0 ? vformat(TTR("Warnings and errors could save roughly %s."), String::humanize_size(saves)) : String());
	}
	details->clear();
	_refresh_buttons();
}

void ProjectCheckerDialog::_refresh_buttons() {
	const int index = _selected_index();
	const bool has = index >= 0 && index < findings.size();
	goto_button->set_disabled(!has || findings[index].path.is_empty());
	ignore_button->set_disabled(!has || findings[index].path.is_empty());
	const bool can_fix = has && findings[index].fix.is_valid();
	fix_button->set_disabled(!can_fix);
	fix_button->set_text(can_fix ? vformat(TTR("Fix: %s"), findings[index].fix.label) : TTR("Fix"));
	undo_button->set_disabled(applied.is_empty());
}

void ProjectCheckerDialog::_on_selected() {
	const int index = _selected_index();
	details->clear();
	if (index >= 0 && index < findings.size()) {
		const ProjectChecker::Finding &f = findings[index];
		details->push_bold();
		details->add_text(f.title);
		details->pop();
		details->add_newline();
		if (!f.path.is_empty()) {
			details->add_text(f.line > 0 ? vformat("%s:%d", f.path, f.line) : f.path);
			details->add_newline();
		}
		details->add_newline();
		details->add_text(f.explanation);
		if (f.saves_bytes > 0) {
			details->add_newline();
			details->add_newline();
			details->add_text(vformat(TTR("Rough size that could be saved: %s"), String::humanize_size(f.saves_bytes)));
		}
		details->add_newline();
		details->add_newline();
		details->push_color(Color(0.6, 0.6, 0.6));
		details->add_text(vformat(TTR("Check: %s. To switch it off for the whole project, add its name to godot_noa/project_checker/disabled_checks in the project settings."), f.check));
		details->pop();
	}
	_refresh_buttons();
}

void ProjectCheckerDialog::_goto_selected() {
	const int index = _selected_index();
	if (index < 0 || index >= findings.size() || findings[index].path.is_empty()) {
		return;
	}
	const ProjectChecker::Finding &f = findings[index];
	const String ext = f.path.get_extension().to_lower();
	if (ext == "gd") {
		Ref<Script> script = ResourceLoader::load(f.path);
		if (script.is_valid()) {
			EditorInterface::get_singleton()->edit_script(script, f.line > 0 ? f.line - 1 : -1, 0);
			return;
		}
	}
	if (ext == "tscn") {
		EditorInterface::get_singleton()->open_scene_from_path(f.path);
	}
	EditorInterface::get_singleton()->select_file(f.path);
}

void ProjectCheckerDialog::_fix_selected() {
	const int index = _selected_index();
	if (index < 0 || index >= findings.size() || !findings[index].fix.is_valid()) {
		return;
	}
	AppliedFix entry;
	entry.index = index;
	entry.fix = findings[index].fix;
	const Error err = ProjectChecker::apply_fix(entry.fix, "res://", entry.previous_import_text);
	if (err != OK) {
		EditorNode::get_singleton()->show_warning(vformat(TTR("The import settings of %s could not be changed."), entry.fix.source_path));
		return;
	}
	applied.push_back(entry);
	fixed.insert(index);
	EditorFileSystem::get_singleton()->reimport_files(Vector<String>({ entry.fix.source_path }));
	_refresh_list();
}

void ProjectCheckerDialog::_undo_last_fix() {
	if (applied.is_empty()) {
		return;
	}
	const AppliedFix entry = applied[applied.size() - 1];
	applied.remove_at(applied.size() - 1);
	ProjectChecker::restore_file(entry.fix.source_path + ".import", "res://", entry.previous_import_text);
	EditorFileSystem::get_singleton()->reimport_files(Vector<String>({ entry.fix.source_path }));
	fixed.erase(entry.index);
	_refresh_list();
}

void ProjectCheckerDialog::_ignore_selected() {
	const int index = _selected_index();
	if (index < 0 || index >= findings.size()) {
		return;
	}
	ProjectChecker::ignore_finding(findings[index]);
	fixed.insert(index); // Hidden like a fixed one until the next run.
	_refresh_list();
}

void ProjectCheckerDialog::_copy_report() {
	Vector<ProjectChecker::Finding> shown;
	for (int i = 0; i < findings.size(); i++) {
		if (!fixed.has(i)) {
			shown.push_back(findings[i]);
		}
	}
	DisplayServer::get_singleton()->clipboard_set(ProjectChecker::to_text(shown));
}

void ProjectCheckerDialog::popup_dialog() {
	popup_centered_clamped(Size2(1000, 640) * EDSCALE);
	if (findings.is_empty()) {
		_refresh_list();
	}
}

ProjectCheckerDialog::ProjectCheckerDialog() {
	set_title(TTR("Project Checker"));
	set_ok_button_text(TTR("Close"));
	set_exclusive(false);

	VBoxContainer *vb = memnew(VBoxContainer);
	add_child(vb);

	HBoxContainer *top = memnew(HBoxContainer);
	vb->add_child(top);
	Button *run = memnew(Button);
	run->set_text(TTR("Run Checks"));
	run->connect(SceneStringName(pressed), callable_mp(this, &ProjectCheckerDialog::_run));
	top->add_child(run);
	show_errors = memnew(CheckBox);
	show_errors->set_text(TTR("Errors"));
	show_errors->set_pressed(true);
	show_errors->connect(SceneStringName(pressed), callable_mp(this, &ProjectCheckerDialog::_refresh_list));
	top->add_child(show_errors);
	show_warnings = memnew(CheckBox);
	show_warnings->set_text(TTR("Warnings"));
	show_warnings->set_pressed(true);
	show_warnings->connect(SceneStringName(pressed), callable_mp(this, &ProjectCheckerDialog::_refresh_list));
	top->add_child(show_warnings);
	show_infos = memnew(CheckBox);
	show_infos->set_text(TTR("Info"));
	show_infos->set_pressed(true);
	show_infos->connect(SceneStringName(pressed), callable_mp(this, &ProjectCheckerDialog::_refresh_list));
	top->add_child(show_infos);
	console_checks = memnew(CheckBox);
	console_checks->set_text(TTR("Console readiness"));
	console_checks->set_tooltip_text(TTR("Also look for things that usually fail on game consoles: mouse and keyboard only input, no reaction to suspend, writing to res://, and more. A hint to look, not a certification."));
	console_checks->set_pressed(GLOBAL_GET(ProjectChecker::SETTING_CONSOLE));
	top->add_child(console_checks);
	summary = memnew(Label);
	summary->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	summary->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	top->add_child(summary);

	VSplitContainer *split = memnew(VSplitContainer);
	split->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	vb->add_child(split);

	tree = memnew(Tree);
	tree->set_columns(3);
	tree->set_hide_root(true);
	tree->set_column_titles_visible(true);
	tree->set_column_title(0, TTR("Severity"));
	tree->set_column_title(1, TTR("Problem"));
	tree->set_column_title(2, TTR("File"));
	tree->set_column_expand(0, false);
	tree->set_column_custom_minimum_width(0, 110 * EDSCALE);
	tree->set_column_expand_ratio(1, 3);
	tree->set_column_expand_ratio(2, 2);
	tree->set_column_clip_content(1, true);
	tree->set_column_clip_content(2, true);
	tree->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	tree->set_custom_minimum_size(Size2(0, 220) * EDSCALE);
	tree->connect("item_selected", callable_mp(this, &ProjectCheckerDialog::_on_selected));
	tree->connect("item_activated", callable_mp(this, &ProjectCheckerDialog::_goto_selected));
	split->add_child(tree);

	details = memnew(RichTextLabel);
	details->set_custom_minimum_size(Size2(0, 130) * EDSCALE);
	details->set_selection_enabled(true);
	split->add_child(details);

	HBoxContainer *buttons = memnew(HBoxContainer);
	vb->add_child(buttons);
	goto_button = memnew(Button);
	goto_button->set_text(TTR("Go To"));
	goto_button->connect(SceneStringName(pressed), callable_mp(this, &ProjectCheckerDialog::_goto_selected));
	buttons->add_child(goto_button);
	fix_button = memnew(Button);
	fix_button->set_text(TTR("Fix"));
	fix_button->connect(SceneStringName(pressed), callable_mp(this, &ProjectCheckerDialog::_fix_selected));
	buttons->add_child(fix_button);
	undo_button = memnew(Button);
	undo_button->set_text(TTR("Undo Last Fix"));
	undo_button->connect(SceneStringName(pressed), callable_mp(this, &ProjectCheckerDialog::_undo_last_fix));
	buttons->add_child(undo_button);
	ignore_button = memnew(Button);
	ignore_button->set_text(TTR("Ignore"));
	ignore_button->set_tooltip_text(TTR("Do not show this finding again. It is remembered in the project settings."));
	ignore_button->connect(SceneStringName(pressed), callable_mp(this, &ProjectCheckerDialog::_ignore_selected));
	buttons->add_child(ignore_button);
	Button *copy = memnew(Button);
	copy->set_text(TTR("Copy Report"));
	copy->connect(SceneStringName(pressed), callable_mp(this, &ProjectCheckerDialog::_copy_report));
	buttons->add_child(copy);
}

// -------------------------------------------------------------------------------------------------------------

static List<String> _cli_all_args() {
	List<String> args = OS::get_singleton()->get_cmdline_args();
	for (const String &arg : OS::get_singleton()->get_cmdline_user_args()) {
		args.push_back(arg);
	}
	return args;
}

// Accepts "--name=value" and "--name value".
static String _cli_value(const String &p_name) {
	const List<String> args = _cli_all_args();
	for (List<String>::ConstIterator it = args.begin(); it != args.end(); ++it) {
		if (it->begins_with(p_name + "=")) {
			return it->substr(p_name.length() + 1);
		}
		if (*it == p_name) {
			List<String>::ConstIterator next = it;
			++next;
			if (next != args.end() && !next->begins_with("-")) {
				return *next;
			}
			ERR_PRINT(vformat("Project Checker: %s needs a value, for example %s=<value>.", p_name, p_name));
			return String();
		}
	}
	return String();
}

static bool _cli_has(const String &p_name) {
	for (const String &arg : _cli_all_args()) {
		if (arg == p_name) {
			return true;
		}
	}
	return false;
}

void ProjectCheckerPlugin::_cli_poll() {
	EditorFileSystem *efs = EditorFileSystem::get_singleton();
	const bool busy = !efs || efs->is_scanning() || efs->is_importing() || !efs->get_filesystem();
	idle_polls = busy ? 0 : idle_polls + 1;
	if (idle_polls >= 2) {
		_cli_run();
		return;
	}
	SceneTree::get_singleton()->create_timer(0.5)->connect("timeout", callable_mp(this, &ProjectCheckerPlugin::_cli_poll));
}

void ProjectCheckerPlugin::_cli_run() {
	ProjectChecker::Options options = ProjectChecker::options_from_project_settings();
	if (_cli_has("--check-project-console")) {
		options.console_checks = true;
	}
	const Vector<ProjectChecker::Finding> findings = ProjectChecker::run(options);
	print_line(ProjectChecker::to_text(findings));

	const int errors = ProjectChecker::count_at_least(findings, ProjectChecker::SEVERITY_ERROR);
	const int warnings = ProjectChecker::count_at_least(findings, ProjectChecker::SEVERITY_WARNING) - errors;
	const int infos = findings.size() - errors - warnings;
	print_line(vformat("Project Checker: %d errors, %d warnings, %d notes.", errors, warnings, infos));

	const String report = _cli_value("--check-project-report");
	if (!report.is_empty()) {
		Ref<FileAccess> f = FileAccess::open(report, FileAccess::WRITE);
		if (f.is_valid()) {
			f->store_string(ProjectChecker::to_json(findings));
		} else {
			ERR_PRINT(vformat("Project Checker: could not write the report to %s.", report));
		}
	}

	// Exit code: 1 if there is a finding at or above the level in --check-project-fail-on (error by default).
	const String fail_on = _cli_value("--check-project-fail-on");
	int code = 0;
	if (fail_on == "none") {
		code = 0;
	} else if (fail_on == "info") {
		code = findings.is_empty() ? 0 : 1;
	} else if (fail_on == "warning") {
		code = errors + warnings > 0 ? 1 : 0;
	} else {
		code = errors > 0 ? 1 : 0;
	}
	SceneTree::get_singleton()->quit(code);
}

void ProjectCheckerPlugin::_open() {
	dialog->popup_dialog();
}

ProjectCheckerPlugin::ProjectCheckerPlugin() {
	dialog = memnew(ProjectCheckerDialog);
	EditorNode::get_singleton()->get_gui_base()->add_child(dialog);
	add_tool_menu_item(TTRC("Project Checker..."), callable_mp(this, &ProjectCheckerPlugin::_open));

	if (_cli_has("--check-project")) {
		SceneTree::get_singleton()->create_timer(1.0)->connect("timeout", callable_mp(this, &ProjectCheckerPlugin::_cli_poll));
	}
}

ProjectCheckerPlugin::~ProjectCheckerPlugin() {
	remove_tool_menu_item(TTRC("Project Checker..."));
}

#endif // TOOLS_ENABLED
