/**************************************************************************/
/*  graph_script_view.cpp                                                 */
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

#include "graph_script_view.h"

#include "../graph_script_reader.h"

#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "editor/editor_interface.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/gui/editor_toaster.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/button.h"
#include "scene/gui/graph_edit.h"
#include "scene/gui/graph_node.h"
#include "scene/gui/item_list.h"
#include "scene/gui/label.h"
#include "scene/gui/option_button.h"
#include "scene/gui/split_container.h"

namespace {
constexpr int PORT_TYPE_EXEC = 0;
constexpr int PORT_TYPE_DATA = 1;
} // namespace

Color GraphScriptView::_port_color(const String &p_type, bool p_exec) {
	if (p_exec) {
		return Color(1.0, 1.0, 1.0);
	}
	if (p_type == "bool") {
		return Color(0.95, 0.45, 0.45);
	}
	if (p_type == "int") {
		return Color(0.45, 0.8, 0.95);
	}
	if (p_type == "float") {
		return Color(0.55, 0.9, 0.55);
	}
	if (p_type == "String" || p_type == "StringName") {
		return Color(0.95, 0.8, 0.4);
	}
	if (p_type.begins_with("Vector") || p_type == "Color" || p_type == "Transform2D" || p_type == "Transform3D") {
		return Color(0.8, 0.6, 0.95);
	}
	if (p_type.is_empty()) {
		return Color(0.75, 0.75, 0.75);
	}
	return Color(0.55, 0.7, 0.95);
}

void GraphScriptView::_clear_graph() {
	graph->clear_connections();
	for (int i = graph->get_child_count() - 1; i >= 0; i--) {
		GraphElement *element = Object::cast_to<GraphElement>(graph->get_child(i));
		if (element) {
			graph->remove_child(element);
			memdelete(element);
		}
	}
	selected_line = -1;
	selected_column = -1;
	code_button->set_disabled(true);
}

void GraphScriptView::_build_graph(int p_function) {
	_clear_graph();
	if (p_function < 0 || p_function >= result.functions.size()) {
		return;
	}
	const GraphScriptFunction &func = result.functions[p_function];
	const Vector2 margin = Vector2(40, 40) * EDSCALE;

	Ref<Font> code_font = get_theme_font(SNAME("source"), EditorStringName(EditorFonts));
	const int code_font_size = get_theme_font_size(SNAME("source_size"), EditorStringName(EditorFonts));

	for (const GraphScriptNode &node : func.nodes) {
		GraphNode *gn = memnew(GraphNode);
		gn->set_name("n" + itos(node.id));
		gn->set_title(node.title);
		gn->set_tooltip_text(node.category + (node.detail.is_empty() || node.is_code_block ? String() : "\n" + node.detail));
		gn->set_meta("gs_line", node.range.start_line);
		gn->set_meta("gs_column", node.range.start_column);
		gn->set_position_offset(node.position * EDSCALE + margin);
		graph->add_child(gn);

		const int rows = MAX(node.inputs.size(), node.outputs.size());
		for (int r = 0; r < rows; r++) {
			HBoxContainer *row = memnew(HBoxContainer);
			Label *left = memnew(Label);
			left->set_h_size_flags(Control::SIZE_EXPAND_FILL);
			Label *right = memnew(Label);
			right->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
			row->add_child(left);
			row->add_child(right);
			gn->add_child(row);

			const bool has_in = r < node.inputs.size();
			const bool has_out = r < node.outputs.size();
			bool in_exec = false;
			bool out_exec = false;
			String in_type;
			String out_type;
			if (has_in) {
				in_exec = node.inputs[r].exec;
				in_type = node.inputs[r].type;
				left->set_text(node.inputs[r].exec ? String() : node.inputs[r].name);
			}
			if (has_out) {
				out_exec = node.outputs[r].exec;
				out_type = node.outputs[r].type;
				right->set_text(node.outputs[r].name + (out_type.is_empty() || out_exec ? String() : " (" + out_type + ")"));
			}
			gn->set_slot(r, has_in, in_exec ? PORT_TYPE_EXEC : PORT_TYPE_DATA, _port_color(in_type, in_exec), has_out, out_exec ? PORT_TYPE_EXEC : PORT_TYPE_DATA, _port_color(out_type, out_exec));
		}

		if (node.is_code_block) {
			Label *code = memnew(Label);
			code->set_text(node.detail);
			if (code_font.is_valid()) {
				code->add_theme_font_override(SceneStringName(font), code_font);
				code->add_theme_font_size_override(SceneStringName(font_size), code_font_size);
			}
			code->add_theme_color_override(SceneStringName(font_color), Color(0.9, 0.78, 0.45));
			gn->add_child(code);
		}
	}

	for (const GraphScriptEdge &e : func.edges) {
		graph->connect_node("n" + itos(e.from_node), e.from_port, "n" + itos(e.to_node), e.to_port);
	}
}

void GraphScriptView::_fill_functions() {
	function_picker->clear();
	for (const GraphScriptFunction &func : result.functions) {
		function_picker->add_item(func.name);
		function_picker->set_item_tooltip(-1, func.signature);
	}

	member_list->clear();
	for (const GraphScriptMember &m : result.members) {
		member_list->add_item(m.kind + " " + m.name);
		member_list->set_item_tooltip(-1, m.text);
	}
}

void GraphScriptView::_function_selected(int p_index) {
	_build_graph(p_index);
}

void GraphScriptView::_node_selected(Node *p_node) {
	if (!p_node || !p_node->has_meta("gs_line")) {
		return;
	}
	selected_line = p_node->get_meta("gs_line");
	selected_column = p_node->get_meta("gs_column");
	code_button->set_disabled(selected_line < 1);
	if (selected_line >= 1 && selected_line <= source_lines.size()) {
		status_label->set_text(vformat(TTR("Line %d: %s"), selected_line, source_lines[selected_line - 1].strip_edges()));
	}
}

void GraphScriptView::_member_activated(int p_index) {
	if (p_index >= 0 && p_index < result.members.size()) {
		_goto_line(result.members[p_index].range.start_line, result.members[p_index].range.start_column);
	}
}

void GraphScriptView::_show_in_code() {
	_goto_line(selected_line, selected_column);
}

void GraphScriptView::_goto_line(int p_line, int p_column) {
	if (script_path.is_empty() || p_line < 1) {
		return;
	}
	Ref<Script> script = ResourceLoader::load(script_path);
	if (script.is_valid()) {
		// edit_script() takes 1-based lines and columns, like the parser ranges.
		EditorInterface::get_singleton()->edit_script(script, p_line, MAX(p_column, 1));
	}
}

void GraphScriptView::_reload() {
	if (script_path.is_empty()) {
		return;
	}
	Error err = OK;
	const String source = FileAccess::get_file_as_string(script_path, &err);
	if (err != OK) {
		EditorToaster::get_singleton()->popup_str(vformat(TTR("Could not read %s."), script_path), EditorToaster::SEVERITY_ERROR);
		return;
	}

	const String previous_function = function_picker->get_selected() >= 0 ? function_picker->get_item_text(function_picker->get_selected()) : String();

	source_lines = source.replace("\r\n", "\n").split("\n", true);
	GraphScriptReader::read(source, script_path, result);
	path_label->set_text(script_path);
	_fill_functions();

	int select = 0;
	for (int i = 0; i < result.functions.size(); i++) {
		if (result.functions[i].name == previous_function || (previous_function.is_empty() && result.functions[i].name == "_ready")) {
			select = i;
			break;
		}
	}
	if (!result.functions.is_empty()) {
		function_picker->select(select);
	}
	_build_graph(result.functions.is_empty() ? -1 : select);

	if (!result.errors.is_empty()) {
		status_label->set_text(vformat(TTR("The script has errors, so the graph may be incomplete. First error at %s"), result.errors[0]));
	} else if (result.functions.is_empty()) {
		status_label->set_text(TTR("This script has no functions."));
	} else {
		status_label->set_text(vformat(TTR("%d functions. Read-only view: editing the graph comes in a later stage. Select a node to see its line."), result.functions.size()));
	}
}

void GraphScriptView::show_script(const String &p_path) {
	script_path = p_path;
	_reload();
}

void GraphScriptView::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_THEME_CHANGED: {
			if (code_button) {
				code_button->set_button_icon(get_editor_theme_icon(SNAME("Script")));
				reload_button->set_button_icon(get_editor_theme_icon(SNAME("Reload")));
			}
		} break;
	}
}

GraphScriptView::GraphScriptView() {
	set_name("VisualScriptView");
	set_custom_minimum_size(Size2(0, 260) * EDSCALE);

	HBoxContainer *toolbar = memnew(HBoxContainer);
	add_child(toolbar);

	path_label = memnew(Label);
	path_label->set_text(TTR("No script open"));
	toolbar->add_child(path_label);

	function_picker = memnew(OptionButton);
	function_picker->set_custom_minimum_size(Size2(180, 0) * EDSCALE);
	function_picker->set_tooltip_text(TTR("Function to show as a graph"));
	function_picker->connect(SceneStringName(item_selected), callable_mp(this, &GraphScriptView::_function_selected));
	toolbar->add_child(function_picker);

	reload_button = memnew(Button);
	reload_button->set_text(TTR("Reload"));
	reload_button->set_tooltip_text(TTR("Read the script file again"));
	reload_button->connect(SceneStringName(pressed), callable_mp(this, &GraphScriptView::_reload));
	toolbar->add_child(reload_button);

	code_button = memnew(Button);
	code_button->set_text(TTR("Show in Code"));
	code_button->set_tooltip_text(TTR("Open the script editor at the selected node's line"));
	code_button->set_disabled(true);
	code_button->connect(SceneStringName(pressed), callable_mp(this, &GraphScriptView::_show_in_code));
	toolbar->add_child(code_button);

	HSplitContainer *split = memnew(HSplitContainer);
	split->set_v_size_flags(SIZE_EXPAND_FILL);
	add_child(split);

	member_list = memnew(ItemList);
	member_list->set_custom_minimum_size(Size2(160, 0) * EDSCALE);
	member_list->set_tooltip_text(TTR("Variables, signals, constants, enums and inner classes. Double-click to jump to the declaration."));
	member_list->connect("item_activated", callable_mp(this, &GraphScriptView::_member_activated));
	split->add_child(member_list);

	graph = memnew(GraphEdit);
	graph->set_h_size_flags(SIZE_EXPAND_FILL);
	graph->set_right_disconnects(false);
	graph->connect("node_selected", callable_mp(this, &GraphScriptView::_node_selected));
	split->add_child(graph);

	status_label = memnew(Label);
	status_label->set_text_overrun_behavior(TextServer::OVERRUN_TRIM_ELLIPSIS);
	add_child(status_label);
}
