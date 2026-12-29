/**************************************************************************/
/*  ui_list_view.h                                                        */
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

#include "visual_element.h"

#include "core/templates/hash_set.h"

class VisualTreeAsset;
class VScrollBar;

// A virtualized list, same role as Unity's ListView: only the rows that are visible exist as controls and they are
// reused while scrolling, so a list with 100000 entries costs as much as one with 20. Items come from an array
// (`items_source`); `make_item` creates the element of a row once, `bind_item` fills it for an index. Without
// `make_item` the `item_template` (a .uxml file) or a plain label is used. Rows have a fixed height.
class ListView : public VisualElement {
	GDCLASS(ListView, VisualElement);

public:
	enum SelectionType {
		SELECTION_NONE,
		SELECTION_SINGLE,
		SELECTION_MULTIPLE,
	};

	static constexpr float MAX_ITEM_HEIGHT = 100000.0f; // Keeps the row math finite for any value a script passes.

private:
	struct Row {
		VisualElement *wrapper = nullptr;
		Control *element = nullptr;
		int index = -1;
		bool selected = false;
		bool alternate = false;
	};

	Array items_source;
	float fixed_item_height = 22.0f;
	SelectionType selection_type = SELECTION_SINGLE;
	bool alternating_rows = false;
	Callable make_item_callable;
	Callable bind_item_callable;
	Callable unbind_item_callable;
	Ref<VisualTreeAsset> item_template;

	// The two internal parts. They are children like any other, so a script that clears or removes the children of
	// the list frees them. The ids tell whether the pointers can still be used; _ensure_parts makes new parts then.
	Control *viewport = nullptr;
	VScrollBar *scrollbar = nullptr;
	ObjectID viewport_id;
	ObjectID scrollbar_id;
	Vector<Row> rows;
	HashSet<int> selection;
	int anchor = -1;
	int cursor = -1;
	bool update_queued = false;
	bool in_update = false;

	void _create_viewport();
	void _create_scrollbar();
	bool _parts_valid() const;
	void _ensure_parts();
	void _queue_update();
	void _update_rows();
	void _layout_parts();
	void _resize_pool(int p_size);
	void _bind_row(Row &r_row, int p_index);
	void _unbind_row(Row &r_row);
	void _style_row(Row &r_row);
	Control *_make_element_impl();
	void _select_with_modifiers(int p_index, bool p_ctrl, bool p_shift);
	void _set_selection(const HashSet<int> &p_selection, bool p_emit);
	void _move_cursor(int p_delta, bool p_shift);
	float _max_offset() const;
	void _scrolled(double p_value);

protected:
	void _notification(int p_what);
	static void _bind_methods();

	// Hooks for subclasses such as TreeView that wrap every row in their own element. `_make_element` creates the
	// element of a row (the user's make_item content by default), `_content_of` returns the part that the user's
	// bind_item/unbind_item callables receive and `_row_bound` runs after the row was bound to an index.
	virtual Control *_make_element();
	virtual Control *_content_of(Control *p_element) const { return p_element; }
	virtual void _row_bound(Control *p_element, int p_index) {}
	Control *_make_content_element() { return _make_element_impl(); }
	int _index_at(const Point2 &p_position) const;

public:
	virtual void gui_input(const Ref<InputEvent> &p_event) override;
	virtual Size2 get_minimum_size() const override;

	void set_items_source(const Array &p_items);
	Array get_items_source() const { return items_source; }
	void set_fixed_item_height(float p_height);
	float get_fixed_item_height() const { return fixed_item_height; }
	void set_selection_type(SelectionType p_type);
	SelectionType get_selection_type() const { return selection_type; }
	void set_show_alternating_row_backgrounds(bool p_show);
	bool get_show_alternating_row_backgrounds() const { return alternating_rows; }
	void set_item_template(const Ref<VisualTreeAsset> &p_template);
	Ref<VisualTreeAsset> get_item_template() const { return item_template; }

	void set_make_item(const Callable &p_callable);
	Callable get_make_item() const { return make_item_callable; }
	void set_bind_item(const Callable &p_callable);
	Callable get_bind_item() const { return bind_item_callable; }
	void set_unbind_item(const Callable &p_callable);
	Callable get_unbind_item() const { return unbind_item_callable; }

	// Throws away the rows and builds them again (after make_item changed).
	void rebuild();
	// Binds the visible rows again (after the items changed).
	void refresh_items();

	void set_selected_index(int p_index);
	int get_selected_index() const;
	void set_selected_indices(const PackedInt32Array &p_indices);
	PackedInt32Array get_selected_indices() const;
	void clear_selection();
	void scroll_to_item(int p_index);
	// The element of a row, or null while the index is not visible.
	Control *get_item_element(int p_index) const;

	ListView();
};

VARIANT_ENUM_CAST(ListView::SelectionType);
