/**************************************************************************/
/*  graph_search_popup.cpp                                                */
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

#include "graph_search_popup.h"

#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/os/keyboard.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/box_container.h"
#include "scene/gui/label.h"
#include "scene/gui/line_edit.h"
#include "scene/gui/margin_container.h"
#include "scene/gui/tree.h"
#include "servers/display/display_server.h"

void GraphSearchPopup::_bind_methods() {
	ClassDB::bind_method(D_METHOD("clear_entries"), &GraphSearchPopup::clear_entries);
	ClassDB::bind_method(D_METHOD("add_entry", "id", "name", "category", "description", "icon", "input_mask", "output_mask"), &GraphSearchPopup::add_entry, DEFVAL(String()), DEFVAL(Ref<Texture2D>()), DEFVAL(0), DEFVAL(0));
	ClassDB::bind_method(D_METHOD("set_type_filter", "required_input_mask", "required_output_mask"), &GraphSearchPopup::set_type_filter);
	ClassDB::bind_method(D_METHOD("set_header", "text"), &GraphSearchPopup::set_header);
	ClassDB::bind_method(D_METHOD("set_expanded_categories", "categories"), &GraphSearchPopup::set_expanded_categories);
	ClassDB::bind_method(D_METHOD("popup_at", "screen_position"), &GraphSearchPopup::popup_at);
	ClassDB::bind_method(D_METHOD("get_entry_count"), &GraphSearchPopup::get_entry_count);
	ClassDB::bind_method(D_METHOD("get_result_ids"), &GraphSearchPopup::get_result_ids);
	ClassDB::bind_method(D_METHOD("set_search_text", "text"), &GraphSearchPopup::set_search_text);
	BIND_CONSTANT(MASK_KNOWN);

	ADD_SIGNAL(MethodInfo("entry_chosen", PropertyInfo(Variant::INT, "id")));
	ADD_SIGNAL(MethodInfo("canceled"));
}

bool GraphSearchPopup::_passes_type_filter(const Entry &p_entry) const {
	if (required_input_mask != 0 && p_entry.input_mask != 0 && !(p_entry.input_mask & required_input_mask)) {
		return false;
	}
	if (required_output_mask != 0 && p_entry.output_mask != 0 && !(p_entry.output_mask & required_output_mask)) {
		return false;
	}
	return true;
}

int GraphSearchPopup::_score(const Entry &p_entry, const Vector<String> &p_tokens) {
	const String name = p_entry.name.to_lower();
	const String category = p_entry.category.to_lower();
	const String description = p_entry.description.to_lower();
	int total = 0;
	for (const String &token : p_tokens) {
		const int pos = name.find(token);
		if (name == token) {
			total += 200;
		} else if (pos == 0) {
			total += 100;
		} else if (pos > 0) {
			const char32_t before = name[pos - 1];
			total += (before == ' ' || before == '_' || before == '/' || before == '-') ? 60 : 30;
		} else if (category.contains(token)) {
			total += 10;
		} else if (description.contains(token)) {
			total += 3;
		} else {
			return -1;
		}
	}
	// Short names first among equals.
	return total * 100 - MIN(p_entry.name.length(), 99);
}

TreeItem *GraphSearchPopup::_first_selectable() const {
	for (TreeItem *item = results->get_root() ? results->get_root()->get_first_child() : nullptr; item; item = item->get_next_visible()) {
		if (item->is_selectable(0)) {
			return item;
		}
	}
	return nullptr;
}

void GraphSearchPopup::_rebuild() {
	results->clear();
	TreeItem *root = results->create_item();

	const Vector<String> tokens = search->get_text().strip_edges().to_lower().split(" ", false);
	int shown = 0;

	if (tokens.is_empty()) {
		HashMap<String, TreeItem *> folders;
		auto get_folder = [&](const String &p_path, bool p_collapsed) -> TreeItem * {
			TreeItem *parent = root;
			String current;
			const Vector<String> parts = p_path.split("/", false);
			for (const String &part : parts) {
				current = current.is_empty() ? part : current + "/" + part;
				HashMap<String, TreeItem *>::Iterator it = folders.find(current);
				if (!it) {
					TreeItem *folder = results->create_item(parent);
					folder->set_text(0, part);
					folder->set_collapsed(p_collapsed && !expanded_categories.has(current));
					folder->set_selectable(1, false);
					folders[current] = folder;
					parent = folder;
				} else {
					parent = it->value;
				}
			}
			return parent;
		};

		// The last picks come first, so repeated work is quick.
		for (int id : recent) {
			for (const Entry &e : entries) {
				if (e.id == id && _passes_type_filter(e)) {
					TreeItem *folder = get_folder(TTR("Recent"), false);
					TreeItem *item = results->create_item(folder);
					item->set_text(0, e.name);
					item->set_icon(0, e.icon);
					item->set_text(1, e.category);
					item->set_meta("id", e.id);
					item->set_meta("description", e.description);
					shown++;
					break;
				}
			}
		}

		for (const Entry &e : entries) {
			if (!_passes_type_filter(e)) {
				continue;
			}
			TreeItem *folder = get_folder(e.category.is_empty() ? TTR("Other") : e.category, true);
			TreeItem *item = results->create_item(folder);
			item->set_text(0, e.name);
			item->set_icon(0, e.icon);
			item->set_meta("id", e.id);
			item->set_meta("description", e.description);
			shown++;
		}
	} else {
		Vector<Match> matches;
		for (int i = 0; i < entries.size(); i++) {
			if (!_passes_type_filter(entries[i])) {
				continue;
			}
			const int score = _score(entries[i], tokens);
			if (score >= 0) {
				Match m;
				m.index = i;
				m.score = score;
				matches.push_back(m);
			}
		}
		matches.sort_custom<Comparator>();

		const int limit = 300;
		for (int i = 0; i < matches.size() && i < limit; i++) {
			const Entry &e = entries[matches[i].index];
			TreeItem *item = results->create_item(root);
			item->set_text(0, e.name);
			item->set_icon(0, e.icon);
			item->set_text(1, e.category);
			item->set_meta("id", e.id);
			item->set_meta("description", e.description);
			shown++;
		}
	}

	for (TreeItem *item = root->get_first_child(); item; item = item->get_next()) {
		item->set_selectable(1, false);
		if (item->get_first_child()) {
			item->set_custom_font(0, get_theme_font(SNAME("bold"), SNAME("EditorFonts")));
		} else {
			item->set_custom_color(1, get_theme_color(SNAME("font_disabled_color"), SNAME("Editor")));
		}
	}

	empty_label->set_visible(shown == 0);
	results->set_visible(shown != 0);

	TreeItem *first = _first_selectable();
	if (first) {
		first->select(0);
	} else {
		description->set_text(String());
	}
}

void GraphSearchPopup::_search_changed(const String &p_text) {
	_rebuild();
}

void GraphSearchPopup::_search_gui_input(const Ref<InputEvent> &p_event) {
	Ref<InputEventKey> k = p_event;
	if (k.is_null() || !k->is_pressed()) {
		return;
	}
	switch (k->get_keycode()) {
		case Key::DOWN: {
			_move_selection(true);
			search->accept_event();
		} break;
		case Key::UP: {
			_move_selection(false);
			search->accept_event();
		} break;
		case Key::ENTER:
		case Key::KP_ENTER: {
			_choose_selected();
			search->accept_event();
		} break;
		case Key::RIGHT:
		case Key::LEFT: {
			// Opens or closes a category when the text cursor has nowhere to go.
			TreeItem *item = results->get_selected();
			if (item && !item->has_meta("id") && search->get_text().is_empty()) {
				item->set_collapsed(k->get_keycode() == Key::LEFT);
				search->accept_event();
			}
		} break;
		case Key::ESCAPE: {
			hide();
			search->accept_event();
		} break;
		default:
			break;
	}
}

void GraphSearchPopup::_move_selection(bool p_down) {
	TreeItem *current = results->get_selected();
	TreeItem *next = nullptr;
	if (!current) {
		next = _first_selectable();
	} else {
		next = p_down ? current->get_next_visible() : current->get_prev_visible();
		while (next && next != results->get_root() && !next->is_selectable(0)) {
			next = p_down ? next->get_next_visible() : next->get_prev_visible();
		}
		if (next == results->get_root()) {
			next = nullptr;
		}
	}
	if (next) {
		next->select(0);
		results->scroll_to_item(next);
	}
}

void GraphSearchPopup::_item_selected() {
	TreeItem *item = results->get_selected();
	if (item && item->has_meta("description")) {
		description->set_text(item->get_meta("description"));
	} else {
		description->set_text(String());
	}
}

void GraphSearchPopup::_item_activated() {
	_choose_selected();
}

void GraphSearchPopup::_choose_selected() {
	TreeItem *item = results->get_selected();
	if (!item) {
		return;
	}
	if (!item->has_meta("id")) {
		item->set_collapsed(!item->is_collapsed());
		return;
	}
	const int id = item->get_meta("id");
	recent.erase(id);
	recent.insert(0, id);
	if (recent.size() > 6) {
		recent.resize(6);
	}
	chosen = true;
	emit_signal(SNAME("entry_chosen"), id);
	hide();
}

void GraphSearchPopup::_popup_hidden() {
	if (!chosen) {
		emit_signal(SNAME("canceled"));
	}
	chosen = false;
}

void GraphSearchPopup::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_THEME_CHANGED: {
			search->set_right_icon(get_editor_theme_icon(SNAME("Search")));
		} break;
		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (!is_visible()) {
				_popup_hidden();
			}
		} break;
	}
}

void GraphSearchPopup::clear_entries() {
	entries.clear();
}

void GraphSearchPopup::add_entry(int p_id, const String &p_name, const String &p_category, const String &p_description, const Ref<Texture2D> &p_icon, uint32_t p_input_mask, uint32_t p_output_mask) {
	Entry e;
	e.id = p_id;
	e.name = p_name;
	e.category = p_category;
	e.description = p_description;
	e.icon = p_icon;
	e.input_mask = p_input_mask;
	e.output_mask = p_output_mask;
	entries.push_back(e);
}

void GraphSearchPopup::set_type_filter(uint32_t p_required_input_mask, uint32_t p_required_output_mask) {
	required_input_mask = p_required_input_mask;
	required_output_mask = p_required_output_mask;
}

void GraphSearchPopup::set_header(const String &p_text) {
	header->set_text(p_text);
	header->set_visible(!p_text.is_empty());
}

void GraphSearchPopup::set_expanded_categories(const Vector<String> &p_categories) {
	expanded_categories = p_categories;
}

void GraphSearchPopup::popup_at(const Point2i &p_screen_position) {
	chosen = false;
	search->set_text(String());
	_rebuild();

	const Size2i popup_size = Size2i(460, 460) * EDSCALE;
	Point2i pos = p_screen_position;

	Window *parent_window = get_parent() ? get_parent()->get_window() : nullptr;
	const int screen = parent_window ? parent_window->get_current_screen() : DisplayServerEnums::SCREEN_OF_MAIN_WINDOW;
	const Rect2i usable = DisplayServer::get_singleton()->screen_get_usable_rect(screen);
	pos.x = CLAMP(pos.x, usable.position.x, MAX(usable.position.x, usable.get_end().x - popup_size.x));
	pos.y = CLAMP(pos.y, usable.position.y, MAX(usable.position.y, usable.get_end().y - popup_size.y));

	popup(Rect2i(pos, popup_size));
	search->grab_focus();
}

Vector<int> GraphSearchPopup::get_result_ids() const {
	Vector<int> ids;
	if (!results->get_root()) {
		return ids;
	}
	TreeItem *item = results->get_root()->get_first_child();
	while (item) {
		if (item->has_meta("id")) {
			ids.push_back(item->get_meta("id"));
		}
		TreeItem *next = item->get_first_child();
		if (!next) {
			next = item->get_next();
		}
		while (!next && item->get_parent() && item->get_parent() != results->get_root()) {
			item = item->get_parent();
			next = item->get_next();
		}
		item = next;
	}
	return ids;
}

void GraphSearchPopup::set_search_text(const String &p_text) {
	search->set_text(p_text);
	_rebuild();
}

GraphSearchPopup::GraphSearchPopup() {
	MarginContainer *margin = memnew(MarginContainer);
	add_child(margin);

	VBoxContainer *box = memnew(VBoxContainer);
	margin->add_child(box);

	header = memnew(Label);
	header->set_theme_type_variation("HeaderSmall");
	header->hide();
	box->add_child(header);

	search = memnew(LineEdit);
	search->set_placeholder(TTRC("Search nodes..."));
	search->set_clear_button_enabled(true);
	search->connect(SceneStringName(text_changed), callable_mp(this, &GraphSearchPopup::_search_changed));
	search->connect(SceneStringName(gui_input), callable_mp(this, &GraphSearchPopup::_search_gui_input));
	box->add_child(search);

	results = memnew(Tree);
	results->set_columns(2);
	results->set_column_expand(0, true);
	results->set_column_expand(1, false);
	results->set_column_custom_minimum_width(1, 150 * EDSCALE);
	results->set_hide_root(true);
	results->set_hide_folding(false);
	results->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	results->set_custom_minimum_size(Size2(0, 300) * EDSCALE);
	results->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	results->set_theme_type_variation("TreeSecondary");
	results->set_focus_mode(Control::FOCUS_CLICK);
	results->connect(SceneStringName(item_selected), callable_mp(this, &GraphSearchPopup::_item_selected));
	results->connect("item_activated", callable_mp(this, &GraphSearchPopup::_item_activated));
	box->add_child(results);

	empty_label = memnew(Label);
	empty_label->set_text(TTRC("No matching node."));
	empty_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	empty_label->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	empty_label->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	empty_label->hide();
	box->add_child(empty_label);

	description = memnew(Label);
	description->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	description->set_custom_minimum_size(Size2(0, 48) * EDSCALE);
	description->set_modulate(Color(1, 1, 1, 0.75));
	box->add_child(description);
}
