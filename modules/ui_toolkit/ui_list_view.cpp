/**************************************************************************/
/*  ui_list_view.cpp                                                      */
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

#include "ui_list_view.h"

#include "ui_binding.h"
#include "ui_style_engine.h"
#include "visual_tree_asset.h"

#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "scene/gui/label.h"
#include "scene/gui/scroll_bar.h"

using namespace UITK;

static const char *CLASS_ITEM = "unity-collection-view__item";
static const char *CLASS_SELECTED = "unity-collection-view__item--selected";
static const char *CLASS_ALTERNATE = "unity-collection-view__item--alternative-background";

ListView::ListView() {
	Element::set_type(this, "ListView");
	Element::add_class(this, "unity-list-view");
	set_focus_mode(FOCUS_ALL);
	set_clip_contents(true);

	_create_viewport();
	_create_scrollbar();
}

void ListView::_create_viewport() {
	viewport = memnew(Control);
	viewport_id = viewport->get_instance_id();
	viewport->set_clip_contents(true);
	viewport->set_mouse_filter(MOUSE_FILTER_PASS);
	Element::set_type(viewport, "VisualElement");
	Element::add_class(viewport, "unity-scroll-view__content-viewport");
	add_child(viewport);
	viewport->connect(SceneStringName(resized), callable_mp(this, &ListView::_queue_update));
}

void ListView::_create_scrollbar() {
	scrollbar = memnew(VScrollBar);
	scrollbar_id = scrollbar->get_instance_id();
	Element::set_type(scrollbar, "Scroller");
	Element::add_class(scrollbar, "unity-scroller");
	scrollbar->set_visible(false);
	scrollbar->connect(SceneStringName(value_changed), callable_mp(this, &ListView::_scrolled));
	add_child(scrollbar);
}

// A part can be used while it exists, is not about to be freed and still hangs below the list.
static bool _part_usable(const Node *p_part, ObjectID p_id, const Node *p_parent) {
	return p_part != nullptr && ObjectDB::get_instance(p_id) == p_part && !p_part->is_queued_for_deletion() && p_part->get_parent() == p_parent;
}

bool ListView::_parts_valid() const {
	return _part_usable(viewport, viewport_id, this) && _part_usable(scrollbar, scrollbar_id, this);
}

// Scripts can free the parts (Clear() or Remove on the list, RemoveFromHierarchy): bring them back, or make new ones
// when they are gone, so that nothing reads a pointer to freed memory.
void ListView::_ensure_parts() {
	if (_parts_valid()) {
		return;
	}
	const bool viewport_alive = viewport != nullptr && ObjectDB::get_instance(viewport_id) == viewport && !viewport->is_queued_for_deletion();
	if (!viewport_alive) {
		// The rows lived in the old viewport and went with it.
		rows.clear();
		viewport = nullptr;
		_create_viewport();
	} else if (viewport->get_parent() != this) {
		if (viewport->get_parent() != nullptr) {
			viewport->get_parent()->remove_child(viewport);
		}
		add_child(viewport);
	}
	const bool scrollbar_alive = scrollbar != nullptr && ObjectDB::get_instance(scrollbar_id) == scrollbar && !scrollbar->is_queued_for_deletion();
	if (!scrollbar_alive) {
		scrollbar = nullptr;
		_create_scrollbar();
	} else if (scrollbar->get_parent() != this) {
		if (scrollbar->get_parent() != nullptr) {
			scrollbar->get_parent()->remove_child(scrollbar);
		}
		add_child(scrollbar);
	}
	queue_sort();
}

Size2 ListView::get_minimum_size() const {
	Size2 size = VisualElement::get_minimum_size();
	size.y = MAX(size.y, fixed_item_height);
	// The scroll bar adds to the minimum size only while it is shown. Reserve its height always, otherwise a short list
	// needs the bar, grows because of it, no longer needs it, shrinks, and so on without end.
	if (_part_usable(scrollbar, scrollbar_id, this)) {
		size.y = MAX(size.y, scrollbar->get_combined_minimum_size().y);
	}
	return size;
}

void ListView::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE:
		case NOTIFICATION_RESIZED: {
			_queue_update();
		} break;

		case NOTIFICATION_CHILD_ORDER_CHANGED: {
			// A part was removed: rebuild it in the next update.
			if (!_parts_valid()) {
				_queue_update();
			}
		} break;

		case NOTIFICATION_SORT_CHILDREN: {
			// The base class laid the children out as a flex container; the list places its two parts itself so it
			// also works without a theme.
			_layout_parts();
		} break;
	}
}

void ListView::_layout_parts() {
	if (!_parts_valid()) {
		return;
	}
	float inset = 0;
	const Ref<UIComputedStyle> style = Element::get_style(this);
	if (style.is_valid()) {
		inset = MAX(MAX(style->border_width[0], style->border_width[2]), MAX(style->border_width[1], style->border_width[3]));
	}
	const Size2 size = get_size();
	const float bar_width = scrollbar->is_visible() ? scrollbar->get_combined_minimum_size().x : 0.0f;
	const Rect2 inner(Point2(inset, inset), Size2(MAX(0.0f, size.x - 2 * inset), MAX(0.0f, size.y - 2 * inset)));
	fit_child_in_rect(viewport, Rect2(inner.position, Size2(MAX(0.0f, inner.size.x - bar_width), inner.size.y)));
	if (scrollbar->is_visible()) {
		fit_child_in_rect(scrollbar, Rect2(Point2(inner.position.x + inner.size.x - bar_width, inner.position.y), Size2(bar_width, inner.size.y)));
	}
}

void ListView::_queue_update() {
	if (update_queued || in_update) {
		return;
	}
	update_queued = true;
	callable_mp(this, &ListView::_update_rows).call_deferred();
}

float ListView::_max_offset() const {
	const float page = _part_usable(viewport, viewport_id, this) ? viewport->get_size().y : 0.0f;
	return MAX(0.0f, items_source.size() * fixed_item_height - page);
}

void ListView::_scrolled(double p_value) {
	_queue_update();
}

Control *ListView::_make_element() {
	return _make_element_impl();
}

Control *ListView::_make_element_impl() {
	Control *element = nullptr;
	if (make_item_callable.is_valid()) {
		Variant result = make_item_callable.callv(Array());
		element = Object::cast_to<Control>(result.get_validated_object());
		ERR_FAIL_NULL_V_MSG(element, nullptr, "ListView.make_item must return a Control.");
	} else if (item_template.is_valid()) {
		element = item_template->instantiate();
		ERR_FAIL_NULL_V_MSG(element, nullptr, "ListView.item_template could not be instantiated.");
		element->set_v_size_flags(SIZE_FILL);
	} else {
		Label *label = memnew(Label);
		label->set_mouse_filter(MOUSE_FILTER_IGNORE);
		element = label;
	}
	return element;
}

void ListView::_resize_pool(int p_size) {
	// Rows are assigned to indices by index % pool size, so every row is unbound when the size changes.
	for (int ri = 0; ri < rows.size(); ri++) {
		Row &row = rows.write[ri];
		_unbind_row(row);
	}
	while (rows.size() > p_size) {
		Row row = rows[rows.size() - 1];
		rows.resize(rows.size() - 1);
		row.wrapper->queue_free();
	}
	while (rows.size() < p_size) {
		Control *element = _make_element();
		if (element == nullptr) {
			break;
		}
		Row row;
		row.wrapper = memnew(VisualElement);
		row.wrapper->set_mouse_filter(MOUSE_FILTER_PASS);
		Element::add_class(row.wrapper, CLASS_ITEM);
		row.wrapper->set_visible(false);
		row.element = element;
		row.wrapper->add_child(element);
		viewport->add_child(row.wrapper);
		rows.push_back(row);
	}
}

void ListView::_unbind_row(Row &r_row) {
	if (r_row.index >= 0 && unbind_item_callable.is_valid() && r_row.element != nullptr) {
		Array args;
		args.push_back(_content_of(r_row.element));
		args.push_back(r_row.index);
		unbind_item_callable.callv(args);
	}
	r_row.index = -1;
	if (r_row.wrapper != nullptr) {
		r_row.wrapper->set_visible(false);
	}
}

void ListView::_bind_row(Row &r_row, int p_index) {
	if (r_row.index >= 0) {
		_unbind_row(r_row);
	}
	r_row.index = p_index;
	r_row.wrapper->set_visible(true);
	const Variant item = items_source[p_index];
	// Bindings inside the row (for example from an item template) read their values from the item.
	Binding::set_data_source(r_row.element, item);
	if (bind_item_callable.is_valid()) {
		Array args;
		args.push_back(_content_of(r_row.element));
		args.push_back(p_index);
		bind_item_callable.callv(args);
	} else if (Label *label = Object::cast_to<Label>(_content_of(r_row.element))) {
		label->set_text(String(item));
	}
	_row_bound(r_row.element, p_index);
	_style_row(r_row);
	if (r_row.element->is_inside_tree()) {
		Binding::update(r_row.element);
	}
}

void ListView::_style_row(Row &r_row) {
	const bool selected = selection.has(r_row.index);
	const bool alternate = alternating_rows && (r_row.index % 2) == 1;
	if (selected == r_row.selected && alternate == r_row.alternate && r_row.wrapper->is_inside_tree() && Element::get_style(r_row.wrapper).is_valid()) {
		return;
	}
	r_row.selected = selected;
	r_row.alternate = alternate;
	if (selected) {
		Element::add_class(r_row.wrapper, CLASS_SELECTED);
	} else {
		Element::remove_class(r_row.wrapper, CLASS_SELECTED);
	}
	if (alternate) {
		Element::add_class(r_row.wrapper, CLASS_ALTERNATE);
	} else {
		Element::remove_class(r_row.wrapper, CLASS_ALTERNATE);
	}
	if (r_row.wrapper->is_inside_tree()) {
		StyleEngine::restyle(r_row.wrapper);
	}
}

void ListView::_update_rows() {
	update_queued = false;
	if (!is_inside_tree() || in_update) {
		return;
	}
	_ensure_parts();
	in_update = true;

	const int count = items_source.size();
	const float height = viewport->get_size().y;
	const float content = count * fixed_item_height;

	// The scroll bar appears when the content does not fit; that changes the viewport width.
	const bool need_bar = height > 0 && content > height + 0.001f;
	if (need_bar != scrollbar->is_visible()) {
		scrollbar->set_visible(need_bar);
		_layout_parts();
	}
	scrollbar->set_max(content);
	scrollbar->set_page(height);
	const float offset = CLAMP((float)scrollbar->get_value(), 0.0f, _max_offset());
	if (offset != (float)scrollbar->get_value()) {
		scrollbar->set_value_no_signal(offset);
	}

	int pool = 0;
	if (height > 0 && count > 0) {
		pool = MIN(count, (int)Math::ceil(height / fixed_item_height) + 2);
	}
	if (pool != rows.size()) {
		_resize_pool(pool);
	}

	if (pool > 0) {
		const int first = MIN(count - 1, (int)Math::floor(offset / fixed_item_height));
		const int last = MIN(count - 1, first + pool - 1);
		// Rows that are no longer in range are hidden.
		for (int ri = 0; ri < rows.size(); ri++) {
			Row &row = rows.write[ri];
			if (row.index >= 0 && (row.index < first || row.index > last || row.index >= count)) {
				_unbind_row(row);
			}
		}
		for (int i = first; i <= last; i++) {
			Row &row = rows.write[i % pool];
			if (row.index != i) {
				_bind_row(row, i);
			} else {
				_style_row(row);
			}
			row.wrapper->set_position(Point2(0, i * fixed_item_height - offset));
			row.wrapper->set_size(Size2(viewport->get_size().x, fixed_item_height));
		}
	}
	in_update = false;
}

int ListView::_index_at(const Point2 &p_position) const {
	if (!_parts_valid()) {
		return -1;
	}
	const Point2 local = p_position - viewport->get_position();
	if (local.x < 0 || local.y < 0 || local.x >= viewport->get_size().x || local.y >= viewport->get_size().y) {
		return -1;
	}
	const int index = (int)Math::floor((local.y + (float)scrollbar->get_value()) / fixed_item_height);
	return index >= 0 && index < items_source.size() ? index : -1;
}

void ListView::_set_selection(const HashSet<int> &p_selection, bool p_emit) {
	bool changed = p_selection.size() != selection.size();
	if (!changed) {
		for (int i : p_selection) {
			if (!selection.has(i)) {
				changed = true;
				break;
			}
		}
	}
	if (!changed) {
		return;
	}
	selection = p_selection;
	for (int ri = 0; ri < rows.size(); ri++) {
		Row &row = rows.write[ri];
		if (row.index >= 0) {
			_style_row(row);
		}
	}
	if (p_emit) {
		emit_signal(SNAME("selection_changed"), get_selected_indices());
	}
}

void ListView::_select_with_modifiers(int p_index, bool p_ctrl, bool p_shift) {
	if (selection_type == SELECTION_NONE || p_index < 0 || p_index >= items_source.size()) {
		return;
	}
	HashSet<int> next;
	if (selection_type == SELECTION_MULTIPLE && p_shift && anchor >= 0) {
		for (int i = MIN(anchor, p_index); i <= MAX(anchor, p_index); i++) {
			next.insert(i);
		}
	} else if (selection_type == SELECTION_MULTIPLE && p_ctrl) {
		next = selection;
		if (next.has(p_index)) {
			next.erase(p_index);
		} else {
			next.insert(p_index);
		}
		anchor = p_index;
	} else {
		next.insert(p_index);
		anchor = p_index;
	}
	cursor = p_index;
	_set_selection(next, true);
}

void ListView::_move_cursor(int p_delta, bool p_shift) {
	const int count = items_source.size();
	if (count == 0 || selection_type == SELECTION_NONE) {
		return;
	}
	const int base = cursor >= 0 ? cursor : (p_delta > 0 ? -1 : count);
	const int next = CLAMP(base + p_delta, 0, count - 1);
	_select_with_modifiers(next, false, p_shift);
	scroll_to_item(next);
}

void ListView::gui_input(const Ref<InputEvent> &p_event) {
	_ensure_parts();
	Ref<InputEventMouseButton> mb = p_event;
	if (mb.is_valid() && mb->is_pressed()) {
		switch (mb->get_button_index()) {
			case MouseButton::WHEEL_UP:
			case MouseButton::WHEEL_DOWN: {
				const float dir = mb->get_button_index() == MouseButton::WHEEL_UP ? -1.0f : 1.0f;
				scrollbar->set_value(CLAMP(scrollbar->get_value() + dir * fixed_item_height * 3.0f * mb->get_factor(), 0.0, (double)_max_offset()));
				accept_event();
			}
				return;
			case MouseButton::LEFT: {
				grab_focus();
				const int index = _index_at(mb->get_position());
				if (index >= 0) {
					_select_with_modifiers(index, mb->is_ctrl_pressed() || mb->is_meta_pressed(), mb->is_shift_pressed());
					if (mb->is_double_click()) {
						emit_signal(SNAME("item_chosen"), index);
					}
				}
				accept_event();
			}
				return;
			default:
				return;
		}
	}

	// Keys, gamepad buttons and sticks all arrive as input actions (ui_down, ui_accept, ...).
	if (p_event.is_valid() && p_event->is_pressed() && has_focus()) {
		Ref<InputEventWithModifiers> modified = p_event;
		const bool shift = modified.is_valid() && modified->is_shift_pressed();
		const int page = MAX(1, (int)(viewport->get_size().y / fixed_item_height) - 1);
		if (p_event->is_action("ui_down", true)) {
			_move_cursor(1, shift);
		} else if (p_event->is_action("ui_up", true)) {
			_move_cursor(-1, shift);
		} else if (p_event->is_action("ui_page_down", true)) {
			_move_cursor(page, shift);
		} else if (p_event->is_action("ui_page_up", true)) {
			_move_cursor(-page, shift);
		} else if (p_event->is_action("ui_home", true)) {
			_move_cursor(-items_source.size(), shift);
		} else if (p_event->is_action("ui_end", true)) {
			_move_cursor(items_source.size(), shift);
		} else if (p_event->is_action("ui_accept", false) && cursor >= 0) {
			emit_signal(SNAME("item_chosen"), cursor);
		} else {
			return;
		}
		accept_event();
	}
}

void ListView::set_items_source(const Array &p_items) {
	items_source = p_items;
	refresh_items();
}

void ListView::set_fixed_item_height(float p_height) {
	// NaN or infinite heights make the row positions and the scroll range non-finite.
	fixed_item_height = Math::is_finite(p_height) ? CLAMP(p_height, 1.0f, MAX_ITEM_HEIGHT) : fixed_item_height;
	update_minimum_size();
	refresh_items();
}

void ListView::set_selection_type(SelectionType p_type) {
	selection_type = p_type;
	if (p_type == SELECTION_NONE) {
		clear_selection();
	} else if (p_type == SELECTION_SINGLE && selection.size() > 1) {
		const int keep = cursor >= 0 && selection.has(cursor) ? cursor : *selection.begin();
		HashSet<int> one;
		one.insert(keep);
		_set_selection(one, true);
	}
}

void ListView::set_show_alternating_row_backgrounds(bool p_show) {
	alternating_rows = p_show;
	_queue_update();
}

void ListView::set_item_template(const Ref<VisualTreeAsset> &p_template) {
	item_template = p_template;
	rebuild();
}

void ListView::set_make_item(const Callable &p_callable) {
	make_item_callable = p_callable;
	rebuild();
}

void ListView::set_bind_item(const Callable &p_callable) {
	bind_item_callable = p_callable;
	refresh_items();
}

void ListView::set_unbind_item(const Callable &p_callable) {
	unbind_item_callable = p_callable;
}

void ListView::rebuild() {
	for (int ri = 0; ri < rows.size(); ri++) {
		Row &row = rows.write[ri];
		_unbind_row(row);
		row.wrapper->queue_free();
	}
	rows.clear();
	_queue_update();
}

void ListView::refresh_items() {
	// Drop selections that no longer exist, then bind the visible rows again.
	HashSet<int> kept;
	for (int i : selection) {
		if (i < items_source.size()) {
			kept.insert(i);
		}
	}
	if (kept.size() != selection.size()) {
		_set_selection(kept, true);
	}
	if (cursor >= items_source.size()) {
		cursor = -1;
	}
	if (anchor >= items_source.size()) {
		anchor = -1;
	}
	for (int ri = 0; ri < rows.size(); ri++) {
		Row &row = rows.write[ri];
		_unbind_row(row);
	}
	_queue_update();
}

void ListView::set_selected_index(int p_index) {
	if (p_index < 0 || selection_type == SELECTION_NONE) {
		clear_selection();
		return;
	}
	ERR_FAIL_INDEX(p_index, items_source.size());
	HashSet<int> one;
	one.insert(p_index);
	anchor = cursor = p_index;
	_set_selection(one, true);
}

int ListView::get_selected_index() const {
	int best = -1;
	for (int i : selection) {
		if (best < 0 || i < best) {
			best = i;
		}
	}
	return best;
}

void ListView::set_selected_indices(const PackedInt32Array &p_indices) {
	if (selection_type == SELECTION_NONE) {
		return;
	}
	HashSet<int> next;
	for (int i : p_indices) {
		if (i >= 0 && i < items_source.size()) {
			next.insert(i);
			if (selection_type == SELECTION_SINGLE) {
				break;
			}
		}
	}
	_set_selection(next, true);
}

PackedInt32Array ListView::get_selected_indices() const {
	Vector<int> sorted;
	for (int i : selection) {
		sorted.push_back(i);
	}
	sorted.sort();
	PackedInt32Array out;
	out.resize(sorted.size());
	for (int i = 0; i < sorted.size(); i++) {
		out.write[i] = sorted[i];
	}
	return out;
}

void ListView::clear_selection() {
	anchor = cursor = -1;
	_set_selection(HashSet<int>(), true);
}

void ListView::scroll_to_item(int p_index) {
	ERR_FAIL_INDEX(p_index, items_source.size());
	_ensure_parts();
	const float top = p_index * fixed_item_height;
	const float bottom = top + fixed_item_height;
	const float offset = scrollbar->get_value();
	const float page = viewport->get_size().y;
	if (top < offset) {
		scrollbar->set_value(top);
	} else if (bottom > offset + page) {
		scrollbar->set_value(MIN((double)_max_offset(), (double)(bottom - page)));
	}
	// Bind right away so the element is there when this returns.
	update_queued = false;
	_update_rows();
}

Control *ListView::get_item_element(int p_index) const {
	for (const Row &row : rows) {
		if (row.index == p_index && row.index >= 0) {
			return row.element;
		}
	}
	return nullptr;
}

void ListView::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_items_source", "items"), &ListView::set_items_source);
	ClassDB::bind_method(D_METHOD("get_items_source"), &ListView::get_items_source);
	ClassDB::bind_method(D_METHOD("set_fixed_item_height", "height"), &ListView::set_fixed_item_height);
	ClassDB::bind_method(D_METHOD("get_fixed_item_height"), &ListView::get_fixed_item_height);
	ClassDB::bind_method(D_METHOD("set_selection_type", "type"), &ListView::set_selection_type);
	ClassDB::bind_method(D_METHOD("get_selection_type"), &ListView::get_selection_type);
	ClassDB::bind_method(D_METHOD("set_show_alternating_row_backgrounds", "show"), &ListView::set_show_alternating_row_backgrounds);
	ClassDB::bind_method(D_METHOD("get_show_alternating_row_backgrounds"), &ListView::get_show_alternating_row_backgrounds);
	ClassDB::bind_method(D_METHOD("set_item_template", "template"), &ListView::set_item_template);
	ClassDB::bind_method(D_METHOD("get_item_template"), &ListView::get_item_template);
	ClassDB::bind_method(D_METHOD("set_make_item", "callable"), &ListView::set_make_item);
	ClassDB::bind_method(D_METHOD("get_make_item"), &ListView::get_make_item);
	ClassDB::bind_method(D_METHOD("set_bind_item", "callable"), &ListView::set_bind_item);
	ClassDB::bind_method(D_METHOD("get_bind_item"), &ListView::get_bind_item);
	ClassDB::bind_method(D_METHOD("set_unbind_item", "callable"), &ListView::set_unbind_item);
	ClassDB::bind_method(D_METHOD("get_unbind_item"), &ListView::get_unbind_item);

	ClassDB::bind_method(D_METHOD("rebuild"), &ListView::rebuild);
	ClassDB::bind_method(D_METHOD("refresh_items"), &ListView::refresh_items);
	ClassDB::bind_method(D_METHOD("set_selected_index", "index"), &ListView::set_selected_index);
	ClassDB::bind_method(D_METHOD("get_selected_index"), &ListView::get_selected_index);
	ClassDB::bind_method(D_METHOD("set_selected_indices", "indices"), &ListView::set_selected_indices);
	ClassDB::bind_method(D_METHOD("get_selected_indices"), &ListView::get_selected_indices);
	ClassDB::bind_method(D_METHOD("clear_selection"), &ListView::clear_selection);
	ClassDB::bind_method(D_METHOD("scroll_to_item", "index"), &ListView::scroll_to_item);
	ClassDB::bind_method(D_METHOD("get_item_element", "index"), &ListView::get_item_element);

	// Reachable from scripts, but not shown in the inspector and not saved: they hold runtime data and callbacks.
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "items_source", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_items_source", "get_items_source");
	ADD_PROPERTY(PropertyInfo(Variant::CALLABLE, "make_item", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_make_item", "get_make_item");
	ADD_PROPERTY(PropertyInfo(Variant::CALLABLE, "bind_item", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_bind_item", "get_bind_item");
	ADD_PROPERTY(PropertyInfo(Variant::CALLABLE, "unbind_item", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_unbind_item", "get_unbind_item");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "fixed_item_height", PROPERTY_HINT_RANGE, "1,500,0.5,or_greater,suffix:px"), "set_fixed_item_height", "get_fixed_item_height");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "selection_type", PROPERTY_HINT_ENUM, "None,Single,Multiple"), "set_selection_type", "get_selection_type");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_alternating_row_backgrounds"), "set_show_alternating_row_backgrounds", "get_show_alternating_row_backgrounds");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "item_template", PROPERTY_HINT_RESOURCE_TYPE, "VisualTreeAsset"), "set_item_template", "get_item_template");

	ADD_SIGNAL(MethodInfo("selection_changed", PropertyInfo(Variant::PACKED_INT32_ARRAY, "indices")));
	ADD_SIGNAL(MethodInfo("item_chosen", PropertyInfo(Variant::INT, "index")));

	BIND_ENUM_CONSTANT(SELECTION_NONE);
	BIND_ENUM_CONSTANT(SELECTION_SINGLE);
	BIND_ENUM_CONSTANT(SELECTION_MULTIPLE);
}
