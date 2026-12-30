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

#include "../graph_script_class_members.h"
#include "../graph_script_layout.h"
#include "../graph_script_nodes.h"
#include "../graph_script_reader.h"
#include "graph_script_add_dialog.h"
#include "graph_script_graph_edit.h"

#ifdef MODULE_VISUAL_SHADER_ENABLED
#include "modules/visual_shader/editor/graph_search_popup.h"
#endif

#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "editor/debugger/editor_debugger_node.h"
#include "editor/editor_interface.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/gui/editor_toaster.h"
#include "editor/script/script_editor_base.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/button.h"
#include "scene/gui/check_box.h"
#include "scene/gui/code_edit.h"
#include "scene/gui/dialogs.h"
#include "scene/gui/flow_container.h"
#include "scene/gui/graph_edit.h"
#include "scene/gui/graph_node.h"
#include "scene/gui/grid_container.h"
#include "scene/gui/item_list.h"
#include "scene/gui/label.h"
#include "scene/gui/line_edit.h"
#include "scene/gui/menu_button.h"
#include "scene/gui/option_button.h"
#include "scene/gui/popup_menu.h"
#include "scene/gui/separator.h"
#include "scene/gui/split_container.h"
#include "scene/gui/text_edit.h"
#include "scene/main/scene_tree.h"
#include "scene/main/timer.h"
#include "scene/resources/style_box_flat.h"
#include "servers/display/display_server.h"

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
	if (p_type == "Array" || p_type == "Dictionary" || p_type.begins_with("Packed")) {
		return Color(0.95, 0.65, 0.4);
	}
	if (p_type.is_empty()) {
		return Color(0.72, 0.74, 0.78);
	}
	return Color(0.55, 0.7, 0.95);
}

// The colour of a node's header says what kind of node it is: an event (the function
// itself), program flow, a variable, a call, a plain value, or code without a node.
Color GraphScriptView::_header_color(const GraphScriptNode &p_node) {
	if (p_node.is_code_block) {
		return Color(0.52, 0.42, 0.18);
	}
	if (p_node.kind == GraphScriptNode::KIND_ENTRY) {
		return Color(0.80, 0.60, 0.16);
	}
	const String &c = p_node.category;
	if (c == "Flow") {
		return Color(0.55, 0.32, 0.72);
	}
	if (c == "Call") {
		return Color(0.20, 0.58, 0.40);
	}
	if (c == "Variable" || (c == "Property" && p_node.kind == GraphScriptNode::KIND_STATEMENT)) {
		return Color(0.22, 0.50, 0.80);
	}
	return Color(0.34, 0.37, 0.43);
}

Vector2 GraphScriptView::_graph_margin() {
	return Vector2(40, 64) * EDSCALE;
}

// Debugging. While the game is stopped in this script (breakpoint or step) the node of the
// statement it stands at is lit up; nodes whose line has a breakpoint carry a red dot.

CodeEdit *GraphScriptView::_get_code_edit() const {
	return Object::cast_to<CodeEdit>(_find_text_edit());
}

void GraphScriptView::_decorate_node(GraphNode *p_node) {
	if (!p_node || !p_node->has_meta("gs_header")) {
		return;
	}
	const Color header = p_node->get_meta("gs_header");
	const bool running = int(p_node->get_meta("gs_id")) == running_node;
	bool breakpoint = false;
	CodeEdit *code = _get_code_edit();
	const int line = p_node->get_meta("gs_line");
	// Only statements carry the dot; the values on the same line would repeat it.
	if (code && bool(p_node->get_meta("gs_statement", false)) && line >= 1 && line <= code->get_line_count()) {
		breakpoint = code->is_line_breakpointed(line - 1);
	}
	Ref<StyleBoxFlat> base = graph->get_theme_stylebox(SNAME("titlebar"), SNAME("GraphNode"));
	if (base.is_valid()) {
		Ref<StyleBoxFlat> sb = base->duplicate();
		sb->set_bg_color(running ? header.lightened(0.35) : header);
		if (running) {
			sb->set_border_color(Color(1.0, 0.9, 0.3));
			sb->set_border_width_all(Math::round(3 * EDSCALE));
		}
		p_node->add_theme_style_override(SNAME("titlebar"), sb);
	}
	String title = p_node->get_meta("gs_title", String());
	if (running) {
		title = String::utf8("\u25B6 ") + title;
	}
	if (breakpoint) {
		title = String::utf8("\u25CF ") + title;
	}
	p_node->set_title(title);
}

void GraphScriptView::_update_running(bool p_reveal) {
	if (running_node >= 0) {
		const int old_id = running_node;
		running_node = -1;
		_decorate_node(Object::cast_to<GraphNode>(graph->get_node_or_null(NodePath("n" + itos(old_id)))));
	}
	if (running_line < 1) {
		return;
	}
	const int function_index = GraphScriptEdit::find_function_at_line(result, running_line);
	if (function_index < 0) {
		return;
	}
	if (function_picker->get_selected() != function_index) {
		if (!p_reveal) {
			return;
		}
		function_picker->select(function_index);
		_build_graph(function_index); // Keeps zoom and scroll; lights the node as well.
	}
	const GraphScriptFunction &func = result.functions[function_index];
	// The innermost statement that holds the line.
	const int best = GraphScriptEdit::find_statement_at_line(func, running_line);
	if (best < 0) {
		return;
	}
	running_node = func.nodes[best].id;
	GraphNode *gn = Object::cast_to<GraphNode>(graph->get_node_or_null(NodePath("n" + itos(running_node))));
	if (!gn) {
		return;
	}
	_decorate_node(gn);
	if (p_reveal) {
		const Vector2 center = (gn->get_position_offset() + gn->get_size() / 2) * graph->get_zoom();
		graph->set_scroll_offset(center - graph->get_size() / 2);
		if (running_line <= source_lines.size()) {
			_set_status(vformat(TTR("The game is stopped at line %d: %s"), running_line, source_lines[running_line - 1].strip_edges()), false);
		}
	}
}

void GraphScriptView::_set_execution(Ref<RefCounted> p_script, int p_line) {
	Ref<Script> script = p_script;
	if (script.is_null() || script->get_path() != script_path) {
		return;
	}
	running_line = p_line + 1; // The debugger counts lines from 0.
	_update_running(true);
}

void GraphScriptView::_clear_execution(Ref<RefCounted> p_script) {
	Ref<Script> script = p_script;
	if (script.is_null() || script->get_path() != script_path) {
		return;
	}
	const bool was_stopped = running_line > 0;
	running_line = -1;
	_update_running(false);
	if (was_stopped) {
		_set_status(TTR("The game is no longer stopped in this script."), false);
	}
}

void GraphScriptView::_toggle_breakpoint() {
	const GraphScriptNode *node = _get_selected_node();
	if (!node || !node->range.is_valid()) {
		return;
	}
	CodeEdit *code = Object::cast_to<CodeEdit>(_ensure_text_edit());
	if (!code || node->range.start_line > code->get_line_count()) {
		return;
	}
	// The script editor sends it on to the debugger (breakpoint_toggled).
	const int line = node->range.start_line - 1;
	code->set_line_as_breakpoint(line, !code->is_line_breakpointed(line));
}

void GraphScriptView::_breakpoint_toggled(int p_line) {
	// Set from the graph or from the script editor: the dots follow.
	for (int i = 0; i < graph->get_child_count(); i++) {
		GraphNode *gn = Object::cast_to<GraphNode>(graph->get_child(i));
		if (gn && gn->has_meta("gs_line") && int(gn->get_meta("gs_line")) == p_line + 1) {
			_decorate_node(gn);
		}
	}
	_update_buttons();
}

void GraphScriptView::_clear_graph() {
	graph->clear_connections();
	for (int i = graph->get_child_count() - 1; i >= 0; i--) {
		GraphElement *element = Object::cast_to<GraphElement>(graph->get_child(i));
		if (element) {
			graph->remove_child(element);
			// Not deleted right away: an edit made in a text field of the node rebuilds the graph
			// while that field is still handling its own signal.
			element->queue_free();
		}
	}
	selected_line = -1;
	selected_column = -1;
	selected_node = -1;
	running_node = -1;
	_update_buttons();
}

void GraphScriptView::_build_graph(int p_function) {
	// Keep the view where it is when the graph is only refreshed after an edit.
	const Vector2 previous_scroll = graph->get_scroll_offset();
	const float previous_zoom = graph->get_zoom();
	_clear_graph();
	if (p_function < 0 || p_function >= result.functions.size()) {
		return;
	}
	const GraphScriptFunction &func = result.functions[p_function];
	const Vector2 margin = _graph_margin();
	const String function_key = GraphScriptLayout::function_key(func, fold_check->is_pressed());

	Ref<Font> code_font = get_theme_font(SNAME("source"), EditorStringName(EditorFonts));
	const int code_font_size = get_theme_font_size(SNAME("source_size"), EditorStringName(EditorFonts));
	Ref<Font> bold_font = get_theme_font(SNAME("bold"), EditorStringName(EditorFonts));
	const int title_font_size = get_theme_font_size(SNAME("main_size"), EditorStringName(EditorFonts)) + 2 * EDSCALE;
	Ref<StyleBoxFlat> title_selected_base = graph->get_theme_stylebox(SNAME("titlebar_selected"), SNAME("GraphNode"));

	for (const GraphScriptNode &node : func.nodes) {
		GraphNode *gn = memnew(GraphNode);
		gn->set_name("n" + itos(node.id));
		gn->set_title(node.title);
		gn->set_tooltip_text(node.category + (node.detail.is_empty() || node.is_code_block ? String() : "\n" + node.detail));
		gn->set_meta("gs_id", node.id);
		gn->set_meta("gs_line", node.range.start_line);
		gn->set_meta("gs_column", node.range.start_column);
		Vector2 position = node.position;
		GraphScriptLayout::get_position(layout_data, function_key, GraphScriptLayout::node_key(func, node), position);
		gn->set_position_offset(position * EDSCALE + margin);
		graph->add_child(gn);

		if (gn->get_titlebar_hbox() && gn->get_titlebar_hbox()->get_child_count() > 0) {
			Label *title_label = Object::cast_to<Label>(gn->get_titlebar_hbox()->get_child(0));
			if (title_label && bold_font.is_valid()) {
				title_label->add_theme_font_override(SceneStringName(font), bold_font);
				title_label->add_theme_font_size_override(SceneStringName(font_size), title_font_size);
			}
		}

		const Color header = _header_color(node);
		gn->set_meta("gs_header", header);
		gn->set_meta("gs_title", node.title);
		gn->set_meta("gs_statement", node.kind != GraphScriptNode::KIND_VALUE);
		_decorate_node(gn);
		if (title_selected_base.is_valid()) {
			Ref<StyleBoxFlat> sb = title_selected_base->duplicate();
			sb->set_bg_color(header.lightened(0.25));
			gn->add_theme_style_override(SNAME("titlebar_selected"), sb);
		}

		const int rows = MAX(node.inputs.size(), node.outputs.size());
		for (int r = 0; r < rows; r++) {
			HBoxContainer *row = memnew(HBoxContainer);
			Control *left = nullptr;
			const bool has_in = r < node.inputs.size();
			const bool has_out = r < node.outputs.size();
			if (has_in && !node.inputs[r].inline_text.is_empty()) {
				// A simple value folded into this node: shown as text that can be edited.
				HBoxContainer *box = memnew(HBoxContainer);
				Label *name = memnew(Label);
				name->set_text(node.inputs[r].name);
				box->add_child(name);
				LineEdit *field = memnew(LineEdit);
				field->set_text(node.inputs[r].inline_text);
				field->set_h_size_flags(Control::SIZE_EXPAND_FILL);
				field->set_custom_minimum_size(Size2(90, 0) * EDSCALE);
				field->set_expand_to_text_length_enabled(true);
				field->set_tooltip_text(TTR("A simple value, folded into this node. Edit it and press Enter to change the script. Switch off \"Fold simple values\" to see it as nodes."));
				if (code_font.is_valid()) {
					field->add_theme_font_override(SceneStringName(font), code_font);
					field->add_theme_font_size_override(SceneStringName(font_size), code_font_size);
				}
				field->connect("text_submitted", callable_mp(this, &GraphScriptView::_inline_edited).bind(node.id, r));
				box->add_child(field);
				left = box;
			} else {
				Label *label = memnew(Label);
				label->set_text(has_in && !node.inputs[r].exec ? node.inputs[r].name : String());
				left = label;
			}
			left->set_h_size_flags(Control::SIZE_EXPAND_FILL);
			Label *right = memnew(Label);
			right->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
			row->add_child(left);
			row->add_child(right);
			gn->add_child(row);

			bool in_exec = false;
			bool out_exec = false;
			String in_type;
			String out_type;
			if (has_in) {
				in_exec = node.inputs[r].exec;
				in_type = node.inputs[r].type;
				if (in_type.is_empty() && !in_exec) {
					// The wire takes the colour of what feeds it.
					for (const GraphScriptEdge &e : func.edges) {
						if (e.to_node == node.id && e.to_port == r && !e.exec) {
							const int from = func.find_node(e.from_node);
							if (from >= 0 && e.from_port < func.nodes[from].outputs.size()) {
								in_type = func.nodes[from].outputs[e.from_port].type;
							}
							break;
						}
					}
				}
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
	_update_running(false);
	if (fit_pending) {
		// Sizes of the nodes are known after the next frame.
		get_tree()->create_timer(0.1)->connect("timeout", callable_mp(this, &GraphScriptView::_fit_graph).bind(true));
	} else {
		graph->set_zoom(previous_zoom);
		graph->set_scroll_offset(previous_scroll);
	}
}

// Zoom and scroll so that the function is in view. When p_readable is set the text never
// gets smaller than what can be read; a long function then starts at its entry node and
// is scrolled sideways. The Fit button fits the whole function, however small.
void GraphScriptView::_fit_graph(bool p_readable) {
	fit_pending = false;
	Rect2 bounds;
	bool first = true;
	for (int i = 0; i < graph->get_child_count(); i++) {
		GraphElement *element = Object::cast_to<GraphElement>(graph->get_child(i));
		if (!element) {
			continue;
		}
		const Rect2 r(element->get_position_offset(), element->get_size());
		bounds = first ? r : bounds.merge(r);
		first = false;
	}
	const Vector2 view = graph->get_size();
	if (first || view.x < 50 || view.y < 50) {
		return;
	}
	const Vector2 pad = Vector2(24, 56) * EDSCALE;
	float zoom = MIN((view.x - 2 * pad.x) / MAX(bounds.size.x, 1.0f), (view.y - 2 * pad.y) / MAX(bounds.size.y, 1.0f));
	zoom = CLAMP(zoom, p_readable ? 0.7f : 0.2f, 1.0f);
	graph->set_zoom(zoom);
	graph->set_scroll_offset(bounds.position * zoom - pad);
}

void GraphScriptView::_inline_edited(const String &p_text, int p_node, int p_port) {
	const GraphScriptFunction *func = _get_current_function();
	if (!func) {
		return;
	}
	const int index = func->find_node(p_node);
	if (index < 0 || p_port < 0 || p_port >= func->nodes[index].inputs.size()) {
		return;
	}
	const GraphScriptPort &port = func->nodes[index].inputs[p_port];
	const String text = p_text.strip_edges();
	if (text == port.inline_text) {
		return;
	}
	if (text.is_empty() || text.contains("\n")) {
		_reload();
		_fail(TTR("A value cannot be empty. Use Edit Code on the node to remove it."));
		return;
	}
	String current;
	if (!_prepare_edit(current)) {
		return;
	}
	func = _get_current_function();
	if (!func) {
		return;
	}
	GraphScriptChange change;
	String new_source;
	String error;
	if (!GraphScriptEdit::plan_replace(current, func->nodes[func->find_node(p_node)].inputs[p_port].range, text, change, error) || !GraphScriptEdit::check_change(current, change, new_source, error)) {
		// Show the old text in the field again, then say why.
		_reload();
		_fail(error);
		return;
	}
	_apply_change(change, new_source);
}

void GraphScriptView::_fill_functions() {
	function_picker->clear();
	for (const GraphScriptFunction &func : result.functions) {
		function_picker->add_item(func.name);
		function_picker->set_item_tooltip(-1, func.signature);
	}

	member_list->clear();
	for (const GraphScriptMember &m : result.members) {
		String icon = "MemberProperty";
		if (m.kind == "constant") {
			icon = "MemberConstant";
		} else if (m.kind == "signal") {
			icon = "MemberSignal";
		} else if (m.kind == "enum" || m.kind == "enum_value") {
			icon = "Enum";
		} else if (m.kind == "class") {
			icon = "Object";
		}
		member_list->add_item(m.name, get_editor_theme_icon(icon));
		member_list->set_item_tooltip(-1, m.kind + ": " + m.text);
	}
}

void GraphScriptView::_function_selected(int p_index) {
	fit_pending = true;
	_build_graph(p_index);
}

const GraphScriptFunction *GraphScriptView::_get_current_function() const {
	const int index = function_picker->get_selected();
	if (index < 0 || index >= result.functions.size()) {
		return nullptr;
	}
	return &result.functions[index];
}

const GraphScriptNode *GraphScriptView::_get_selected_node() const {
	const GraphScriptFunction *func = _get_current_function();
	if (!func || selected_node < 0) {
		return nullptr;
	}
	const int index = func->find_node(selected_node);
	return index >= 0 ? &func->nodes[index] : nullptr;
}

void GraphScriptView::_update_buttons() {
	const GraphScriptNode *node = _get_selected_node();
	const bool has_node = node && node->range.is_valid() && node->kind != GraphScriptNode::KIND_ENTRY;
	edit_button->set_disabled(!has_node);
	delete_button->set_disabled(!(has_node && node->kind == GraphScriptNode::KIND_STATEMENT));
	code_button->set_disabled(!(node && node->range.is_valid()));
	breakpoint_button->set_disabled(!(node && node->range.is_valid()));
	add_button->set_disabled(_get_current_function() == nullptr);
	new_button->set_disabled(script_path.is_empty() || !result.errors.is_empty());
	new_button->get_popup()->set_item_disabled(new_button->get_popup()->get_item_index(NEW_PARAMETER), _get_current_function() == nullptr);

	TextEdit *te = _find_text_edit();
	undo_button->set_disabled(!te || !te->has_undo());
	redo_button->set_disabled(!te || !te->has_redo());
}

void GraphScriptView::_node_selected(Node *p_node) {
	if (!p_node || !p_node->has_meta("gs_line")) {
		return;
	}
	selected_node = p_node->get_meta("gs_id");
	selected_line = p_node->get_meta("gs_line");
	selected_column = p_node->get_meta("gs_column");
	if (selected_line >= 1 && selected_line <= source_lines.size()) {
		_set_status(vformat(TTR("Line %d: %s"), selected_line, source_lines[selected_line - 1].strip_edges()), false);
	}
	_update_buttons();
}

void GraphScriptView::_node_deselected(Node *p_node) {
	if (p_node && p_node->has_meta("gs_id") && int(p_node->get_meta("gs_id")) == selected_node) {
		selected_node = -1;
		selected_line = -1;
		selected_column = -1;
		_update_buttons();
	}
}

void GraphScriptView::_member_activated(int p_index) {
	if (p_index >= 0 && p_index < result.members.size()) {
		_goto_line(result.members[p_index].range.start_line, result.members[p_index].range.start_column);
	}
}

void GraphScriptView::_fold_toggled(bool p_pressed) {
	_reload();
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

void GraphScriptView::_set_status(const String &p_text, bool p_error) {
	status_label->set_text(p_text);
	if (p_error) {
		status_label->add_theme_color_override(SceneStringName(font_color), Color(1.0, 0.55, 0.45));
	} else {
		status_label->remove_theme_color_override(SceneStringName(font_color));
	}
}

void GraphScriptView::_fail(const String &p_message) {
	_set_status(p_message, true);
	EditorToaster::get_singleton()->popup_str(p_message, EditorToaster::SEVERITY_WARNING);
}

// Finding and following the script editor's text.

TextEdit *GraphScriptView::_find_text_edit() const {
	ScriptEditor *script_editor = ScriptEditor::get_singleton();
	if (!script_editor || script_path.is_empty()) {
		return nullptr;
	}
	const Array editors = script_editor->call("get_open_script_editors");
	for (int i = 0; i < editors.size(); i++) {
		ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(editors[i]);
		if (!seb) {
			continue;
		}
		Ref<Resource> res = seb->get_edited_resource();
		if (res.is_valid() && res->get_path() == script_path) {
			return Object::cast_to<TextEdit>(seb->get_base_editor());
		}
	}
	return nullptr;
}

TextEdit *GraphScriptView::_ensure_text_edit() {
	TextEdit *te = _find_text_edit();
	if (te) {
		return te;
	}
	Ref<Script> script = ResourceLoader::load(script_path);
	if (script.is_valid() && ScriptEditor::get_singleton()) {
		// Opens the script in the background tab, without taking the focus.
		ScriptEditor::get_singleton()->edit(script, false);
	}
	te = _find_text_edit();
	_attach_editor(te);
	return te;
}

void GraphScriptView::_attach_editor(TextEdit *p_edit) {
	const ObjectID new_id = p_edit ? p_edit->get_instance_id() : ObjectID();
	if (new_id == attached_editor) {
		return;
	}
	TextEdit *old_edit = ObjectDB::get_instance<TextEdit>(attached_editor);
	if (old_edit && old_edit->is_connected("text_changed", callable_mp(this, &GraphScriptView::_text_changed))) {
		old_edit->disconnect("text_changed", callable_mp(this, &GraphScriptView::_text_changed));
	}
	if (old_edit && old_edit->is_connected("breakpoint_toggled", callable_mp(this, &GraphScriptView::_breakpoint_toggled))) {
		old_edit->disconnect("breakpoint_toggled", callable_mp(this, &GraphScriptView::_breakpoint_toggled));
	}
	attached_editor = new_id;
	if (p_edit) {
		p_edit->connect("text_changed", callable_mp(this, &GraphScriptView::_text_changed));
		if (Object::cast_to<CodeEdit>(p_edit)) {
			p_edit->connect("breakpoint_toggled", callable_mp(this, &GraphScriptView::_breakpoint_toggled));
		}
	}
}

void GraphScriptView::_text_changed() {
	refresh_timer->start();
	_update_buttons();
}

void GraphScriptView::_refresh_timeout() {
	TextEdit *te = _find_text_edit();
	if (!te || te->get_text() == source_text) {
		return;
	}
	_reload();
}

// Editing. Every edit is planned, checked, then applied to the script editor's text.

bool GraphScriptView::_prepare_edit(String &r_current) {
	TextEdit *te = _ensure_text_edit();
	if (!te) {
		_fail(TTR("The script could not be opened in the script editor."));
		return false;
	}
	r_current = te->get_text();
	if (r_current != source_text) {
		_reload();
		_fail(TTR("The script changed. The graph was updated, please try again."));
		return false;
	}
	return true;
}

bool GraphScriptView::_apply_change(const GraphScriptChange &p_change, const String &p_new_source, bool p_reload) {
	TextEdit *te = _find_text_edit();
	if (!te) {
		_fail(TTR("The script could not be opened in the script editor."));
		return false;
	}
	te->begin_complex_operation();
	if (p_change.start_line != p_change.end_line || p_change.start_column != p_change.end_column) {
		te->remove_text(p_change.start_line, p_change.start_column, p_change.end_line, p_change.end_column);
	}
	if (!p_change.text.is_empty()) {
		te->insert_text(p_change.text, p_change.start_line, p_change.start_column);
	}
	te->end_complex_operation();

	if (te->get_text() != p_new_source) {
		// Should not happen. Take the edit back instead of leaving a wrong script.
		te->undo();
		_fail(TTR("The edit did not give the expected text and was undone."));
		return false;
	}
	source_text = p_new_source;
	if (p_reload) {
		_reload();
		_set_status(TTR("Changed the script text. Undo with Ctrl+Z in the script editor, save with Ctrl+S."), false);
	}
	return true;
}

void GraphScriptView::_connection_request(const StringName &p_from, int p_from_port, const StringName &p_to, int p_to_port) {
	const GraphScriptFunction *func = _get_current_function();
	if (!func) {
		return;
	}
	// Names are "n<id>".
	const int from_id = String(p_from).substr(1).to_int();
	const int to_id = String(p_to).substr(1).to_int();
	const PendingDisconnect picked = pending;
	pending = PendingDisconnect();

	const int from_index = func->find_node(from_id);
	if (from_index < 0 || p_from_port < 0 || p_from_port >= func->nodes[from_index].outputs.size()) {
		return;
	}
	if (func->nodes[from_index].outputs[p_from_port].exec) {
		// A flow wire dropped on a statement: that statement moves to this place.
		_move_statement(to_id, from_id, p_from_port);
		return;
	}

	const bool moved_wire = picked.from_node == from_id && picked.from_port == p_from_port && picked.to_node >= 0;
	if (moved_wire && picked.to_node == to_id && picked.to_port == p_to_port) {
		return; // Dropped back where it came from.
	}
	String current;
	if (!_prepare_edit(current)) {
		return;
	}
	// Look the function up again: _prepare_edit may have rebuilt the graph.
	func = _get_current_function();
	if (!func) {
		return;
	}
	GraphScriptChange change;
	String new_source;
	String error;
	const bool planned = moved_wire
			? GraphScriptEdit::plan_reconnect(current, *func, from_id, p_from_port, picked.to_node, picked.to_port, to_id, p_to_port, change, error)
			: GraphScriptEdit::plan_connect(current, *func, from_id, p_from_port, to_id, p_to_port, change, error);
	if (!planned || !GraphScriptEdit::check_change(current, change, new_source, error)) {
		_fail(error);
		return;
	}
	_apply_change(change, new_source);
}

void GraphScriptView::_disconnection_request(const StringName &p_from, int p_from_port, const StringName &p_to, int p_to_port) {
	// The wire was picked up at its input end. Nothing is changed yet: where it is dropped
	// decides (another input, or empty space to take the value away).
	const GraphScriptFunction *func = _get_current_function();
	if (!func) {
		return;
	}
	const int from_id = String(p_from).substr(1).to_int();
	const int from_index = func->find_node(from_id);
	if (from_index < 0 || p_from_port < 0 || p_from_port >= func->nodes[from_index].outputs.size() || func->nodes[from_index].outputs[p_from_port].exec) {
		pending = PendingDisconnect();
		return;
	}
	pending.from_node = from_id;
	pending.from_port = p_from_port;
	pending.to_node = String(p_to).substr(1).to_int();
	pending.to_port = p_to_port;
}

void GraphScriptView::_connection_to_empty(const StringName &p_from, int p_from_port, const Vector2 &p_position) {
	// GraphEdit sends this only for a wire that was started at an output. A wire picked up at an
	// input end ends in _drag_ended instead.
	const PendingDisconnect picked = pending;
	pending = PendingDisconnect();
	if (picked.to_node < 0) {
		// A new wire from an output, dropped on empty space: the Add menu opens with what fits.
		_add_for_wire(String(p_from).substr(1).to_int(), p_from_port);
		return;
	}
	if (String(p_from).substr(1).to_int() != picked.from_node || p_from_port != picked.from_port) {
		return;
	}
	_disconnect_value(picked);
}

void GraphScriptView::_add_for_wire(int p_node, int p_port) {
	const GraphScriptFunction *func = _get_current_function();
	if (!func) {
		return;
	}
	const int index = func->find_node(p_node);
	if (index < 0 || p_port < 0 || p_port >= func->nodes[index].outputs.size()) {
		return;
	}
	const GraphScriptNode &from = func->nodes[index];
	const GraphScriptPort &out = from.outputs[p_port];
	Vector<GraphScriptNodeEntry> entries = GraphScriptNodes::get_builtin_entries();
	GraphScriptNodes::collect_project(script_path, source_text, entries);

	if (out.exec) {
		// A flow wire: new statements go where the output leads: right behind the statement,
		// at the start of a branch, or into a new else.
		if (from.kind == GraphScriptNode::KIND_VALUE) {
			return;
		}
		GraphScriptNodes::collect_class_members(result.extends_class, String(), script_path, entries);
		String title = TTR("Add after this Statement");
		if (from.kind == GraphScriptNode::KIND_ENTRY) {
			title = TTR("Add at the Start of the Function");
		} else if (out.name != "Next" && out.name != "Done") {
			bool has_statement = false;
			for (const GraphScriptEdge &e : func->edges) {
				has_statement = has_statement || (e.exec && e.from_node == p_node && e.from_port == p_port);
			}
			title = TTR("Add at the Start of this Branch");
			if (!has_statement && out.name == "False" && from.title == "If") {
				title = TTR("Add as Else Branch");
				GraphScriptNodeEntry else_if;
				else_if.name = TTR("Else If");
				else_if.category = "Basics";
				else_if.description = TTR("Adds an elif branch with a condition and a block below.");
				else_if.code = "elif true:\n\tpass";
				entries.push_back(else_if);
			}
		}
		add_from_node = p_node;
		add_from_port = p_port;
		add_from_flow = true;
		add_to_node = -1;
		add_to_port = -1;
		_popup_add_menu(entries, title, DisplayServer::get_singleton()->mouse_get_position());
		return;
	}

	String current;
	if (!_prepare_edit(current)) {
		return;
	}
	func = _get_current_function();
	if (!func) {
		return;
	}
	String value_text;
	String error;
	if (!GraphScriptEdit::get_value_text(current, *func, p_node, p_port, value_text, error)) {
		_fail(error);
		return;
	}
	Vector<GraphScriptNodeEntry> fitting;
	for (const GraphScriptNodeEntry &entry : entries) {
		GraphScriptNodeEntry made;
		if (GraphScriptNodes::make_entry_for_value(entry, out.type, value_text, made)) {
			fitting.push_back(made);
		}
	}
	// The methods and properties of the value's own class come with it, for scripts with a
	// class_name also what the script defines.
	GraphScriptNodes::collect_class_members(GraphScriptClassMembers::get_base_type(out.type), value_text, script_path, fitting);
	if (fitting.is_empty()) {
		_fail(TTR("Nothing in the Add menu takes this value."));
		return;
	}
	add_from_node = p_node;
	add_from_flow = false;
	add_to_node = -1;
	add_to_port = -1;
	_popup_add_menu(fitting, out.type.is_empty() ? vformat(TTR("Use %s"), value_text) : vformat(TTR("Use %s (%s)"), value_text, out.type), DisplayServer::get_singleton()->mouse_get_position());
}

void GraphScriptView::_connection_from_empty(const StringName &p_to, int p_to_port, const Vector2 &p_position) {
	// A wire started at an input that has no wire yet and dropped on empty space: ask what
	// should supply the value.
	pending = PendingDisconnect();
	// A click on the input without moving the wire away changes nothing.
	GraphNode *target = Object::cast_to<GraphNode>(graph->get_node_or_null(NodePath(String(p_to))));
	if (target && p_to_port >= 0 && p_to_port < target->get_input_port_count()) {
		const Vector2 port_position = target->get_input_port_position(p_to_port) * graph->get_zoom() + target->get_position();
		if (last_mouse_position.distance_to(port_position) < 14 * EDSCALE) {
			return;
		}
	}
	_add_for_input(String(p_to).substr(1).to_int(), p_to_port);
}

void GraphScriptView::_add_for_input(int p_node, int p_port) {
	const GraphScriptFunction *func = _get_current_function();
	if (!func) {
		return;
	}
	const int index = func->find_node(p_node);
	if (index < 0 || p_port < 0 || p_port >= func->nodes[index].inputs.size()) {
		return;
	}
	const GraphScriptNode &target = func->nodes[index];
	const GraphScriptPort &in = target.inputs[p_port];
	if (in.exec) {
		_set_status(TTR("Flow wires start at an output. Pull the wire from the statement before this one."), true);
		return;
	}
	if (!in.range.is_valid()) {
		_fail(TTR("This input has no value in the code yet. Write it in the code first."));
		return;
	}

	// What the input takes. For `var s := "t"` that is the type of the value in the code: the
	// variable would change its type if something else were put there.
	String wanted_type = in.type;
	if (wanted_type.is_empty() && in.type_is_inferred) {
		wanted_type = GraphScriptEdit::get_expression_type(source_text, in.range);
	}

	Vector<GraphScriptNodeEntry> candidates;
	GraphScriptNodes::collect_project(script_path, source_text, candidates);
	GraphScriptNodes::read_variables(source_text, String(), "This Script", candidates);
	GraphScriptNodes::collect_class_members(result.extends_class, String(), script_path, candidates);

	Vector<GraphScriptNodeEntry> fitting;
	// What is available at this place comes first: the parameters and variables of the function.
	auto before_or_at = [](int p_line_a, int p_col_a, int p_line_b, int p_col_b) {
		return p_line_a < p_line_b || (p_line_a == p_line_b && p_col_a <= p_col_b);
	};
	for (const GraphScriptNode &n : func->nodes) {
		if (n.id == p_node) {
			continue;
		}
		bool visible = n.kind == GraphScriptNode::KIND_ENTRY;
		if (!visible && n.range.is_valid() && target.range.is_valid()) {
			// Declared above this statement, or a loop whose body holds it.
			const bool above = before_or_at(n.range.end_line, n.range.end_column, target.range.start_line, target.range.start_column);
			const bool around = before_or_at(n.range.start_line, n.range.start_column, target.range.start_line, target.range.start_column) && before_or_at(target.range.end_line, target.range.end_column, n.range.end_line, n.range.end_column);
			visible = above || around;
		}
		if (!visible) {
			continue;
		}
		for (const GraphScriptPort &out : n.outputs) {
			if (out.exec || !out.is_variable || !GraphScriptNodes::types_compatible(wanted_type, out.type)) {
				continue;
			}
			GraphScriptNodeEntry entry;
			entry.name = out.name;
			entry.category = "This Function";
			entry.signature = out.name + (out.type.is_empty() ? String() : ": " + out.type);
			entry.description = vformat(TTR("The value of %s."), out.name);
			entry.code = out.name;
			fitting.push_back(entry);
		}
	}
	for (const GraphScriptNodeEntry &entry : candidates) {
		GraphScriptNodeEntry made;
		if (entry.category == "This Script" && entry.name == func->name) {
			continue; // A function that calls itself with its own result is rarely meant.
		}
		if (GraphScriptNodes::make_value_entry(entry, wanted_type, made)) {
			fitting.push_back(made);
		}
	}
	GraphScriptNodeEntry custom;
	custom.name = TTR("Custom Value...");
	custom.category = "Basics";
	custom.description = TTR("Type the expression that gives the value.");
	custom.custom = true;
	fitting.push_back(custom);

	add_from_node = -1;
	add_from_port = -1;
	add_from_flow = false;
	add_to_node = p_node;
	add_to_port = p_port;
	_popup_add_menu(fitting, wanted_type.is_empty() ? TTR("Use as Input") : vformat(TTR("Use as Input (%s)"), wanted_type), DisplayServer::get_singleton()->mouse_get_position());
}

void GraphScriptView::_disconnect_value(const PendingDisconnect &p_picked) {
	String current;
	if (!_prepare_edit(current)) {
		return;
	}
	const GraphScriptFunction *func = _get_current_function();
	if (!func) {
		return;
	}
	GraphScriptChange change;
	String new_source;
	String error;
	if (!GraphScriptEdit::plan_disconnect(current, *func, p_picked.to_node, p_picked.to_port, change, error) || !GraphScriptEdit::check_change(current, change, new_source, error)) {
		_fail(error);
		return;
	}
	_apply_change(change, new_source);
}

void GraphScriptView::_graph_input(const Ref<InputEvent> &p_event) {
	// Where the mouse was last: GraphEdit gives no position with the end of a drag.
	Ref<InputEventMouse> mouse = p_event;
	if (mouse.is_valid()) {
		last_mouse_position = mouse->get_position();
	}
}

void GraphScriptView::_finish_drag() {
	// A wire picked up at an input and dropped on empty space: connection_request did not
	// run (it would have cleared the pending entry), and GraphEdit sends no connection_to_empty
	// after it disconnected the wire itself. Drop on the same input is a connection_request too.
	const PendingDisconnect picked = pending;
	pending = PendingDisconnect();
	if (picked.to_node < 0) {
		return;
	}
	// A click on the input without moving the wire away changes nothing.
	GraphNode *target = Object::cast_to<GraphNode>(graph->get_node_or_null(NodePath("n" + itos(picked.to_node))));
	if (target && picked.to_port >= 0 && picked.to_port < target->get_input_port_count()) {
		const Vector2 port_position = target->get_input_port_position(picked.to_port) * graph->get_zoom() + target->get_position();
		if (last_mouse_position.distance_to(port_position) < 14 * EDSCALE) {
			return;
		}
	}
	_disconnect_value(picked);
}

void GraphScriptView::_drag_ended() {
	// After the handlers of connection_request and connection_to_empty have run.
	callable_mp(this, &GraphScriptView::_finish_drag).call_deferred();
}

void GraphScriptView::_move_statement(int p_moved, int p_anchor, int p_port) {
	String current;
	if (!_prepare_edit(current)) {
		return;
	}
	const GraphScriptFunction *func = _get_current_function();
	if (!func) {
		return;
	}
	GraphScriptChange change;
	String new_source;
	String error;
	if (!GraphScriptEdit::move_statement(current, *func, p_moved, p_anchor, p_port, change, new_source, error)) {
		_fail(error);
		return;
	}
	_apply_change(change, new_source);
}

void GraphScriptView::_save_layout() {
	const GraphScriptFunction *func = _get_current_function();
	if (!func || script_path.is_empty()) {
		return;
	}
	// Only nodes that are not where the automatic layout puts them are remembered.
	Dictionary positions;
	for (int i = 0; i < graph->get_child_count(); i++) {
		GraphNode *gn = Object::cast_to<GraphNode>(graph->get_child(i));
		if (!gn || !gn->has_meta("gs_id")) {
			continue;
		}
		const int index = func->find_node(gn->get_meta("gs_id"));
		if (index < 0) {
			continue;
		}
		const GraphScriptNode &node = func->nodes[index];
		const Vector2 position = (gn->get_position_offset() - _graph_margin()) / EDSCALE;
		if ((position - node.position).length() > 1.0f) {
			positions[GraphScriptLayout::node_key(*func, node)] = position;
		}
	}
	GraphScriptLayout::set_function(layout_data, GraphScriptLayout::function_key(*func, fold_check->is_pressed()), positions);
	const Error err = GraphScriptLayout::save(script_path, layout_data);
	if (err != OK) {
		_fail(vformat(TTR("Could not save the node positions to %s."), GraphScriptLayout::get_layout_path(script_path)));
	}
}

void GraphScriptView::_reset_layout() {
	const GraphScriptFunction *func = _get_current_function();
	if (!func) {
		return;
	}
	GraphScriptLayout::set_function(layout_data, GraphScriptLayout::function_key(*func, fold_check->is_pressed()), Dictionary());
	GraphScriptLayout::save(script_path, layout_data);
	fit_pending = true;
	_build_graph(function_picker->get_selected());
}

void GraphScriptView::_delete_nodes_request(const Array &p_nodes) {
	_delete_selected();
}

void GraphScriptView::_delete_selected() {
	const GraphScriptFunction *func = _get_current_function();
	if (!func) {
		return;
	}
	// The statements that are selected, bottom first so that the lines above stay valid.
	Vector<int> ids;
	for (int i = 0; i < graph->get_child_count(); i++) {
		GraphNode *gn = Object::cast_to<GraphNode>(graph->get_child(i));
		if (gn && gn->is_selected() && gn->has_meta("gs_id")) {
			const int index = func->find_node(gn->get_meta("gs_id"));
			if (index >= 0 && func->nodes[index].kind == GraphScriptNode::KIND_STATEMENT && func->nodes[index].range.is_valid()) {
				ids.push_back(func->nodes[index].id);
			}
		}
	}
	if (ids.is_empty()) {
		_fail(TTR("Select a statement to delete. Values go away when the statement that uses them changes."));
		return;
	}
	// Bottom statement first, so that the lines of the others stay valid.
	for (int i = 0; i < ids.size(); i++) {
		for (int j = i + 1; j < ids.size(); j++) {
			if (func->nodes[func->find_node(ids[j])].range.start_line > func->nodes[func->find_node(ids[i])].range.start_line) {
				SWAP(ids.write[i], ids.write[j]);
			}
		}
	}

	String current;
	if (!_prepare_edit(current)) {
		return;
	}
	// _prepare_edit leaves the graph unchanged when it succeeds, so func is still valid.
	int deleted = 0;
	for (int id : ids) {
		GraphScriptChange change;
		String new_source;
		String error;
		const GraphScriptNode &node = func->nodes[func->find_node(id)];
		if (!GraphScriptEdit::delete_statement(current, node, change, new_source, error)) {
			_fail(error);
			break;
		}
		if (!_apply_change(change, new_source, false)) {
			break;
		}
		current = new_source;
		deleted++;
	}
	if (deleted > 0) {
		_reload();
		_set_status(TTR("Deleted from the script text. Undo with Ctrl+Z in the script editor, save with Ctrl+S."), false);
	}
}

void GraphScriptView::_edit_code() {
	const GraphScriptNode *node = _get_selected_node();
	if (!node || !node->range.is_valid() || node->kind == GraphScriptNode::KIND_ENTRY) {
		return;
	}
	dialog_mode = DIALOG_EDIT;
	code_dialog->set_title(TTR("Edit Code"));
	code_edit->set_text(GraphScriptReader::get_range_text(source_lines, node->range));
	code_dialog->popup_centered(Size2(560, 260) * EDSCALE);
	code_edit->grab_focus();
}

void GraphScriptView::_code_dialog_confirmed() {
	const String text = code_edit->get_text();
	if (dialog_mode == DIALOG_INSERT) {
		_insert_code(text);
		return;
	}

	String current;
	if (!_prepare_edit(current)) {
		return;
	}
	const GraphScriptNode *node = _get_selected_node();
	GraphScriptChange change;
	String new_source;
	String error;
	if (!node || !GraphScriptEdit::plan_replace(current, node->range, text, change, error)) {
		_fail(error.is_empty() ? TTR("Select a node first.") : error);
		return;
	}
	if (!GraphScriptEdit::check_change(current, change, new_source, error)) {
		_fail(error);
		return;
	}
	_apply_change(change, new_source);
}

// Adds statements after the selected statement, or at the start of the function.
void GraphScriptView::_insert_code(const String &p_code) {
	String current;
	if (!_prepare_edit(current)) {
		return;
	}
	const GraphScriptFunction *func = _get_current_function();
	const GraphScriptNode *node = _get_selected_node();
	if (!func) {
		return;
	}
	const int from_wire = add_from_node;
	const int from_port = add_from_port;
	const bool from_flow = add_from_flow;
	const int to_node = add_to_node;
	const int to_port = add_to_port;
	add_from_node = -1;
	add_from_port = -1;
	add_from_flow = false;
	add_to_node = -1;
	add_to_port = -1;
	if (from_wire >= 0) {
		// The menu was opened from a wire: that decides the place.
		const int from_index = func->find_node(from_wire);
		node = from_index >= 0 ? &func->nodes[from_index] : nullptr;
	}
	GraphScriptChange change;
	String new_source;
	String error;

	bool planned = false;
	if (to_node >= 0) {
		planned = GraphScriptEdit::plan_set_input(current, *func, to_node, to_port, p_code, change, error);
	} else if (from_wire >= 0 && from_flow) {
		planned = GraphScriptEdit::plan_insert_at_output(current, *func, from_wire, from_port, p_code, change, error);
	} else if (from_wire >= 0) {
		planned = GraphScriptEdit::plan_insert_for_value(current, *func, from_wire, p_code, change, error);
	} else if (node && node->kind == GraphScriptNode::KIND_VALUE) {
		_fail(TTR("Select a statement (or nothing, to add at the start of the function)."));
		return;
	} else if (node && node->kind == GraphScriptNode::KIND_STATEMENT) {
		planned = GraphScriptEdit::plan_insert_after(current, *node, p_code, change, error);
	} else {
		// Nothing or the function's start selected: add at the top of the function body.
		for (const GraphScriptNode &n : func->nodes) {
			if (n.kind == GraphScriptNode::KIND_STATEMENT && n.range.is_valid()) {
				planned = GraphScriptEdit::plan_insert_before(current, n, p_code, change, error);
				break;
			}
		}
	}
	if (!planned) {
		_fail(error.is_empty() ? TTR("There is no place to add code here.") : error);
		return;
	}
	if (!GraphScriptEdit::check_change(current, change, new_source, error)) {
		_fail(error);
		return;
	}
	_apply_change(change, new_source);
}

void GraphScriptView::_add_pressed() {
	if (!_get_current_function()) {
		return;
	}
	add_from_node = -1;
	add_from_port = -1;
	add_from_flow = false;
	add_to_node = -1;
	add_to_port = -1;
	Vector<GraphScriptNodeEntry> entries = GraphScriptNodes::get_builtin_entries();
	GraphScriptNodes::collect_project(script_path, source_text, entries);
	// What the script inherits: the functions and variables of the classes it extends and
	// the methods and properties of the engine class at the end of the chain.
	GraphScriptNodes::collect_class_members(result.extends_class, String(), script_path, entries);
	_popup_add_menu(entries, String(), add_button->get_screen_position() + Point2(0, add_button->get_size().y));
}

#ifdef MODULE_VISUAL_SHADER_ENABLED
namespace {
// The popup remembers the last picks by id, so an entry keeps its id from one opening to the
// next: it comes from what the entry is, not from its place in the list.
int menu_entry_id(const GraphScriptNodeEntry &p_entry) {
	return int((p_entry.category + "|" + p_entry.name + "|" + p_entry.signature).hash() & 0x7fffffff);
}
} // namespace
#endif

void GraphScriptView::_popup_add_menu(const Vector<GraphScriptNodeEntry> &p_entries, const String &p_title, const Point2i &p_screen_position) {
#ifdef MODULE_VISUAL_SHADER_ENABLED
	menu_entries = p_entries;
	search_popup->clear_entries();
	// The entries are added in the order the menu shows them (what is at hand first), the
	// popup keeps that order inside a category.
	const Vector<int> order = GraphScriptAddDialog::get_menu_order(p_entries);
	for (int index : order) {
		const GraphScriptNodeEntry &e = p_entries[index];
		search_popup->add_entry(menu_entry_id(e), e.name, e.category, GraphScriptAddDialog::get_entry_info(e));
	}
	search_popup->set_expanded_categories(Vector<String>({ "This Function", "Common", "Basics", "This Script" }));
	search_popup->set_header(p_title);
	search_popup->popup_at(p_screen_position);
#else
	add_dialog->popup_entries(p_entries, p_title);
#endif
}

#ifdef MODULE_VISUAL_SHADER_ENABLED
void GraphScriptView::_popup_chosen(int p_id) {
	for (const GraphScriptNodeEntry &entry : menu_entries) {
		if (menu_entry_id(entry) == p_id) {
			_add_picked(entry.code, entry.custom);
			return;
		}
	}
}
#endif

void GraphScriptView::_add_picked(const String &p_code, bool p_custom) {
	if (p_custom) {
		dialog_mode = DIALOG_INSERT;
		code_dialog->set_title(add_to_node >= 0 ? TTR("Custom Value") : TTR("Add Code"));
		code_edit->set_text(String());
		code_dialog->popup_centered(Size2(560, 260) * EDSCALE);
		code_edit->grab_focus();
		return;
	}
	_insert_code(p_code);
}

// Creating new functions and variables. Each is one text change at a fixed place (the end of
// the script, the variable block), checked like every other edit.

void GraphScriptView::_new_menu_pressed(int p_id) {
	new_kind = (NewKind)p_id;
	const GraphScriptFunction *current = _get_current_function();
	if (new_kind == NEW_PARAMETER && !current) {
		return;
	}
	const bool has_type = new_kind != NEW_SIGNAL;
	const bool has_parameters = new_kind == NEW_FUNCTION || new_kind == NEW_SIGNAL;
	const bool has_value = new_kind == NEW_VARIABLE || new_kind == NEW_CONSTANT || new_kind == NEW_PARAMETER;
	switch (new_kind) {
		case NEW_FUNCTION:
			new_dialog->set_title(TTR("New Function"));
			break;
		case NEW_VARIABLE:
			new_dialog->set_title(TTR("New Variable"));
			break;
		case NEW_SIGNAL:
			new_dialog->set_title(TTR("New Signal"));
			break;
		case NEW_CONSTANT:
			new_dialog->set_title(TTR("New Constant"));
			break;
		case NEW_PARAMETER:
			new_dialog->set_title(vformat(TTR("New Parameter for %s"), current->name));
			break;
	}
	switch (new_kind) {
		case NEW_FUNCTION:
			new_info_label->set_text(TTR("Adds a function at the end of the script."));
			break;
		case NEW_VARIABLE:
			new_info_label->set_text(TTR("Adds a variable below the other variables of the script."));
			break;
		case NEW_SIGNAL:
			new_info_label->set_text(TTR("Adds a signal at the top of the script."));
			break;
		case NEW_CONSTANT:
			new_info_label->set_text(TTR("Adds a constant at the top of the script."));
			break;
		case NEW_PARAMETER:
			new_info_label->set_text(vformat(TTR("Adds a parameter to %s. Calls of the function are not changed."), current->name));
			break;
	}
	new_type_label->set_text(new_kind == NEW_FUNCTION ? TTR("Return type:") : TTR("Type:"));
	new_type_edit->set_placeholder(new_kind == NEW_FUNCTION ? TTR("optional, for example int") : TTR("optional, for example float"));
	new_parameters_edit->set_placeholder(new_kind == NEW_SIGNAL ? TTR("optional, for example amount: int") : TTR("optional, for example delta: float"));
	new_value_label->set_text(new_kind == NEW_VARIABLE ? TTR("Initial value:") : (new_kind == NEW_CONSTANT ? TTR("Value:") : TTR("Default value:")));
	new_value_edit->set_placeholder(new_kind == NEW_CONSTANT ? TTR("for example 10") : (new_kind == NEW_PARAMETER ? TTR("optional, calls without it keep working") : TTR("optional, for example 1.5")));
	new_type_label->set_visible(has_type);
	new_type_edit->set_visible(has_type);
	new_parameters_label->set_visible(has_parameters);
	new_parameters_edit->set_visible(has_parameters);
	new_value_label->set_visible(has_value);
	new_value_edit->set_visible(has_value);
	new_export_check->set_visible(new_kind == NEW_VARIABLE);
	new_name_edit->clear();
	new_type_edit->clear();
	new_parameters_edit->clear();
	new_value_edit->clear();
	new_export_check->set_pressed_no_signal(false);
	new_error_label->set_text(String());
	new_dialog->reset_size();
	new_dialog->popup_centered();
	new_name_edit->grab_focus();
}

void GraphScriptView::_new_confirmed() {
	String current;
	if (!_prepare_edit(current)) {
		new_error_label->set_text(status_label->get_text());
		return;
	}
	const String name = new_name_edit->get_text().strip_edges();
	const String type = new_type_edit->get_text();
	const String parameters = new_parameters_edit->get_text();
	const String value = new_value_edit->get_text();
	GraphScriptChange change;
	String new_source;
	String error;
	bool ok = false;
	int broken_calls = 0;
	Vector<int> call_lines;
	switch (new_kind) {
		case NEW_FUNCTION:
			ok = GraphScriptEdit::plan_add_function(current, name, parameters, type, change, error) &&
					GraphScriptEdit::check_change(current, change, new_source, error, GraphScriptEdit::ADDITION_FUNCTION, name);
			break;
		case NEW_VARIABLE:
			ok = GraphScriptEdit::plan_add_variable(current, name, type, value, new_export_check->is_pressed(), change, error) &&
					GraphScriptEdit::check_change(current, change, new_source, error, GraphScriptEdit::ADDITION_MEMBER, name);
			break;
		case NEW_SIGNAL:
			ok = GraphScriptEdit::plan_add_signal(current, name, parameters, change, error) &&
					GraphScriptEdit::check_change(current, change, new_source, error, GraphScriptEdit::ADDITION_MEMBER, name);
			break;
		case NEW_CONSTANT:
			ok = GraphScriptEdit::plan_add_constant(current, name, type, value, change, error) &&
					GraphScriptEdit::check_change(current, change, new_source, error, GraphScriptEdit::ADDITION_MEMBER, name);
			break;
		case NEW_PARAMETER: {
			const GraphScriptFunction *func = _get_current_function();
			ok = func && GraphScriptEdit::plan_add_parameter(current, *func, name, type, value, change, broken_calls, call_lines, error) &&
					GraphScriptEdit::check_change(current, change, new_source, error, GraphScriptEdit::ADDITION_NONE, String(), broken_calls);
		} break;
	}
	if (!ok) {
		// Stay in the dialog so the input can be corrected.
		new_error_label->set_text(error);
		return;
	}
	new_dialog->hide();
	if (new_kind == NEW_FUNCTION) {
		select_after_reload = name;
	}
	if (!_apply_change(change, new_source, false)) {
		select_after_reload = String();
		return;
	}
	_reload();

	switch (new_kind) {
		case NEW_FUNCTION:
			_set_status(vformat(TTR("Created function %s at the end of the script. Undo with Ctrl+Z in the script editor, save with Ctrl+S."), name), false);
			break;
		case NEW_VARIABLE:
			_set_status(vformat(TTR("Created variable %s. Undo with Ctrl+Z in the script editor, save with Ctrl+S."), name), false);
			break;
		case NEW_SIGNAL:
			_set_status(vformat(TTR("Created signal %s. Undo with Ctrl+Z in the script editor, save with Ctrl+S."), name), false);
			break;
		case NEW_CONSTANT:
			_set_status(vformat(TTR("Created constant %s. Undo with Ctrl+Z in the script editor, save with Ctrl+S."), name), false);
			break;
		case NEW_PARAMETER: {
			if (broken_calls == 0) {
				_set_status(vformat(TTR("Added parameter %s. Undo with Ctrl+Z in the script editor, save with Ctrl+S."), name), false);
				break;
			}
			// Several calls in one line are listed once.
			String lines_text;
			int last = -1;
			for (int line : call_lines) {
				if (line != last) {
					lines_text += (lines_text.is_empty() ? String() : ", ") + itos(line);
					last = line;
				}
			}
			_fail(vformat(TTR("Added parameter %s. These calls need an argument now (script lines %s). Calls from other scripts are not checked."), name, lines_text));
		} break;
	}
}

void GraphScriptView::_undo() {
	TextEdit *te = _find_text_edit();
	if (te) {
		te->undo();
		_reload();
	}
}

void GraphScriptView::_redo() {
	TextEdit *te = _find_text_edit();
	if (te) {
		te->redo();
		_reload();
	}
}

void GraphScriptView::_reload() {
	if (script_path.is_empty()) {
		return;
	}
	TextEdit *te = _find_text_edit();
	_attach_editor(te);

	String source;
	if (te) {
		// The open script editor is the truth, including text that is not saved yet.
		source = te->get_text();
	} else {
		Error err = OK;
		source = FileAccess::get_file_as_string(script_path, &err);
		if (err != OK) {
			EditorToaster::get_singleton()->popup_str(vformat(TTR("Could not read %s."), script_path), EditorToaster::SEVERITY_ERROR);
			return;
		}
		source = source.replace("\r\n", "\n");
	}

	String previous_function = function_picker->get_selected() >= 0 ? function_picker->get_item_text(function_picker->get_selected()) : String();
	if (!select_after_reload.is_empty()) {
		previous_function = select_after_reload; // A function that was just created.
		select_after_reload = String();
		fit_pending = true;
	}

	layout_data = GraphScriptLayout::load(script_path);
	source_text = source;
	source_lines = source.split("\n", true);
	GraphScriptReader::read(source, script_path, result, fold_check->is_pressed());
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
		_set_status(vformat(TTR("The script has errors, so the graph may be incomplete and editing is off until they are fixed. First error at %s"), result.errors[0]), true);
	} else if (result.functions.is_empty()) {
		_set_status(TTR("This script has no functions."), false);
	} else {
		_set_status(vformat(TTR("%d functions. Select a node to see its line. Edits go into the script text and can be undone in the script editor."), result.functions.size()), false);
	}
	_update_buttons();
}

void GraphScriptView::show_script(const String &p_path) {
	script_path = p_path;
	fit_pending = true;
	_reload();
}

void GraphScriptView::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			EditorDebuggerNode *debugger = EditorDebuggerNode::get_singleton();
			if (debugger && !debugger->is_connected("set_execution", callable_mp(this, &GraphScriptView::_set_execution))) {
				debugger->connect("set_execution", callable_mp(this, &GraphScriptView::_set_execution));
				debugger->connect("clear_execution", callable_mp(this, &GraphScriptView::_clear_execution));
			}
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			if (code_button) {
				code_button->set_button_icon(get_editor_theme_icon(SNAME("Script")));
				reload_button->set_button_icon(get_editor_theme_icon(SNAME("Reload")));
				undo_button->set_button_icon(get_editor_theme_icon(SNAME("UndoRedo")));
				redo_button->set_button_icon(get_editor_theme_icon(SNAME("Redo")));
				delete_button->set_button_icon(get_editor_theme_icon(SNAME("Remove")));
				add_button->set_button_icon(get_editor_theme_icon(SNAME("Add")));
				edit_button->set_button_icon(get_editor_theme_icon(SNAME("Edit")));
				Ref<Font> font = get_theme_font(SNAME("source"), EditorStringName(EditorFonts));
				if (font.is_valid()) {
					code_edit->add_theme_font_override(SceneStringName(font), font);
				}
			}
		} break;
	}
}

GraphScriptView::GraphScriptView() {
	set_name("VisualScriptView");
	set_custom_minimum_size(Size2(0, 200) * EDSCALE);

	// Wraps into a second row when the window is narrow, so the toolbar never pushes the
	// editor's docks out of the window.
	HFlowContainer *toolbar = memnew(HFlowContainer);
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
	reload_button->set_tooltip_text(TTR("Read the script again"));
	reload_button->connect(SceneStringName(pressed), callable_mp(this, &GraphScriptView::_reload));
	toolbar->add_child(reload_button);

	fit_button = memnew(Button);
	fit_button->set_text(TTR("Fit"));
	fit_button->set_tooltip_text(TTR("Zoom so that the whole function is visible"));
	fit_button->connect(SceneStringName(pressed), callable_mp(this, &GraphScriptView::_fit_graph).bind(false));
	toolbar->add_child(fit_button);

	layout_button = memnew(Button);
	layout_button->set_text(TTR("Auto Layout"));
	layout_button->set_tooltip_text(TTR("Forget the node positions you set for this function and arrange it automatically"));
	layout_button->connect(SceneStringName(pressed), callable_mp(this, &GraphScriptView::_reset_layout));
	toolbar->add_child(layout_button);

	code_button = memnew(Button);
	code_button->set_text(TTR("Show in Code"));
	code_button->set_tooltip_text(TTR("Open the script editor at the selected node's line"));
	code_button->set_disabled(true);
	code_button->connect(SceneStringName(pressed), callable_mp(this, &GraphScriptView::_show_in_code));
	toolbar->add_child(code_button);

	fold_check = memnew(CheckBox);
	fold_check->set_text(TTR("Fold simple values"));
	fold_check->set_tooltip_text(TTR("Show simple values (numbers, text, members, a.b.c) as text inside the node that uses them instead of as separate nodes."));
	fold_check->set_pressed_no_signal(true);
	fold_check->connect(SceneStringName(toggled), callable_mp(this, &GraphScriptView::_fold_toggled));
	toolbar->add_child(fold_check);

	toolbar->add_child(memnew(VSeparator));

	add_button = memnew(Button);
	add_button->set_text(TTR("Add..."));
	add_button->set_tooltip_text(TTR("Add a statement after the selected statement (or at the start of the function). Your own functions are listed too."));
	add_button->set_disabled(true);
	add_button->connect(SceneStringName(pressed), callable_mp(this, &GraphScriptView::_add_pressed));
	toolbar->add_child(add_button);

	new_button = memnew(MenuButton);
	new_button->set_text(TTR("New"));
	new_button->set_flat(false);
	new_button->set_tooltip_text(TTR("Create a new function or variable in the script"));
	new_button->set_disabled(true);
	new_button->get_popup()->add_item(TTR("Function..."), 0);
	new_button->get_popup()->add_item(TTR("Variable..."), 1);
	new_button->get_popup()->add_item(TTR("Signal..."), NEW_SIGNAL);
	new_button->get_popup()->add_item(TTR("Constant..."), NEW_CONSTANT);
	new_button->get_popup()->add_separator();
	new_button->get_popup()->add_item(TTR("Parameter for the Shown Function..."), NEW_PARAMETER);
	new_button->get_popup()->connect("id_pressed", callable_mp(this, &GraphScriptView::_new_menu_pressed));
	toolbar->add_child(new_button);

	edit_button = memnew(Button);
	edit_button->set_text(TTR("Edit Code"));
	edit_button->set_tooltip_text(TTR("Change the code of the selected node"));
	edit_button->set_disabled(true);
	edit_button->connect(SceneStringName(pressed), callable_mp(this, &GraphScriptView::_edit_code));
	toolbar->add_child(edit_button);

	delete_button = memnew(Button);
	delete_button->set_text(TTR("Delete"));
	delete_button->set_tooltip_text(TTR("Delete the selected statements from the script"));
	delete_button->set_disabled(true);
	delete_button->connect(SceneStringName(pressed), callable_mp(this, &GraphScriptView::_delete_selected));
	toolbar->add_child(delete_button);

	breakpoint_button = memnew(Button);
	breakpoint_button->set_text(TTR("Breakpoint"));
	breakpoint_button->set_tooltip_text(TTR("Set or remove a breakpoint on the line of the selected node. While the game is stopped there, the node is lit up."));
	breakpoint_button->set_disabled(true);
	breakpoint_button->connect(SceneStringName(pressed), callable_mp(this, &GraphScriptView::_toggle_breakpoint));
	toolbar->add_child(breakpoint_button);

	undo_button = memnew(Button);
	undo_button->set_text(TTR("Undo"));
	undo_button->set_tooltip_text(TTR("Undo in the script editor"));
	undo_button->set_disabled(true);
	undo_button->connect(SceneStringName(pressed), callable_mp(this, &GraphScriptView::_undo));
	toolbar->add_child(undo_button);

	redo_button = memnew(Button);
	redo_button->set_text(TTR("Redo"));
	redo_button->set_tooltip_text(TTR("Redo in the script editor"));
	redo_button->set_disabled(true);
	redo_button->connect(SceneStringName(pressed), callable_mp(this, &GraphScriptView::_redo));
	toolbar->add_child(redo_button);

	HSplitContainer *split = memnew(HSplitContainer);
	split->set_v_size_flags(SIZE_EXPAND_FILL);
	add_child(split);

	member_list = memnew(ItemList);
	member_list->set_custom_minimum_size(Size2(260, 0) * EDSCALE);
	member_list->set_text_overrun_behavior(TextServer::OVERRUN_TRIM_ELLIPSIS);
	member_list->set_tooltip_text(TTR("Variables, signals, constants, enums and inner classes. Double-click to jump to the declaration."));
	member_list->connect("item_activated", callable_mp(this, &GraphScriptView::_member_activated));
	split->add_child(member_list);

	graph = memnew(GraphScriptGraphEdit);
	graph->set_h_size_flags(SIZE_EXPAND_FILL);
	graph->set_right_disconnects(true);
	graph->set_minimap_size(Vector2(300, 190) * EDSCALE);
	graph->set_minimap_opacity(0.85);
	graph->connect("node_selected", callable_mp(this, &GraphScriptView::_node_selected));
	graph->connect("node_deselected", callable_mp(this, &GraphScriptView::_node_deselected));
	graph->connect("connection_request", callable_mp(this, &GraphScriptView::_connection_request));
	graph->connect("disconnection_request", callable_mp(this, &GraphScriptView::_disconnection_request));
	graph->connect("delete_nodes_request", callable_mp(this, &GraphScriptView::_delete_nodes_request));
	graph->connect("connection_to_empty", callable_mp(this, &GraphScriptView::_connection_to_empty));
	graph->connect("connection_from_empty", callable_mp(this, &GraphScriptView::_connection_from_empty));
	graph->connect("connection_drag_ended", callable_mp(this, &GraphScriptView::_drag_ended));
	graph->connect(SceneStringName(gui_input), callable_mp(this, &GraphScriptView::_graph_input));
	graph->connect("end_node_move", callable_mp(this, &GraphScriptView::_save_layout));
	split->add_child(graph);

	status_label = memnew(Label);
	status_label->set_text_overrun_behavior(TextServer::OVERRUN_TRIM_ELLIPSIS);
	add_child(status_label);

	add_dialog = memnew(GraphScriptAddDialog);
	add_dialog->set_picked_callback(callable_mp(this, &GraphScriptView::_add_picked));
	add_child(add_dialog);
#ifdef MODULE_VISUAL_SHADER_ENABLED
	search_popup = memnew(GraphSearchPopup);
	search_popup->connect("entry_chosen", callable_mp(this, &GraphScriptView::_popup_chosen));
	add_child(search_popup);
#endif

	code_dialog = memnew(ConfirmationDialog);
	code_dialog->set_ok_button_text(TTR("Apply"));
	code_dialog->connect("confirmed", callable_mp(this, &GraphScriptView::_code_dialog_confirmed));
	add_child(code_dialog);

	code_edit = memnew(TextEdit);
	code_edit->set_custom_minimum_size(Size2(520, 200) * EDSCALE);
	code_edit->set_tooltip_text(TTR("The text goes into the script as it is. Use tabs for indentation inside blocks."));
	code_dialog->add_child(code_edit);

	new_dialog = memnew(ConfirmationDialog);
	new_dialog->set_ok_button_text(TTR("Create"));
	new_dialog->set_hide_on_ok(false);
	new_dialog->connect("confirmed", callable_mp(this, &GraphScriptView::_new_confirmed));
	add_child(new_dialog);

	VBoxContainer *new_box = memnew(VBoxContainer);
	new_dialog->add_child(new_box);
	new_info_label = memnew(Label);
	new_info_label->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	new_info_label->set_custom_minimum_size(Size2(440, 0) * EDSCALE);
	new_box->add_child(new_info_label);
	GridContainer *new_grid = memnew(GridContainer);
	new_grid->set_columns(2);
	new_box->add_child(new_grid);

	Label *new_name_label = memnew(Label);
	new_name_label->set_text(TTR("Name:"));
	new_grid->add_child(new_name_label);
	new_name_edit = memnew(LineEdit);
	new_name_edit->set_custom_minimum_size(Size2(320, 0) * EDSCALE);
	new_name_edit->set_h_size_flags(SIZE_EXPAND_FILL);
	new_grid->add_child(new_name_edit);
	new_dialog->register_text_enter(new_name_edit);

	new_parameters_label = memnew(Label);
	new_parameters_label->set_text(TTR("Parameters:"));
	new_grid->add_child(new_parameters_label);
	new_parameters_edit = memnew(LineEdit);
	new_parameters_edit->set_placeholder(TTR("optional, for example delta: float"));
	new_grid->add_child(new_parameters_edit);
	new_dialog->register_text_enter(new_parameters_edit);

	new_type_label = memnew(Label);
	new_grid->add_child(new_type_label);
	new_type_edit = memnew(LineEdit);
	new_grid->add_child(new_type_edit);
	new_dialog->register_text_enter(new_type_edit);

	new_value_label = memnew(Label);
	new_value_label->set_text(TTR("Initial value:"));
	new_grid->add_child(new_value_label);
	new_value_edit = memnew(LineEdit);
	new_value_edit->set_placeholder(TTR("optional, for example 1.5"));
	new_grid->add_child(new_value_edit);
	new_dialog->register_text_enter(new_value_edit);

	new_export_check = memnew(CheckBox);
	new_export_check->set_text(TTR("Show in the Inspector (@export)"));
	new_box->add_child(new_export_check);

	new_error_label = memnew(Label);
	new_error_label->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	new_error_label->set_custom_minimum_size(Size2(440, 0) * EDSCALE);
	new_error_label->add_theme_color_override(SceneStringName(font_color), Color(1.0, 0.55, 0.45));
	new_box->add_child(new_error_label);

	refresh_timer = memnew(Timer);
	refresh_timer->set_one_shot(true);
	refresh_timer->set_wait_time(0.5);
	refresh_timer->connect("timeout", callable_mp(this, &GraphScriptView::_refresh_timeout));
	add_child(refresh_timer);
}
