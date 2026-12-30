/**************************************************************************/
/*  godot_noa_build_inspector_dialog.h                                    */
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

#include "editor/export/godot_noa_build_inspector.h"
#include "editor/plugins/editor_plugin.h"
#include "scene/gui/dialogs.h"

class Button;
class EditorFileDialog;
class LineEdit;
class OptionButton;
class RichTextLabel;
class Label;
class Tree;
class TreeItem;

// The Build Size Inspector window: every file of a build with its size, grouped by type or folder, sortable, with what
// it was made from, what uses it and what could make it smaller. Only reads; nothing here changes a file.
class GodotNoaBuildInspectorDialog : public AcceptDialog {
	GDCLASS(GodotNoaBuildInspectorDialog, AcceptDialog);

	enum Grouping {
		GROUP_FILES,
		GROUP_TYPE,
		GROUP_FOLDER,
	};

	enum Column {
		COLUMN_NAME,
		COLUMN_SIZE,
		COLUMN_SHARE,
		COLUMN_UNPACKED,
		COLUMN_TYPE,
		COLUMN_SOURCE,
		COLUMN_MAX,
	};

	LineEdit *path_edit = nullptr;
	OptionButton *grouping_button = nullptr;
	LineEdit *filter_edit = nullptr;
	Label *summary = nullptr;
	Tree *tree = nullptr;
	RichTextLabel *details = nullptr;
	Button *show_button = nullptr;
	Button *copy_button = nullptr;
	Button *json_button = nullptr;
	Button *reload_button = nullptr;
	EditorFileDialog *open_dialog = nullptr;
	EditorFileDialog *json_dialog = nullptr;

	GodotNoaBuildInspector::Build build;
	String build_path;
	Dictionary preset_options;
	bool has_build = false;
	int sort_column = COLUMN_SIZE;
	bool sort_ascending = false;

	int _selected_entry() const;
	void _open_file_selected(const String &p_path);
	void _save_json(const String &p_path);
	void _reload();
	void _refresh();
	void _show_overview();
	void _fill_tree();
	void _on_selected();
	void _on_column_title(int p_column, int p_mouse_button);
	void _show_in_filesystem();
	void _details_link(const Variant &p_meta);
	void _copy_report();
	void _update_buttons();
	void _add_file_item(TreeItem *p_parent, int p_index);
	bool _matches(const GodotNoaBuildInspector::Entry &p_entry, const String &p_filter) const;
	void _sort(Vector<int> &r_indexes) const;

protected:
	static void _bind_methods();

public:
	// Reads p_path (an export result: a pack, an archive, a program, or the .html of a web export) and shows it.
	Error open_build(const String &p_export_path, const Dictionary &p_preset_options = Dictionary());
	void popup_dialog();
	const GodotNoaBuildInspector::Build &get_build() const { return build; }
	String get_path() const { return build_path; }
	bool has_loaded_build() const { return has_build; }
	void show_empty_state(); // The hint text for when no build is open.

	GodotNoaBuildInspectorDialog();
};

// Menu entry (Project > Tools) and the command line: godot --headless --editor --path <project> --inspect-build=<file>
class GodotNoaBuildInspectorPlugin : public EditorPlugin {
	GDCLASS(GodotNoaBuildInspectorPlugin, EditorPlugin);

	static inline GodotNoaBuildInspectorPlugin *singleton = nullptr;

	GodotNoaBuildInspectorDialog *dialog = nullptr;
	int idle_polls = 0;
	String window_path;

	void _open();
	bool _open_last_export();
	void _cli_poll();
	void _cli_run();

public:
	static GodotNoaBuildInspectorPlugin *get_singleton() { return singleton; }
	GodotNoaBuildInspectorDialog *get_dialog() const { return dialog; }
	// Reads what an export wrote and shows it. The options of the preset (if any) make the hints know what is on.
	void inspect_export(const String &p_export_path, const Ref<EditorExportPreset> &p_preset = Ref<EditorExportPreset>());
	// Used by the command line and by tools that want the report without a window (MCP).
	static Error run_report(const String &p_export_path, const Dictionary &p_preset_options, const Vector<uint8_t> &p_key, GodotNoaBuildInspector::Build &r_build);

	virtual String get_plugin_name() const override { return "GodotNoaBuildInspector"; }
	GodotNoaBuildInspectorPlugin();
	~GodotNoaBuildInspectorPlugin();
};
