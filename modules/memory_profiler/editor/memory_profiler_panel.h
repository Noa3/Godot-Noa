/**************************************************************************/
/*  memory_profiler_panel.h                                               */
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

#include "../memory_snapshot.h"

#include "editor/debugger/editor_debugger_plugin.h"
#include "scene/gui/box_container.h"

class Button;
class CheckBox;
class Label;
class LineEdit;
class OptionButton;
class RichTextLabel;
class TabContainer;
class Tree;

// The "Memory" tab of the debugger. Takes snapshots of the game's memory and compares them.
class MemoryProfilerPanel : public VBoxContainer {
	GDCLASS(MemoryProfilerPanel, VBoxContainer);

	enum TypeColumn {
		TYPE_COLUMN_NAME,
		TYPE_COLUMN_COUNT,
		TYPE_COLUMN_CPU,
		TYPE_COLUMN_GPU,
		TYPE_COLUMN_TOTAL,
		TYPE_COLUMN_DELTA,
		TYPE_COLUMN_MAX,
	};

	enum ResourceColumn {
		RESOURCE_COLUMN_NAME,
		RESOURCE_COLUMN_TYPE,
		RESOURCE_COLUMN_COUNT,
		RESOURCE_COLUMN_CPU,
		RESOURCE_COLUMN_GPU,
		RESOURCE_COLUMN_TOTAL,
		RESOURCE_COLUMN_DELTA,
		RESOURCE_COLUMN_CHANGE,
		RESOURCE_COLUMN_MAX,
	};

	static const int MAX_ROWS_SHOWN = 4000;

	Ref<EditorDebuggerSession> session;
	Vector<MemorySnapshot> snapshots;
	Vector<String> snapshot_names;
	bool enabled = false;
	bool waiting = false;
	int next_snapshot_number = 1;

	Button *take_button = nullptr;
	Button *clear_button = nullptr;
	OptionButton *show_option = nullptr;
	OptionButton *compare_option = nullptr;
	Label *status_label = nullptr;
	TabContainer *tabs = nullptr;
	RichTextLabel *summary = nullptr;
	Tree *type_tree = nullptr;
	Tree *resource_tree = nullptr;
	LineEdit *filter_edit = nullptr;
	CheckBox *changes_only = nullptr;

	void _take_pressed();
	void _clear_pressed();
	void _selection_changed(int p_index);
	void _filter_changed();
	void _refresh();
	void _update_buttons();
	void _fill_summary(const MemorySnapshot &p_snapshot, const MemorySnapshot *p_baseline);
	void _fill_types(const Vector<MemorySnapshot::Difference> &p_entries, bool p_comparing);
	void _fill_resources(const Vector<MemorySnapshot::Difference> &p_entries, bool p_comparing);
	Vector<MemorySnapshot::Difference> _make_entries(const MemorySnapshot &p_snapshot, const MemorySnapshot *p_baseline) const;
	String _format_bytes(int64_t p_bytes) const;
	String _format_delta(int64_t p_bytes) const;
	String _change_text(MemorySnapshot::Change p_change) const;

public:
	void set_session(const Ref<EditorDebuggerSession> &p_session) { session = p_session; }
	void set_enabled(bool p_enabled);
	bool handle_debug_message(const String &p_message, const Array &p_data);

	MemoryProfilerPanel();
};
