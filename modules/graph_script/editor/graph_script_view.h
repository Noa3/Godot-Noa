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

#include "../graph_script_edit.h"
#include "../graph_script_model.h"
#include "../graph_script_nodes.h"

#include "core/math/vector2i.h"
#include "core/variant/dictionary.h"
#include "scene/gui/box_container.h"

#include "modules/modules_enabled.gen.h"

class Button;
class CodeEdit;
class CheckBox;
class ConfirmationDialog;
class GraphScriptAddDialog;
class GraphSearchPopup;
class GraphEdit;
class GraphNode;
class GridContainer;
class ItemList;
class Label;
class LineEdit;
class MenuButton;
class OptionButton;
class TextEdit;
class Timer;

// Shows one GDScript file as graphs, one graph per function, and edits it.
//
// The script text stays the only source. The view reads the open script editor's text
// (including unsaved changes) and follows it while you type. Every edit made in the graph
// is checked first (see GraphScriptEdit) and then applied to the script editor's text, so
// undo and redo of the script editor work and nothing is written to disk until you save.
// Code that has no matching node is shown as a code block.
class GraphScriptView : public VBoxContainer {
	GDCLASS(GraphScriptView, VBoxContainer);

	String script_path;
	GraphScriptResult result;
	Vector<String> source_lines;
	String source_text; // The text the graph was built from (line breaks are "\n").
	int selected_line = -1;
	int selected_column = -1;
	int selected_node = -1;
	ObjectID attached_editor;
	Dictionary layout_data; // Saved node positions of this script (see GraphScriptLayout).
	// A value wire the user picked up at its input end. What happens depends on where it is
	// dropped: on another input it moves there, on empty space it is taken away.
	struct PendingDisconnect {
		int from_node = -1;
		int from_port = -1;
		int to_node = -1;
		int to_port = -1;
	} pending;
	Vector2 last_mouse_position; // In graph coordinates, from the last mouse event.
	enum DialogMode {
		DIALOG_EDIT,
		DIALOG_INSERT,
	};
	DialogMode dialog_mode = DIALOG_EDIT;
	enum NewKind {
		NEW_FUNCTION,
		NEW_VARIABLE,
		NEW_SIGNAL,
		NEW_CONSTANT,
		NEW_PARAMETER, // For the function that is shown.
	};
	NewKind new_kind = NEW_FUNCTION;
	String select_after_reload; // Function to show after the next reload (a function just created).

	Label *path_label = nullptr;
	OptionButton *function_picker = nullptr;
	Button *reload_button = nullptr;
	Button *fit_button = nullptr;
	Button *layout_button = nullptr;
	bool fit_pending = false;
	Button *code_button = nullptr;
	ItemList *member_list = nullptr;
	GraphEdit *graph = nullptr;
	Label *status_label = nullptr;
	Button *edit_button = nullptr;
	Button *delete_button = nullptr;
	Button *undo_button = nullptr;
	Button *redo_button = nullptr;
	Button *add_button = nullptr;
	MenuButton *new_button = nullptr;
	CheckBox *fold_check = nullptr;
	// "New Function" / "New Variable" dialog. The rows that do not apply are hidden.
	ConfirmationDialog *new_dialog = nullptr;
	LineEdit *new_name_edit = nullptr;
	LineEdit *new_type_edit = nullptr; // Variable type or function return type.
	Label *new_type_label = nullptr;
	LineEdit *new_parameters_edit = nullptr;
	Label *new_parameters_label = nullptr;
	LineEdit *new_value_edit = nullptr;
	Label *new_value_label = nullptr;
	CheckBox *new_export_check = nullptr;
	Label *new_info_label = nullptr;
	Label *new_error_label = nullptr;
	GraphScriptAddDialog *add_dialog = nullptr;
#ifdef MODULE_VISUAL_SHADER_ENABLED
	// The quick search popup of the graph editors (from the visual shader module) is the Add
	// menu when it is built in; the dialog above is the fallback without it.
	GraphSearchPopup *search_popup = nullptr;
	Vector<GraphScriptNodeEntry> menu_entries; // What the popup was filled with; its ids index this.
	void _popup_chosen(int p_id);
#endif
	void _popup_add_menu(const Vector<GraphScriptNodeEntry> &p_entries, const String &p_title, const Point2i &p_screen_position);
	// Set when the Add menu was opened by pulling a wire into empty space: the node the wire
	// came from. Value wires insert a statement that uses the value, flow wires insert after
	// the statement.
	int add_from_node = -1;
	int add_from_port = -1; // The output of add_from_node a flow wire came from.
	bool add_from_flow = false;
	// Set when the menu was opened by pulling a wire out of an input: the input that gets the
	// chosen value.
	int add_to_node = -1;
	int add_to_port = -1;
	ConfirmationDialog *code_dialog = nullptr;
	TextEdit *code_edit = nullptr;
	Timer *refresh_timer = nullptr;

	static Color _port_color(const String &p_type, bool p_exec);
	static Color _header_color(const GraphScriptNode &p_node);

	void _reload();
	void _fill_functions();
	void _function_selected(int p_index);
	void _build_graph(int p_function);
	// Debugging: the node of the statement the game is stopped at, and breakpoint marks.
	int running_line = -1; // 1-based line the debugger stopped at in this script, -1 when running free.
	int running_node = -1;
	Button *breakpoint_button = nullptr;
	CodeEdit *_get_code_edit() const;
	void _decorate_node(GraphNode *p_node);
	void _update_running(bool p_reveal);
	void _set_execution(Ref<RefCounted> p_script, int p_line);
	void _clear_execution(Ref<RefCounted> p_script);
	void _toggle_breakpoint();
	void _breakpoint_toggled(int p_line);
	void _fit_graph(bool p_readable);
	void _clear_graph();
	void _node_selected(Node *p_node);
	void _node_deselected(Node *p_node);
	void _member_activated(int p_index);
	void _show_in_code();
	void _goto_line(int p_line, int p_column);

	// Editing.
	TextEdit *_find_text_edit() const;
	TextEdit *_ensure_text_edit();
	void _attach_editor(TextEdit *p_edit);
	void _text_changed();
	void _refresh_timeout();
	bool _prepare_edit(String &r_current);
	bool _apply_change(const GraphScriptChange &p_change, const String &p_new_source, bool p_reload = true);
	void _fail(const String &p_message);
	void _update_buttons();
	const GraphScriptFunction *_get_current_function() const;
	const GraphScriptNode *_get_selected_node() const;
	void _connection_request(const StringName &p_from, int p_from_port, const StringName &p_to, int p_to_port);
	void _disconnection_request(const StringName &p_from, int p_from_port, const StringName &p_to, int p_to_port);
	void _delete_nodes_request(const Array &p_nodes);
	void _delete_selected();
	void _inline_edited(const String &p_text, int p_node, int p_port);
	void _move_statement(int p_moved, int p_anchor, int p_port);
	void _connection_to_empty(const StringName &p_from, int p_from_port, const Vector2 &p_position);
	void _disconnect_value(const PendingDisconnect &p_picked);
	void _graph_input(const Ref<InputEvent> &p_event);
	void _finish_drag();
	void _drag_ended();
	void _save_layout();
	void _reset_layout();
	static Vector2 _graph_margin();
	void _fold_toggled(bool p_pressed);
	void _edit_code();
	void _code_dialog_confirmed();
	void _add_pressed();
	void _new_menu_pressed(int p_id);
	void _new_confirmed();
	void _add_picked(const String &p_code, bool p_custom);
	void _add_for_wire(int p_node, int p_port);
	void _connection_from_empty(const StringName &p_to, int p_to_port, const Vector2 &p_position);
	void _add_for_input(int p_node, int p_port);
	void _insert_code(const String &p_code);
	void _undo();
	void _redo();
	void _set_status(const String &p_text, bool p_error);

protected:
	void _notification(int p_what);

public:
	void show_script(const String &p_path);
	String get_script_path() const { return script_path; }

	GraphScriptView();
};
