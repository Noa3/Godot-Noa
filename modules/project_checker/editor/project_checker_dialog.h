/**************************************************************************/
/*  project_checker_dialog.h                                              */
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

#pragma once

#ifdef TOOLS_ENABLED

#include "project_checker.h"

#include "editor/plugins/editor_plugin.h"
#include "scene/gui/dialogs.h"

class Button;
class CheckBox;
class Label;
class RichTextLabel;
class Tree;

// The checker window: the list of findings, an explanation of the selected one, and the buttons to jump to it,
// fix it, ignore it, and undo the last fix.
class ProjectCheckerDialog : public AcceptDialog {
	GDCLASS(ProjectCheckerDialog, AcceptDialog);

	struct AppliedFix {
		int index = -1;
		ProjectChecker::Fix fix;
		String previous_import_text;
	};

	Tree *tree = nullptr;
	RichTextLabel *details = nullptr;
	Label *summary = nullptr;
	CheckBox *show_errors = nullptr;
	CheckBox *show_warnings = nullptr;
	CheckBox *show_infos = nullptr;
	CheckBox *console_checks = nullptr;
	Button *goto_button = nullptr;
	Button *fix_button = nullptr;
	Button *ignore_button = nullptr;
	Button *undo_button = nullptr;

	Vector<ProjectChecker::Finding> findings;
	HashSet<int> fixed;
	Vector<AppliedFix> applied;

	static void _progress(const String &p_step, int p_index, int p_count, void *p_userdata);
	int _selected_index() const;
	void _run();
	void _refresh_list();
	void _refresh_buttons();
	void _on_selected();
	void _goto_selected();
	void _fix_selected();
	void _ignore_selected();
	void _undo_last_fix();
	void _copy_report();

public:
	void popup_dialog();
	ProjectCheckerDialog();
};

class ProjectCheckerPlugin : public EditorPlugin {
	GDCLASS(ProjectCheckerPlugin, EditorPlugin);

	ProjectCheckerDialog *dialog = nullptr;
	int idle_polls = 0;

	void _open();
	// Command line: godot --headless --editor --path <project> --check-project [--check-project-console]
	void _cli_poll();
	void _cli_run();

public:
	virtual String get_plugin_name() const override { return "GodotNoaProjectChecker"; }
	ProjectCheckerPlugin();
	~ProjectCheckerPlugin();
};

#endif // TOOLS_ENABLED
