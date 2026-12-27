/**************************************************************************/
/*  ui_tree_view.cpp                                                      */
/**************************************************************************/

#include "ui_tree_view.h"

#include "ui_style_engine.h"
#include "visual_tree_asset.h"

#include "core/input/input_event.h"
#include "core/object/class_db.h"
#include "scene/gui/label.h"

#include <functional>

using namespace UITK;

void TreeViewToggle::_notification(int p_what) {
	if (p_what == NOTIFICATION_DRAW && has_children) {
		const Size2 size = get_size();
		const float s = MIN(size.x, size.y) * 0.35f;
		const Vector2 c = size * 0.5f;
		Vector<Vector2> pts;
		if (open) {
			pts.push_back(c + Vector2(-s, -s * 0.5f));
			pts.push_back(c + Vector2(s, -s * 0.5f));
			pts.push_back(c + Vector2(0, s));
		} else {
			pts.push_back(c + Vector2(-s * 0.5f, -s));
			pts.push_back(c + Vector2(s, 0));
			pts.push_back(c + Vector2(-s * 0.5f, s));
		}
		draw_colored_polygon(pts, Color(0.82f, 0.82f, 0.82f, 1));
	}
}

void TreeViewToggle::set_state(bool p_has_children, bool p_open) {
	if (has_children != p_has_children || open != p_open) {
		has_children = p_has_children;
		open = p_open;
		queue_redraw();
	}
}

TreeViewToggle::TreeViewToggle() {
	set_mouse_filter(MOUSE_FILTER_IGNORE);
	set_custom_minimum_size(Size2(16, 16));
}

// An item row: spacer for the indent, the toggle and the element that make_item created.
static const char *META_PARTS = "_uitk_tree_parts";
static const char *CLASS_TREE_ITEM = "unity-tree-view__item";

TreeView::TreeView() {
	Element::set_type(this, "TreeView");
	Element::add_class(this, "unity-tree-view");
}

Control *TreeView::_make_element() {
	Control *content = _make_content_element();
	if (content == nullptr) {
		return nullptr;
	}
	VisualElement *row = memnew(VisualElement);
	row->set_mouse_filter(MOUSE_FILTER_IGNORE);
	Element::add_class(row, CLASS_TREE_ITEM);
	Control *spacer = memnew(Control);
	spacer->set_mouse_filter(MOUSE_FILTER_IGNORE);
	TreeViewToggle *toggle = memnew(TreeViewToggle);
	row->add_child(spacer);
	row->add_child(toggle);
	row->add_child(content);
	Array parts;
	parts.push_back(spacer);
	parts.push_back(toggle);
	parts.push_back(content);
	row->set_meta(META_PARTS, parts);
	return row;
}

Control *TreeView::_content_of(Control *p_element) const {
	if (p_element != nullptr && p_element->has_meta(META_PARTS)) {
		const Array parts = p_element->get_meta(META_PARTS);
		return Object::cast_to<Control>(parts[2].get_validated_object());
	}
	return p_element;
}

void TreeView::_row_bound(Control *p_element, int p_index) {
	if (p_index < 0 || p_index >= visible.size() || !p_element->has_meta(META_PARTS)) {
		return;
	}
	const TreeItem &item = items[visible[p_index]];
	const Array parts = p_element->get_meta(META_PARTS);
	Control *spacer = Object::cast_to<Control>(parts[0].get_validated_object());
	TreeViewToggle *toggle = Object::cast_to<TreeViewToggle>(parts[1].get_validated_object());
	if (spacer != nullptr) {
		spacer->set_custom_minimum_size(Size2(item.depth * item_indent, 1));
	}
	if (toggle != nullptr) {
		toggle->set_state(!item.children.is_empty(), expanded.has(item.id));
	}
}

int TreeView::_add_items(const Array &p_items, int p_parent, int p_depth, int &r_next_id) {
	int added = 0;
	for (int i = 0; i < p_items.size(); i++) {
		const Dictionary d = p_items[i];
		TreeItem item;
		item.id = d.has("id") ? (int)d["id"] : r_next_id++;
		item.parent = p_parent;
		item.depth = p_depth;
		item.data = d.has("data") ? d["data"] : Variant(d.has("text") ? d["text"] : Variant());
		const int index = items.size();
		items.push_back(item);
		index_of_id[item.id] = index;
		if (p_parent >= 0) {
			items.write[p_parent].children.push_back(index);
		}
		if (d.has("children")) {
			_add_items(d["children"], index, p_depth + 1, r_next_id);
		}
		added++;
	}
	return added;
}

void TreeView::_collect_visible(int p_item) {
	visible.push_back(p_item);
	if (expanded.has(items[p_item].id)) {
		for (int child : items[p_item].children) {
			_collect_visible(child);
		}
	}
}

void TreeView::_refresh_visible() {
	const int selected_id = get_selected_id();
	visible.clear();
	for (int i = 0; i < items.size(); i++) {
		if (items[i].parent < 0) {
			_collect_visible(i);
		}
	}
	Array data;
	for (int idx : visible) {
		data.push_back(items[idx].data);
	}
	rebuilding = true;
	set_items_source(data);
	rebuilding = false;
	if (selected_id >= 0) {
		const int index = get_index_for_id(selected_id);
		if (index >= 0) {
			set_selected_index(index);
		} else {
			clear_selection();
		}
	}
}

void TreeView::set_root_items(const Array &p_items) {
	root_items = p_items;
	items.clear();
	index_of_id.clear();
	int next_id = 1;
	// Auto ids must not collide with explicit ones: start above the largest explicit id.
	std::function<void(const Array &)> scan = [&](const Array &a) {
		for (int i = 0; i < a.size(); i++) {
			const Dictionary d = a[i];
			if (d.has("id")) {
				next_id = MAX(next_id, (int)d["id"] + 1);
			}
			if (d.has("children")) {
				scan(d["children"]);
			}
		}
	};
	scan(p_items);
	_add_items(p_items, -1, 0, next_id);
	// Forget expanded ids that no longer exist.
	Vector<int> stale;
	for (int id : expanded) {
		if (!index_of_id.has(id)) {
			stale.push_back(id);
		}
	}
	for (int id : stale) {
		expanded.erase(id);
	}
	_refresh_visible();
}

void TreeView::set_item_indent(float p_indent) {
	item_indent = MAX(0.0f, p_indent);
	refresh_items();
}

void TreeView::_set_expanded(int p_id, bool p_expanded) {
	if (!index_of_id.has(p_id) || expanded.has(p_id) == p_expanded) {
		return;
	}
	if (p_expanded) {
		expanded.insert(p_id);
	} else {
		expanded.erase(p_id);
	}
	_refresh_visible();
	emit_signal(SNAME("item_expanded_changed"), p_id, p_expanded);
}

void TreeView::expand_item(int p_id, bool p_expand_parents) {
	if (!index_of_id.has(p_id)) {
		return;
	}
	if (p_expand_parents) {
		for (int p = items[index_of_id[p_id]].parent; p >= 0; p = items[p].parent) {
			_set_expanded(items[p].id, true);
		}
	}
	_set_expanded(p_id, true);
}

void TreeView::collapse_item(int p_id) {
	_set_expanded(p_id, false);
}

void TreeView::expand_all() {
	for (const TreeItem &item : items) {
		if (!item.children.is_empty()) {
			expanded.insert(item.id);
		}
	}
	_refresh_visible();
}

void TreeView::collapse_all() {
	expanded.clear();
	_refresh_visible();
}

int TreeView::get_id_for_index(int p_index) const {
	return p_index >= 0 && p_index < visible.size() ? items[visible[p_index]].id : -1;
}

int TreeView::get_index_for_id(int p_id) const {
	if (!index_of_id.has(p_id)) {
		return -1;
	}
	const int item = index_of_id[p_id];
	for (int i = 0; i < visible.size(); i++) {
		if (visible[i] == item) {
			return i;
		}
	}
	return -1;
}

Variant TreeView::get_data_for_index(int p_index) const {
	return p_index >= 0 && p_index < visible.size() ? items[visible[p_index]].data : Variant();
}

int TreeView::get_depth_for_index(int p_index) const {
	return p_index >= 0 && p_index < visible.size() ? items[visible[p_index]].depth : -1;
}

int TreeView::get_parent_id(int p_id) const {
	if (!index_of_id.has(p_id)) {
		return -1;
	}
	const int parent = items[index_of_id[p_id]].parent;
	return parent >= 0 ? items[parent].id : -1;
}

bool TreeView::has_children(int p_id) const {
	return index_of_id.has(p_id) && !items[index_of_id[p_id]].children.is_empty();
}

void TreeView::set_selected_id(int p_id) {
	if (!index_of_id.has(p_id)) {
		return;
	}
	// Open the parents so the row is visible; the item itself keeps its state.
	for (int p = items[index_of_id[p_id]].parent; p >= 0; p = items[p].parent) {
		_set_expanded(items[p].id, true);
	}
	const int index = get_index_for_id(p_id);
	set_selected_index(index);
	scroll_to_item(index);
}

int TreeView::get_selected_id() const {
	return get_id_for_index(get_selected_index());
}

void TreeView::gui_input(const Ref<InputEvent> &p_event) {
	Ref<InputEventMouseButton> mb = p_event;
	if (mb.is_valid() && mb->is_pressed() && mb->get_button_index() == MouseButton::LEFT) {
		const int index = _index_at(mb->get_position());
		Control *row = index >= 0 ? get_item_element(index) : nullptr;
		if (row != nullptr && row->has_meta(META_PARTS)) {
			const Array parts = row->get_meta(META_PARTS);
			TreeViewToggle *toggle = Object::cast_to<TreeViewToggle>(parts[1].get_validated_object());
			const Point2 global = get_global_transform().xform(mb->get_position());
			if (toggle != nullptr && toggle->get_has_children() && toggle->get_global_rect().grow(2).has_point(global)) {
				const int id = get_id_for_index(index);
				_set_expanded(id, !expanded.has(id));
				grab_focus();
				accept_event();
				return;
			}
		}
	}
	// Right opens the selected row, left closes it or moves to its parent, as in most tree controls.
	if (p_event.is_valid() && p_event->is_pressed() && has_focus() && get_selected_index() >= 0) {
		const int id = get_selected_id();
		if (p_event->is_action("ui_right", true) && has_children(id) && !expanded.has(id)) {
			_set_expanded(id, true);
			accept_event();
			return;
		}
		if (p_event->is_action("ui_left", true)) {
			if (expanded.has(id)) {
				_set_expanded(id, false);
			} else if (get_parent_id(id) >= 0) {
				set_selected_id(get_parent_id(id));
			}
			accept_event();
			return;
		}
	}
	ListView::gui_input(p_event);
}

void TreeView::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_root_items", "items"), &TreeView::set_root_items);
	ClassDB::bind_method(D_METHOD("get_root_items"), &TreeView::get_root_items);
	ClassDB::bind_method(D_METHOD("set_item_indent", "indent"), &TreeView::set_item_indent);
	ClassDB::bind_method(D_METHOD("get_item_indent"), &TreeView::get_item_indent);
	ClassDB::bind_method(D_METHOD("expand_item", "id", "expand_parents"), &TreeView::expand_item, DEFVAL(true));
	ClassDB::bind_method(D_METHOD("collapse_item", "id"), &TreeView::collapse_item);
	ClassDB::bind_method(D_METHOD("is_expanded", "id"), &TreeView::is_expanded);
	ClassDB::bind_method(D_METHOD("expand_all"), &TreeView::expand_all);
	ClassDB::bind_method(D_METHOD("collapse_all"), &TreeView::collapse_all);
	ClassDB::bind_method(D_METHOD("get_id_for_index", "index"), &TreeView::get_id_for_index);
	ClassDB::bind_method(D_METHOD("get_index_for_id", "id"), &TreeView::get_index_for_id);
	ClassDB::bind_method(D_METHOD("get_data_for_index", "index"), &TreeView::get_data_for_index);
	ClassDB::bind_method(D_METHOD("get_depth_for_index", "index"), &TreeView::get_depth_for_index);
	ClassDB::bind_method(D_METHOD("get_parent_id", "id"), &TreeView::get_parent_id);
	ClassDB::bind_method(D_METHOD("has_children", "id"), &TreeView::has_children);
	ClassDB::bind_method(D_METHOD("set_selected_id", "id"), &TreeView::set_selected_id);
	ClassDB::bind_method(D_METHOD("get_selected_id"), &TreeView::get_selected_id);

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "root_items", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_root_items", "get_root_items");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "item_indent", PROPERTY_HINT_RANGE, "0,100,1,or_greater"), "set_item_indent", "get_item_indent");
	ADD_SIGNAL(MethodInfo("item_expanded_changed", PropertyInfo(Variant::INT, "id"), PropertyInfo(Variant::BOOL, "expanded")));
}
