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

#include "../graph_script_nodes.h"
#include "../graph_script_reader.h"
#include "graph_script_add_dialog.h"

#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "editor/editor_interface.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/gui/editor_toaster.h"
#include "editor/script/script_editor_base.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/button.h"
#include "scene/gui/dialogs.h"
#include "scene/gui/graph_edit.h"
#include "scene/gui/graph_node.h"
#include "scene/gui/item_list.h"
#include "scene/gui/label.h"
#include "scene/gui/option_button.h"
#include "scene/gui/separator.h"
#include "scene/gui/split_container.h"
#include "scene/gui/text_edit.h"
#include "scene/main/timer.h"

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
	selected_node = -1;
	_update_buttons();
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
		gn->set_meta("gs_id", node.id);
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
	add_button->set_disabled(_get_current_function() == nullptr);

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
	attached_editor = new_id;
	if (p_edit) {
		p_edit->connect("text_changed", callable_mp(this, &GraphScriptView::_text_changed));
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
	String current;
	if (!_prepare_edit(current)) {
		return;
	}
	// Names are "n<id>". Look the function up again: _prepare_edit may have rebuilt the graph.
	func = _get_current_function();
	if (!func) {
		return;
	}
	const int from_id = String(p_from).substr(1).to_int();
	const int to_id = String(p_to).substr(1).to_int();
	GraphScriptChange change;
	String new_source;
	String error;
	if (!GraphScriptEdit::plan_connect(current, *func, from_id, p_from_port, to_id, p_to_port, change, error) || !GraphScriptEdit::check_change(current, change, new_source, error)) {
		_fail(error);
		return;
	}
	_apply_change(change, new_source);
}

void GraphScriptView::_disconnection_request(const StringName &p_from, int p_from_port, const StringName &p_to, int p_to_port) {
	_fail(TTR("To change or remove a value, use Edit Code or connect another value to the input."));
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
	GraphScriptChange change;
	String new_source;
	String error;

	bool planned = false;
	if (node && node->kind == GraphScriptNode::KIND_VALUE) {
		_fail(TTR("Select a statement (or nothing, to add at the start of the function)."));
		return;
	}
	if (node && node->kind == GraphScriptNode::KIND_STATEMENT) {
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
	Vector<GraphScriptNodeEntry> entries = GraphScriptNodes::get_builtin_entries();
	GraphScriptNodes::collect_project(script_path, source_text, entries);
	add_dialog->popup_entries(entries);
}

void GraphScriptView::_add_picked(const String &p_code, bool p_custom) {
	if (p_custom) {
		dialog_mode = DIALOG_INSERT;
		code_dialog->set_title(TTR("Add Code"));
		code_edit->set_text(String());
		code_dialog->popup_centered(Size2(560, 260) * EDSCALE);
		code_edit->grab_focus();
		return;
	}
	_insert_code(p_code);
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

	const String previous_function = function_picker->get_selected() >= 0 ? function_picker->get_item_text(function_picker->get_selected()) : String();

	source_text = source;
	source_lines = source.split("\n", true);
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
	_reload();
}

void GraphScriptView::_notification(int p_what) {
	switch (p_what) {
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
	reload_button->set_tooltip_text(TTR("Read the script again"));
	reload_button->connect(SceneStringName(pressed), callable_mp(this, &GraphScriptView::_reload));
	toolbar->add_child(reload_button);

	code_button = memnew(Button);
	code_button->set_text(TTR("Show in Code"));
	code_button->set_tooltip_text(TTR("Open the script editor at the selected node's line"));
	code_button->set_disabled(true);
	code_button->connect(SceneStringName(pressed), callable_mp(this, &GraphScriptView::_show_in_code));
	toolbar->add_child(code_button);

	toolbar->add_child(memnew(VSeparator));

	add_button = memnew(Button);
	add_button->set_text(TTR("Add..."));
	add_button->set_tooltip_text(TTR("Add a statement after the selected statement (or at the start of the function). Your own functions are listed too."));
	add_button->set_disabled(true);
	add_button->connect(SceneStringName(pressed), callable_mp(this, &GraphScriptView::_add_pressed));
	toolbar->add_child(add_button);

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
	member_list->set_custom_minimum_size(Size2(160, 0) * EDSCALE);
	member_list->set_tooltip_text(TTR("Variables, signals, constants, enums and inner classes. Double-click to jump to the declaration."));
	member_list->connect("item_activated", callable_mp(this, &GraphScriptView::_member_activated));
	split->add_child(member_list);

	graph = memnew(GraphEdit);
	graph->set_h_size_flags(SIZE_EXPAND_FILL);
	graph->set_right_disconnects(false);
	graph->connect("node_selected", callable_mp(this, &GraphScriptView::_node_selected));
	graph->connect("node_deselected", callable_mp(this, &GraphScriptView::_node_deselected));
	graph->connect("connection_request", callable_mp(this, &GraphScriptView::_connection_request));
	graph->connect("disconnection_request", callable_mp(this, &GraphScriptView::_disconnection_request));
	graph->connect("delete_nodes_request", callable_mp(this, &GraphScriptView::_delete_nodes_request));
	split->add_child(graph);

	status_label = memnew(Label);
	status_label->set_text_overrun_behavior(TextServer::OVERRUN_TRIM_ELLIPSIS);
	add_child(status_label);

	add_dialog = memnew(GraphScriptAddDialog);
	add_dialog->set_picked_callback(callable_mp(this, &GraphScriptView::_add_picked));
	add_child(add_dialog);

	code_dialog = memnew(ConfirmationDialog);
	code_dialog->set_ok_button_text(TTR("Apply"));
	code_dialog->connect("confirmed", callable_mp(this, &GraphScriptView::_code_dialog_confirmed));
	add_child(code_dialog);

	code_edit = memnew(TextEdit);
	code_edit->set_custom_minimum_size(Size2(520, 200) * EDSCALE);
	code_edit->set_tooltip_text(TTR("The text goes into the script as it is. Use tabs for indentation inside blocks."));
	code_dialog->add_child(code_edit);

	refresh_timer = memnew(Timer);
	refresh_timer->set_one_shot(true);
	refresh_timer->set_wait_time(0.5);
	refresh_timer->connect("timeout", callable_mp(this, &GraphScriptView::_refresh_timeout));
	add_child(refresh_timer);
}
