/**************************************************************************/
/*  graph_panels.cpp                                                      */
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

#include "graph_panels.h"

#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/os/keyboard.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/button.h"
#include "scene/gui/label.h"
#include "scene/gui/line_edit.h"
#include "scene/gui/panel_container.h"
#include "scene/gui/texture_rect.h"

///////////////////////////////////////
// GraphFloatingPanel
///////////////////////////////////////

void GraphFloatingPanel::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_title", "title"), &GraphFloatingPanel::set_title);
	ClassDB::bind_method(D_METHOD("get_title"), &GraphFloatingPanel::get_title);
	ClassDB::bind_method(D_METHOD("set_title_icon", "icon"), &GraphFloatingPanel::set_title_icon);
	ClassDB::bind_method(D_METHOD("set_content", "content"), &GraphFloatingPanel::set_content);
	ClassDB::bind_method(D_METHOD("get_content"), &GraphFloatingPanel::get_content);
	ClassDB::bind_method(D_METHOD("set_default_layout", "edge_offset", "size", "right", "bottom"), &GraphFloatingPanel::set_default_layout);
	ClassDB::bind_method(D_METHOD("set_collapsed", "collapsed"), &GraphFloatingPanel::set_collapsed);
	ClassDB::bind_method(D_METHOD("is_collapsed"), &GraphFloatingPanel::is_collapsed);
	ClassDB::bind_method(D_METHOD("get_state"), &GraphFloatingPanel::get_state);
	ClassDB::bind_method(D_METHOD("set_state", "state"), &GraphFloatingPanel::set_state);
	ClassDB::bind_method(D_METHOD("fit_in_parent"), &GraphFloatingPanel::fit_in_parent);

	ADD_SIGNAL(MethodInfo("layout_changed"));
	ADD_SIGNAL(MethodInfo("close_requested"));
}

Control *GraphFloatingPanel::_get_parent_control() const {
	return Object::cast_to<Control>(get_parent());
}

void GraphFloatingPanel::_parent_resized() {
	_update_layout();
}

void GraphFloatingPanel::_update_layout() {
	Control *parent = _get_parent_control();
	if (!parent) {
		return;
	}
	const Size2 parent_size = parent->get_size();

	Size2 min_size = Size2(160, 28) * EDSCALE;
	Size2 panel_size = stored_size;
	if (collapsed) {
		panel_size.y = title_bar->get_combined_minimum_size().y + background->get_combined_minimum_size().y - content_box->get_combined_minimum_size().y;
		panel_size.y = MAX(panel_size.y, min_size.y);
	} else {
		min_size.y = 90 * EDSCALE;
		panel_size.y = MAX(panel_size.y, min_size.y);
	}
	panel_size.x = MAX(panel_size.x, min_size.x);
	panel_size = panel_size.min(parent_size.max(min_size));

	Vector2 pos;
	pos.x = anchored_right ? parent_size.x - panel_size.x - edge_offset.x : edge_offset.x;
	pos.y = anchored_bottom ? parent_size.y - panel_size.y - edge_offset.y : edge_offset.y;
	pos.x = CLAMP(pos.x, 0.0f, MAX(0.0f, parent_size.x - panel_size.x));
	pos.y = CLAMP(pos.y, 0.0f, MAX(0.0f, parent_size.y - panel_size.y));

	set_position(pos);
	set_size(panel_size);
}

void GraphFloatingPanel::_store_layout() {
	Control *parent = _get_parent_control();
	if (!parent) {
		return;
	}
	const Size2 parent_size = parent->get_size();
	const Vector2 pos = get_position();
	const Size2 panel_size = get_size();

	if (!collapsed) {
		stored_size = panel_size;
	} else {
		stored_size.x = panel_size.x;
	}
	anchored_right = pos.x + panel_size.x * 0.5f > parent_size.x * 0.5f;
	anchored_bottom = pos.y + panel_size.y * 0.5f > parent_size.y * 0.5f;
	edge_offset.x = anchored_right ? parent_size.x - pos.x - panel_size.x : pos.x;
	edge_offset.y = anchored_bottom ? parent_size.y - pos.y - panel_size.y : pos.y;
	edge_offset = edge_offset.max(Vector2());
	emit_signal(SNAME("layout_changed"));
}

Vector2 GraphFloatingPanel::_get_parent_mouse_position(const Ref<InputEventMouse> &p_event) const {
	// Taken from the event, so it is right even for events that did not come from the real mouse.
	Control *parent = _get_parent_control();
	return parent->get_global_transform_with_canvas().affine_inverse().xform(p_event->get_global_position());
}

void GraphFloatingPanel::_title_gui_input(const Ref<InputEvent> &p_event) {
	Control *parent = _get_parent_control();
	if (!parent) {
		return;
	}

	Ref<InputEventMouseButton> mb = p_event;
	if (mb.is_valid() && mb->get_button_index() == MouseButton::LEFT) {
		if (mb->is_pressed()) {
			if (mb->is_double_click()) {
				_toggle_collapsed();
				drag_mode = DRAG_NONE;
				return;
			}
			drag_mode = DRAG_MOVE;
			drag_start_mouse = _get_parent_mouse_position(mb);
			drag_start_position = get_position();
			move_to_front();
		} else if (drag_mode == DRAG_MOVE) {
			drag_mode = DRAG_NONE;
			_store_layout();
		}
		return;
	}

	Ref<InputEventMouseMotion> mm = p_event;
	if (mm.is_valid() && drag_mode == DRAG_MOVE) {
		const Vector2 delta = _get_parent_mouse_position(mm) - drag_start_mouse;
		Vector2 pos = drag_start_position + delta;
		const Size2 parent_size = parent->get_size();
		pos.x = CLAMP(pos.x, 0.0f, MAX(0.0f, parent_size.x - get_size().x));
		pos.y = CLAMP(pos.y, 0.0f, MAX(0.0f, parent_size.y - get_size().y));
		set_position(pos);
	}
}

void GraphFloatingPanel::_grip_gui_input(const Ref<InputEvent> &p_event) {
	Control *parent = _get_parent_control();
	if (!parent || collapsed) {
		return;
	}

	Ref<InputEventMouseButton> mb = p_event;
	if (mb.is_valid() && mb->get_button_index() == MouseButton::LEFT) {
		if (mb->is_pressed()) {
			drag_mode = DRAG_RESIZE;
			drag_start_mouse = _get_parent_mouse_position(mb);
			drag_start_size = get_size();
			move_to_front();
		} else if (drag_mode == DRAG_RESIZE) {
			drag_mode = DRAG_NONE;
			_store_layout();
		}
		return;
	}

	Ref<InputEventMouseMotion> mm = p_event;
	if (mm.is_valid() && drag_mode == DRAG_RESIZE) {
		const Vector2 delta = _get_parent_mouse_position(mm) - drag_start_mouse;
		const Size2 parent_size = parent->get_size();
		Size2 new_size = drag_start_size + delta;
		new_size = new_size.max(Size2(160, 90) * EDSCALE);
		new_size.x = MIN(new_size.x, parent_size.x - get_position().x);
		new_size.y = MIN(new_size.y, parent_size.y - get_position().y);
		set_size(new_size);
	}
}

void GraphFloatingPanel::_toggle_collapsed() {
	set_collapsed(!collapsed);
}

void GraphFloatingPanel::_close_pressed() {
	hide();
	emit_signal(SNAME("close_requested"));
	emit_signal(SNAME("layout_changed"));
}

void GraphFloatingPanel::_update_icons() {
	if (!is_inside_tree()) {
		return;
	}
	collapse_button->set_button_icon(get_editor_theme_icon(collapsed ? SNAME("GuiTreeArrowRight") : SNAME("GuiTreeArrowDown")));
	close_button->set_button_icon(get_editor_theme_icon(SNAME("Close")));
}

void GraphFloatingPanel::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			Control *parent = _get_parent_control();
			if (parent) {
				parent->connect(SceneStringName(resized), callable_mp(this, &GraphFloatingPanel::_parent_resized));
			}
			_update_layout();
		} break;

		case NOTIFICATION_EXIT_TREE: {
			Control *parent = _get_parent_control();
			if (parent && parent->is_connected(SceneStringName(resized), callable_mp(this, &GraphFloatingPanel::_parent_resized))) {
				parent->disconnect(SceneStringName(resized), callable_mp(this, &GraphFloatingPanel::_parent_resized));
			}
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_visible_in_tree()) {
				_update_layout();
			}
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			background->add_theme_style_override(SceneStringName(panel), get_theme_stylebox(SceneStringName(panel), SNAME("PopupPanel")));
			_update_icons();
		} break;
	}
}

void GraphFloatingPanel::set_title(const String &p_title) {
	title_label->set_text(p_title);
}

String GraphFloatingPanel::get_title() const {
	return title_label->get_text();
}

void GraphFloatingPanel::set_title_icon(const Ref<Texture2D> &p_icon) {
	title_icon->set_texture(p_icon);
	title_icon->set_visible(p_icon.is_valid());
}

void GraphFloatingPanel::set_content(Control *p_content) {
	ERR_FAIL_NULL(p_content);
	p_content->set_v_size_flags(SIZE_EXPAND_FILL);
	p_content->set_h_size_flags(SIZE_EXPAND_FILL);
	body->add_child(p_content);
}

Control *GraphFloatingPanel::get_content() const {
	return body->get_child_count() > 0 ? Object::cast_to<Control>(body->get_child(0)) : nullptr;
}

void GraphFloatingPanel::set_default_layout(const Vector2 &p_edge_offset, const Size2 &p_size, bool p_right, bool p_bottom) {
	edge_offset = p_edge_offset * EDSCALE;
	stored_size = p_size * EDSCALE;
	anchored_right = p_right;
	anchored_bottom = p_bottom;
	_update_layout();
}

void GraphFloatingPanel::set_collapsed(bool p_collapsed) {
	if (collapsed == p_collapsed) {
		return;
	}
	collapsed = p_collapsed;
	body->set_visible(!collapsed);
	resize_grip->set_visible(!collapsed);
	_update_icons();
	_update_layout();
	_store_layout();
}

Dictionary GraphFloatingPanel::get_state() const {
	Dictionary d;
	d["visible"] = is_visible();
	d["collapsed"] = collapsed;
	d["edge_offset"] = edge_offset / EDSCALE;
	d["size"] = stored_size / EDSCALE;
	d["right"] = anchored_right;
	d["bottom"] = anchored_bottom;
	return d;
}

void GraphFloatingPanel::set_state(const Dictionary &p_state) {
	if (p_state.has("edge_offset")) {
		edge_offset = Vector2(p_state["edge_offset"]) * EDSCALE;
	}
	if (p_state.has("size")) {
		stored_size = Size2(p_state["size"]) * EDSCALE;
	}
	anchored_right = p_state.get("right", anchored_right);
	anchored_bottom = p_state.get("bottom", anchored_bottom);
	if (p_state.has("visible")) {
		set_visible(p_state["visible"]);
	}
	_update_layout();
	set_collapsed(p_state.get("collapsed", false));
}

void GraphFloatingPanel::fit_in_parent() {
	_update_layout();
}

GraphFloatingPanel::GraphFloatingPanel() {
	set_mouse_filter(MOUSE_FILTER_STOP);
	set_clip_contents(true);

	background = memnew(PanelContainer);
	background->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	background->set_mouse_filter(MOUSE_FILTER_PASS);
	add_child(background);

	content_box = memnew(VBoxContainer);
	background->add_child(content_box);

	title_bar = memnew(HBoxContainer);
	title_bar->set_mouse_filter(MOUSE_FILTER_STOP);
	title_bar->set_default_cursor_shape(CURSOR_MOVE);
	title_bar->connect(SceneStringName(gui_input), callable_mp(this, &GraphFloatingPanel::_title_gui_input));
	content_box->add_child(title_bar);

	title_icon = memnew(TextureRect);
	title_icon->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
	title_icon->set_mouse_filter(MOUSE_FILTER_IGNORE);
	title_icon->hide();
	title_bar->add_child(title_icon);

	title_label = memnew(Label);
	title_label->set_h_size_flags(SIZE_EXPAND_FILL);
	title_label->set_clip_text(true);
	title_label->set_text_overrun_behavior(TextServer::OVERRUN_TRIM_ELLIPSIS);
	title_label->set_mouse_filter(MOUSE_FILTER_IGNORE);
	title_bar->add_child(title_label);

	collapse_button = memnew(Button);
	collapse_button->set_theme_type_variation(SceneStringName(FlatButton));
	collapse_button->set_tooltip_text(TTRC("Fold or unfold the panel"));
	collapse_button->set_focus_mode(FOCUS_NONE);
	collapse_button->connect(SceneStringName(pressed), callable_mp(this, &GraphFloatingPanel::_toggle_collapsed));
	title_bar->add_child(collapse_button);

	close_button = memnew(Button);
	close_button->set_theme_type_variation(SceneStringName(FlatButton));
	close_button->set_tooltip_text(TTRC("Hide the panel"));
	close_button->set_focus_mode(FOCUS_NONE);
	close_button->connect(SceneStringName(pressed), callable_mp(this, &GraphFloatingPanel::_close_pressed));
	title_bar->add_child(close_button);

	body = memnew(VBoxContainer);
	body->set_v_size_flags(SIZE_EXPAND_FILL);
	content_box->add_child(body);

	resize_grip = memnew(Control);
	resize_grip->set_custom_minimum_size(Size2(14, 14) * EDSCALE);
	resize_grip->set_anchors_and_offsets_preset(PRESET_BOTTOM_RIGHT, PRESET_MODE_MINSIZE);
	resize_grip->set_default_cursor_shape(CURSOR_FDIAGSIZE);
	resize_grip->set_mouse_filter(MOUSE_FILTER_STOP);
	resize_grip->connect(SceneStringName(gui_input), callable_mp(this, &GraphFloatingPanel::_grip_gui_input));
	resize_grip->connect(SceneStringName(draw), callable_mp(this, &GraphFloatingPanel::_draw_grip));
	add_child(resize_grip);
}

void GraphFloatingPanel::_draw_grip() {
	// Two diagonal lines in the corner, the usual sign for a resize handle.
	const Size2 size = resize_grip->get_size();
	const Color color = get_theme_color(SNAME("font_color"), SNAME("Label")) * Color(1, 1, 1, 0.6);
	const float width = MAX(1.0f, EDSCALE);
	for (int i = 1; i <= 2; i++) {
		const float step = i * 5.0f * EDSCALE;
		resize_grip->draw_line(Vector2(size.x - 2 * EDSCALE, size.y - step), Vector2(size.x - step, size.y - 2 * EDSCALE), color, width);
	}
}

///////////////////////////////////////
// GraphBlackboard
///////////////////////////////////////

void GraphBlackboard::_bind_methods() {
	ClassDB::bind_static_method("GraphBlackboard", D_METHOD("get_drag_type"), &GraphBlackboard::get_drag_type);
	ClassDB::bind_method(D_METHOD("clear"), &GraphBlackboard::clear);
	ClassDB::bind_method(D_METHOD("add_section", "section", "title", "can_add"), &GraphBlackboard::add_section, DEFVAL(true));
	ClassDB::bind_method(D_METHOD("add_entry", "section", "id", "name", "icon", "tooltip", "renamable", "removable"), &GraphBlackboard::add_entry, DEFVAL(String()), DEFVAL(true), DEFVAL(true));
	ClassDB::bind_method(D_METHOD("select_entry", "section", "id"), &GraphBlackboard::select_entry);
	ClassDB::bind_method(D_METHOD("finish_update"), &GraphBlackboard::finish_update);

	ADD_SIGNAL(MethodInfo("entry_selected", PropertyInfo(Variant::STRING_NAME, "section"), PropertyInfo(Variant::INT, "id")));
	ADD_SIGNAL(MethodInfo("entry_activated", PropertyInfo(Variant::STRING_NAME, "section"), PropertyInfo(Variant::INT, "id")));
	ADD_SIGNAL(MethodInfo("entry_renamed", PropertyInfo(Variant::STRING_NAME, "section"), PropertyInfo(Variant::INT, "id"), PropertyInfo(Variant::STRING, "new_name")));
	ADD_SIGNAL(MethodInfo("entry_remove_requested", PropertyInfo(Variant::STRING_NAME, "section"), PropertyInfo(Variant::INT, "id")));
	ADD_SIGNAL(MethodInfo("add_requested", PropertyInfo(Variant::STRING_NAME, "section")));
}

void GraphBlackboard::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_THEME_CHANGED: {
			filter->set_right_icon(get_editor_theme_icon(SNAME("Search")));
		} break;
	}
}

void GraphBlackboard::_item_selected() {
	if (updating) {
		return;
	}
	TreeItem *item = tree->get_selected();
	if (!item || !item->has_meta("id")) {
		return;
	}
	emit_signal(SNAME("entry_selected"), item->get_meta("section"), item->get_meta("id"));
}

void GraphBlackboard::_item_activated() {
	TreeItem *item = tree->get_selected();
	if (!item || !item->has_meta("id")) {
		return;
	}
	if (item->get_meta("renamable", false)) {
		item->set_editable(0, true);
		tree->edit_selected(true);
	} else {
		emit_signal(SNAME("entry_activated"), item->get_meta("section"), item->get_meta("id"));
	}
}

void GraphBlackboard::_item_edited() {
	TreeItem *item = tree->get_edited();
	if (!item || !item->has_meta("id")) {
		return;
	}
	item->set_editable(0, false);
	const String old_name = item->get_meta("name");
	const String new_name = item->get_text(0).strip_edges();
	// The owner decides which name is valid and rebuilds the list.
	item->set_text(0, old_name);
	if (new_name.is_empty() || new_name == old_name) {
		return;
	}
	emit_signal(SNAME("entry_renamed"), item->get_meta("section"), item->get_meta("id"), new_name);
}

void GraphBlackboard::_button_clicked(TreeItem *p_item, int p_column, int p_id, int p_mouse_button) {
	if (p_mouse_button != (int)MouseButton::LEFT || !p_item) {
		return;
	}
	if (p_item->has_meta("id")) {
		emit_signal(SNAME("entry_remove_requested"), p_item->get_meta("section"), p_item->get_meta("id"));
	} else {
		emit_signal(SNAME("add_requested"), p_item->get_meta("section"));
	}
}

void GraphBlackboard::_tree_gui_input(const Ref<InputEvent> &p_event) {
	Ref<InputEventKey> k = p_event;
	if (k.is_null() || !k->is_pressed() || k->is_echo()) {
		return;
	}
	TreeItem *item = tree->get_selected();
	if (!item || !item->has_meta("id")) {
		return;
	}
	if (k->get_keycode() == Key::KEY_DELETE && item->get_meta("removable", false)) {
		emit_signal(SNAME("entry_remove_requested"), item->get_meta("section"), item->get_meta("id"));
		accept_event();
	} else if (k->get_keycode() == Key::F2 && item->get_meta("renamable", false)) {
		_item_activated();
		accept_event();
	}
}

Variant GraphBlackboard::_get_drag_data(const Point2 &p_point) {
	TreeItem *item = tree->get_item_at_position(p_point);
	if (!item || !item->has_meta("id")) {
		return Variant();
	}
	Dictionary d;
	d["type"] = get_drag_type();
	d["section"] = item->get_meta("section");
	d["id"] = item->get_meta("id");
	d["name"] = item->get_meta("name");

	Label *preview = memnew(Label);
	preview->set_text(item->get_meta("name"));
	tree->set_drag_preview(preview);
	return d;
}

void GraphBlackboard::_filter_changed(const String &p_text) {
	for (const KeyValue<StringName, TreeItem *> &section : sections) {
		for (TreeItem *item = section.value->get_first_child(); item; item = item->get_next()) {
			item->set_visible(p_text.is_empty() || String(item->get_meta("name")).containsn(p_text));
		}
	}
}

void GraphBlackboard::_update_empty_label() {
	bool any = false;
	for (const KeyValue<StringName, TreeItem *> &section : sections) {
		if (section.value->get_first_child()) {
			any = true;
			break;
		}
	}
	empty_label->set_visible(!any);
}

void GraphBlackboard::clear() {
	updating = true;
	tree->clear();
	tree->create_item();
	sections.clear();
	section_order.clear();
	updating = false;
}

void GraphBlackboard::add_section(const StringName &p_section, const String &p_title, bool p_can_add) {
	ERR_FAIL_COND(sections.has(p_section));
	TreeItem *item = tree->create_item(tree->get_root());
	item->set_text(0, p_title);
	item->set_selectable(0, false);
	item->set_selectable(1, false);
	item->set_custom_font(0, get_theme_font(SNAME("bold"), SNAME("EditorFonts")));
	item->set_meta("section", p_section);
	if (p_can_add) {
		item->add_button(1, get_editor_theme_icon(SNAME("Add")), 0, false, TTR("Add"));
	}
	sections[p_section] = item;
}

void GraphBlackboard::add_entry(const StringName &p_section, int p_id, const String &p_name, const Ref<Texture2D> &p_icon, const String &p_tooltip, bool p_renamable, bool p_removable) {
	HashMap<StringName, TreeItem *>::Iterator it = sections.find(p_section);
	ERR_FAIL_COND(!it);
	TreeItem *item = tree->create_item(it->value);
	item->set_text(0, p_name);
	item->set_icon(0, p_icon);
	item->set_tooltip_text(0, p_tooltip);
	item->set_meta("section", p_section);
	item->set_meta("id", p_id);
	item->set_meta("name", p_name);
	item->set_meta("renamable", p_renamable);
	item->set_meta("removable", p_removable);
	if (p_removable) {
		item->add_button(1, get_editor_theme_icon(SNAME("Remove")), 0, false, TTR("Remove"));
	}
}

void GraphBlackboard::select_entry(const StringName &p_section, int p_id) {
	HashMap<StringName, TreeItem *>::Iterator it = sections.find(p_section);
	if (!it) {
		return;
	}
	updating = true;
	for (TreeItem *item = it->value->get_first_child(); item; item = item->get_next()) {
		if (int(item->get_meta("id")) == p_id) {
			item->select(0);
			break;
		}
	}
	updating = false;
}

void GraphBlackboard::finish_update() {
	_filter_changed(filter->get_text());
	_update_empty_label();
}

GraphBlackboard::GraphBlackboard() {
	filter = memnew(LineEdit);
	filter->set_placeholder(TTRC("Filter"));
	filter->set_clear_button_enabled(true);
	filter->connect(SceneStringName(text_changed), callable_mp(this, &GraphBlackboard::_filter_changed));
	add_child(filter);

	tree = memnew(Tree);
	tree->set_columns(2);
	tree->set_column_expand(0, true);
	tree->set_column_expand(1, false);
	tree->set_column_custom_minimum_width(1, 24 * EDSCALE);
	tree->set_hide_root(true);
	tree->set_hide_folding(true);
	tree->set_allow_reselect(true);
	tree->set_v_size_flags(SIZE_EXPAND_FILL);
	tree->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	tree->set_theme_type_variation("TreeSecondary");
	tree->set_drag_forwarding(callable_mp(this, &GraphBlackboard::_get_drag_data), Callable(), Callable());
	tree->connect(SceneStringName(item_selected), callable_mp(this, &GraphBlackboard::_item_selected));
	tree->connect("item_activated", callable_mp(this, &GraphBlackboard::_item_activated));
	tree->connect("item_edited", callable_mp(this, &GraphBlackboard::_item_edited));
	tree->connect("button_clicked", callable_mp(this, &GraphBlackboard::_button_clicked));
	tree->connect(SceneStringName(gui_input), callable_mp(this, &GraphBlackboard::_tree_gui_input));
	add_child(tree);
	tree->create_item();

	empty_label = memnew(Label);
	empty_label->set_text(TTRC("Nothing here yet. Use + to add a value."));
	empty_label->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	empty_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	empty_label->set_modulate(Color(1, 1, 1, 0.6));
	empty_label->hide();
	add_child(empty_label);
}

///////////////////////////////////////
// GraphInspector
///////////////////////////////////////

void GraphInspector::_bind_methods() {
	ClassDB::bind_method(D_METHOD("edit", "object", "title", "icon", "name_label", "name"), &GraphInspector::edit, DEFVAL(String()), DEFVAL(String()));
	ClassDB::bind_method(D_METHOD("clear", "hint"), &GraphInspector::clear);
	ClassDB::bind_method(D_METHOD("get_edited_object"), &GraphInspector::get_edited_object);
	ClassDB::bind_method(D_METHOD("refresh"), &GraphInspector::refresh);

	ADD_SIGNAL(MethodInfo("name_changed", PropertyInfo(Variant::STRING, "name")));
	ADD_SIGNAL(MethodInfo("property_edited", PropertyInfo(Variant::STRING, "property")));
}

void GraphInspector::_name_submitted(const String &p_text) {
	emit_signal(SNAME("name_changed"), p_text);
}

void GraphInspector::_name_focus_exited() {
	emit_signal(SNAME("name_changed"), name_edit->get_text());
}

void GraphInspector::_property_edited(const String &p_property) {
	emit_signal(SNAME("property_edited"), p_property);
}

void GraphInspector::edit(Object *p_object, const String &p_title, const Ref<Texture2D> &p_icon, const String &p_name_label, const String &p_name) {
	if (!p_object) {
		clear(String());
		return;
	}
	edited_id = p_object->get_instance_id();
	hint_label->hide();
	header->show();
	header_label->set_text(p_title);
	header_icon->set_texture(p_icon);
	header_icon->set_visible(p_icon.is_valid());

	name_row->set_visible(!p_name_label.is_empty());
	if (!p_name_label.is_empty()) {
		name_label->set_text(p_name_label);
		if (name_edit->get_text() != p_name) {
			name_edit->set_text(p_name);
		}
	}
	inspector->show();
	inspector->edit(p_object);
}

void GraphInspector::clear(const String &p_hint) {
	edited_id = ObjectID();
	inspector->edit(nullptr);
	inspector->hide();
	header->hide();
	name_row->hide();
	hint_label->set_text(p_hint);
	hint_label->set_visible(true);
}

Object *GraphInspector::get_edited_object() const {
	return edited_id.is_valid() ? ObjectDB::get_instance(edited_id) : nullptr;
}

void GraphInspector::refresh() {
	Object *obj = get_edited_object();
	if (obj) {
		inspector->edit(nullptr);
		inspector->edit(obj);
	}
}

GraphInspector::GraphInspector() {
	header = memnew(HBoxContainer);
	add_child(header);

	header_icon = memnew(TextureRect);
	header_icon->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
	header->add_child(header_icon);

	header_label = memnew(Label);
	header_label->set_h_size_flags(SIZE_EXPAND_FILL);
	header_label->set_clip_text(true);
	header_label->set_text_overrun_behavior(TextServer::OVERRUN_TRIM_ELLIPSIS);
	header->add_child(header_label);

	name_row = memnew(HBoxContainer);
	add_child(name_row);

	name_label = memnew(Label);
	name_row->add_child(name_label);

	name_edit = memnew(LineEdit);
	name_edit->set_h_size_flags(SIZE_EXPAND_FILL);
	name_edit->connect(SceneStringName(text_submitted), callable_mp(this, &GraphInspector::_name_submitted));
	name_edit->connect(SceneStringName(focus_exited), callable_mp(this, &GraphInspector::_name_focus_exited));
	name_row->add_child(name_edit);

	hint_label = memnew(Label);
	hint_label->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	hint_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	hint_label->set_modulate(Color(1, 1, 1, 0.6));
	add_child(hint_label);

	inspector = memnew(EditorInspector);
	inspector->set_v_size_flags(SIZE_EXPAND_FILL);
	inspector->set_use_doc_hints(true);
	inspector->set_hide_script(true);
	inspector->set_hide_metadata(true);
	inspector->set_mark_unsaved(false);
	inspector->connect("property_edited", callable_mp(this, &GraphInspector::_property_edited));
	add_child(inspector);

	clear(TTR("Select a node to see its properties."));
}
