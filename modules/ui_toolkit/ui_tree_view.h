/**************************************************************************/
/*  ui_tree_view.h                                                        */
/**************************************************************************/

#pragma once

#include "ui_list_view.h"

#include "core/templates/hash_map.h"

// The small triangle in front of a row. Drawn, not a font glyph, so it does not depend on the font.
class TreeViewToggle : public Control {
	GDCLASS(TreeViewToggle, Control);

	bool has_children = false;
	bool open = false;

protected:
	void _notification(int p_what);
	static void _bind_methods() {}

public:
	void set_state(bool p_has_children, bool p_open);
	bool get_has_children() const { return has_children; }
	TreeViewToggle();
};

// A tree of expandable rows on top of ListView, same role as Unity's TreeView. Items are dictionaries
// {"id": int (optional), "data": Variant, "children": Array}; `data` is what bind_item reads (via get_data_for_index).
// Only the rows that are visible exist as controls, so a tree with 100000 expanded rows costs as much as one with 20.
class TreeView : public ListView {
	GDCLASS(TreeView, ListView);

	struct TreeItem {
		int id = 0;
		int parent = -1; // index into `items`, -1 for a root item
		int depth = 0;
		Variant data;
		Vector<int> children; // indices into `items`
	};

	Array root_items;
	Vector<TreeItem> items;
	HashMap<int, int> index_of_id;
	HashSet<int> expanded;
	Vector<int> visible; // item indices in display order
	float item_indent = 16.0f;
	bool rebuilding = false;

	int _add_items(const Array &p_items, int p_parent, int p_depth, int &r_next_id);
	void _collect_visible(int p_item);
	void _refresh_visible();
	void _set_expanded(int p_id, bool p_expanded);

protected:
	static void _bind_methods();
	virtual Control *_make_element() override;
	virtual Control *_content_of(Control *p_element) const override;
	virtual void _row_bound(Control *p_element, int p_index) override;

public:
	virtual void gui_input(const Ref<InputEvent> &p_event) override;

	void set_root_items(const Array &p_items);
	Array get_root_items() const { return root_items; }
	void set_item_indent(float p_indent);
	float get_item_indent() const { return item_indent; }

	void expand_item(int p_id, bool p_expand_parents = true);
	void collapse_item(int p_id);
	bool is_expanded(int p_id) const { return expanded.has(p_id); }
	void expand_all();
	void collapse_all();

	int get_id_for_index(int p_index) const;
	int get_index_for_id(int p_id) const; // -1 while the item is hidden inside a collapsed parent
	Variant get_data_for_index(int p_index) const;
	int get_depth_for_index(int p_index) const;
	int get_parent_id(int p_id) const;
	bool has_children(int p_id) const;
	void set_selected_id(int p_id);
	int get_selected_id() const;

	TreeView();
};
