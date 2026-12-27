/**************************************************************************/
/*  shader_graph_panels.h                                                 */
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

// Panels for graph editors: a floating, movable and resizable panel that sits on top of a
// graph, a blackboard that lists the values of a graph and an inspector for the selected
// node. None of them knows about VisualShader, so other graph editors can use them too.

#include "scene/gui/box_container.h"
#include "scene/gui/tree.h"

class Button;
class EditorInspector;
class Label;
class LineEdit;
class MenuButton;
class PanelContainer;
class TextureRect;

class ShaderGraphFloatingPanel : public Control {
	GDCLASS(ShaderGraphFloatingPanel, Control);

	enum DragMode {
		DRAG_NONE,
		DRAG_MOVE,
		DRAG_RESIZE,
	};

	PanelContainer *background = nullptr;
	HBoxContainer *title_bar = nullptr;
	TextureRect *title_icon = nullptr;
	Label *title_label = nullptr;
	Button *collapse_button = nullptr;
	Button *close_button = nullptr;
	Control *body = nullptr;
	Control *resize_grip = nullptr;
	VBoxContainer *content_box = nullptr;

	// Position and size are kept as distances to the nearest edges of the parent,
	// so a panel stays where the user put it when the graph is resized.
	Size2 stored_size = Size2(260, 300);
	Vector2 edge_offset = Vector2(10, 50);
	bool anchored_right = false;
	bool anchored_bottom = false;
	bool collapsed = false;

	DragMode drag_mode = DRAG_NONE;
	Vector2 drag_start_mouse;
	Vector2 drag_start_position;
	Size2 drag_start_size;

	Control *_get_parent_control() const;
	void _parent_resized();
	void _update_layout();
	void _store_layout();
	Vector2 _get_parent_mouse_position(const Ref<InputEventMouse> &p_event) const;
	void _title_gui_input(const Ref<InputEvent> &p_event);
	void _grip_gui_input(const Ref<InputEvent> &p_event);
	void _toggle_collapsed();
	void _close_pressed();
	void _update_icons();
	void _draw_grip();

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	void set_title(const String &p_title);
	String get_title() const;
	void set_title_icon(const Ref<Texture2D> &p_icon);

	// The panel takes ownership of the content, which fills the area below the title.
	void set_content(Control *p_content);
	Control *get_content() const;

	// Where the panel sits when it has no stored layout: the first two values are the
	// distances to the left or right and to the top or bottom edge.
	void set_default_layout(const Vector2 &p_edge_offset, const Size2 &p_size, bool p_right, bool p_bottom);

	void set_collapsed(bool p_collapsed);
	bool is_collapsed() const { return collapsed; }

	Dictionary get_state() const;
	void set_state(const Dictionary &p_state);

	// Brings the panel back inside the parent after the parent changed its size.
	void fit_in_parent();

	ShaderGraphFloatingPanel();
};

// A list of the named values of a graph, in sections (for example "Parameters"). It holds no
// graph data: the owner fills it and reacts to its signals, which keeps it usable for every
// kind of graph.
class ShaderGraphBlackboard : public VBoxContainer {
	GDCLASS(ShaderGraphBlackboard, VBoxContainer);

	Tree *tree = nullptr;
	HashMap<StringName, TreeItem *> sections;
	LineEdit *filter = nullptr;
	Label *empty_label = nullptr;

	struct SectionData {
		String title;
		bool can_add = true;
	};
	Vector<Pair<StringName, SectionData>> section_order;

	bool updating = false;

	void _item_selected();
	void _item_edited();
	void _item_activated();
	void _button_clicked(TreeItem *p_item, int p_column, int p_id, int p_mouse_button);
	void _tree_gui_input(const Ref<InputEvent> &p_event);
	Variant _get_drag_data(const Point2 &p_point);
	void _filter_changed(const String &p_text);
	void _update_empty_label();

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	// The type name of the dictionary a drag from the list carries. It holds the keys
	// "section", "id" and "name".
	static String get_drag_type() { return "shader_graph_blackboard_entry"; }

	void clear();
	void add_section(const StringName &p_section, const String &p_title, bool p_can_add = true);
	void add_entry(const StringName &p_section, int p_id, const String &p_name, const Ref<Texture2D> &p_icon, const String &p_tooltip = String(), bool p_renamable = true, bool p_removable = true);
	// Marks one entry as selected without sending a signal.
	void select_entry(const StringName &p_section, int p_id);
	// Call after a series of add_section and add_entry calls.
	void finish_update();

	ShaderGraphBlackboard();
};

// Shows the properties of one object, for example the selected graph node, with a header that
// names it.
class ShaderGraphInspector : public VBoxContainer {
	GDCLASS(ShaderGraphInspector, VBoxContainer);

	HBoxContainer *header = nullptr;
	TextureRect *header_icon = nullptr;
	Label *header_label = nullptr;
	Label *hint_label = nullptr;
	HBoxContainer *name_row = nullptr;
	Label *name_label = nullptr;
	LineEdit *name_edit = nullptr;
	EditorInspector *inspector = nullptr;
	ObjectID edited_id;

	void _name_submitted(const String &p_text);
	void _name_focus_exited();
	void _property_edited(const String &p_property);

protected:
	static void _bind_methods();

public:
	// p_name_label: if not empty, a line edit with this label is shown and sends name_changed.
	void edit(Object *p_object, const String &p_title, const Ref<Texture2D> &p_icon, const String &p_name_label = String(), const String &p_name = String());
	void clear(const String &p_hint);
	Object *get_edited_object() const;
	EditorInspector *get_inspector() const { return inspector; }
	void refresh();

	ShaderGraphInspector();
};
