/**************************************************************************/
/*  graph_script_view.h                                                   */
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

#include "../graph_script_model.h"

#include "scene/gui/box_container.h"

class Button;
class GraphEdit;
class ItemList;
class Label;
class OptionButton;

// Shows one GDScript file as graphs, one graph per function. Read-only: the script file
// is never written. Code that has no matching node is shown as a code block.
class GraphScriptView : public VBoxContainer {
	GDCLASS(GraphScriptView, VBoxContainer);

	String script_path;
	GraphScriptResult result;
	Vector<String> source_lines;
	int selected_line = -1;
	int selected_column = -1;

	Label *path_label = nullptr;
	OptionButton *function_picker = nullptr;
	Button *reload_button = nullptr;
	Button *code_button = nullptr;
	ItemList *member_list = nullptr;
	GraphEdit *graph = nullptr;
	Label *status_label = nullptr;

	static Color _port_color(const String &p_type, bool p_exec);

	void _reload();
	void _fill_functions();
	void _function_selected(int p_index);
	void _build_graph(int p_function);
	void _clear_graph();
	void _node_selected(Node *p_node);
	void _member_activated(int p_index);
	void _show_in_code();
	void _goto_line(int p_line, int p_column);

protected:
	void _notification(int p_what);

public:
	void show_script(const String &p_path);
	String get_script_path() const { return script_path; }

	GraphScriptView();
};
