/**************************************************************************/
/*  light_overview_panel.cpp                                              */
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

#ifdef TOOLS_ENABLED

#include "light_overview_panel.h"

#include "light_overview.h"

#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/check_box.h"
#include "scene/gui/color_picker.h"
#include "scene/gui/label.h"
#include "scene/gui/line_edit.h"
#include "scene/gui/option_button.h"
#include "scene/gui/spin_box.h"
#include "scene/gui/tree.h"

const char *LightOverviewPanel::_column_key(int p_column) {
	switch (p_column) {
		case COL_ENABLED:
			return "enabled";
		case COL_ENERGY:
			return "energy";
		case COL_COLOR:
			return "color";
		case COL_SHADOW:
			return "shadow";
		case COL_RANGE:
			return "range";
	}
	return "";
}

Array LightOverviewPanel::_selected_objects() const {
	Array out;
	TreeItem *item = tree->get_next_selected(nullptr);
	while (item) {
		out.push_back(ObjectDB::get_instance(ObjectID(uint64_t(item->get_metadata(0)))));
		item = tree->get_next_selected(item);
	}
	return out;
}

static String sort_key;
static bool sort_asc = true;

static bool _less(const Dictionary &p_a, const Dictionary &p_b, const String &p_key, bool p_ascending) {
	const Variant a = p_a.get(p_key, Variant());
	const Variant b = p_b.get(p_key, Variant());
	// Objects without the column go last.
	if (a.get_type() == Variant::NIL || b.get_type() == Variant::NIL) {
		return a.get_type() != Variant::NIL && b.get_type() == Variant::NIL;
	}
	if (a.get_type() == Variant::COLOR) {
		const Color ca = a, cb = b;
		return p_ascending ? ca.get_luminance() < cb.get_luminance() : ca.get_luminance() > cb.get_luminance();
	}
	if (a.get_type() == Variant::STRING) {
		return p_ascending ? String(a).naturalnocasecmp_to(String(b)) < 0 : String(a).naturalnocasecmp_to(String(b)) > 0;
	}
	return p_ascending ? double(a) < double(b) : double(a) > double(b);
}

struct SortLess {
	bool operator()(const Dictionary &p_a, const Dictionary &p_b) const {
		return _less(p_a, p_b, sort_key, sort_asc);
	}
};

void LightOverviewPanel::_rebuild() {
	refresh_queued = false;
	rebuilding = true;
	HashSet<uint64_t> selected;
	const Array previously_selected = _selected_objects();
	for (int i = 0; i < previously_selected.size(); i++) {
		Object *o = previously_selected[i];
		if (o) {
			selected.insert(o->get_instance_id());
		}
	}
	tree->clear();
	TreeItem *root = tree->create_item();

	Node *scene = EditorNode::get_singleton()->get_edited_scene();
	Array rows = LightOverview::collect(scene);
	const String text = search->get_text().strip_edges().to_lower();
	const int kind_filter = filter->get_selected();
	const char *kinds[] = { "", "light", "probe", "material" };

	Vector<Dictionary> list;
	for (int i = 0; i < rows.size(); i++) {
		Dictionary d = rows[i];
		if (kind_filter > 0 && String(d["kind"]) != kinds[kind_filter]) {
			continue;
		}
		if (!text.is_empty() && !String(d["name"]).to_lower().contains(text) && !String(d["type"]).to_lower().contains(text)) {
			continue;
		}
		list.push_back(d);
	}
	sort_key = sort_column == COL_NAME ? "name" : (sort_column == COL_TYPE ? "type" : String(_column_key(sort_column)));
	sort_asc = sort_ascending;
	list.sort_custom<SortLess>();

	for (const Dictionary &d : list) {
		TreeItem *item = tree->create_item(root);
		Object *obj = d["object"];
		item->set_metadata(0, int64_t(obj->get_instance_id()));
		item->set_text(COL_NAME, d["name"]);
		item->set_text(COL_TYPE, d["type"]);
		item->set_tooltip_text(COL_NAME, String(d["name"]));
		if (d.has("enabled")) {
			item->set_cell_mode(COL_ENABLED, TreeItem::CELL_MODE_CHECK);
			item->set_checked(COL_ENABLED, d["enabled"]);
			item->set_editable(COL_ENABLED, true);
		}
		if (d.has("shadow")) {
			item->set_cell_mode(COL_SHADOW, TreeItem::CELL_MODE_CHECK);
			item->set_checked(COL_SHADOW, d["shadow"]);
			item->set_editable(COL_SHADOW, true);
		}
		for (int col : { int(COL_ENERGY), int(COL_RANGE) }) {
			const String key = _column_key(col);
			if (d.has(key)) {
				item->set_cell_mode(col, TreeItem::CELL_MODE_RANGE);
				item->set_range_config(col, 0, 100000, 0.01);
				item->set_range(col, d[key]);
				item->set_editable(col, true);
			}
		}
		if (d.has("color")) {
			const Color c = d["color"];
			item->set_text(COL_COLOR, "#" + c.to_html(false));
			item->set_custom_bg_color(COL_COLOR, c);
			item->set_custom_color(COL_COLOR, c.get_luminance() > 0.5 ? Color(0, 0, 0) : Color(1, 1, 1));
		}
		if (selected.has(obj->get_instance_id())) {
			item->select(COL_NAME);
		}
	}
	status->set_text(vformat(TTR("%d of %d objects shown."), list.size(), rows.size()));
	rebuilding = false;
}

void LightOverviewPanel::_queue_refresh() {
	if (!refresh_queued) {
		refresh_queued = true;
		callable_mp(this, &LightOverviewPanel::_rebuild).call_deferred();
	}
}

void LightOverviewPanel::_item_edited() {
	if (rebuilding) {
		return;
	}
	TreeItem *item = tree->get_edited();
	const int col = tree->get_edited_column();
	if (!item || col < COL_ENABLED || col >= COL_MAX) {
		return;
	}
	Variant value;
	if (col == COL_ENABLED || col == COL_SHADOW) {
		value = item->is_checked(col);
	} else {
		value = item->get_range(col);
	}
	// Editing a selected row edits all selected rows, like changing several objects in an inspector.
	Array targets;
	if (item->is_selected(COL_NAME) || item->is_selected(col)) {
		targets = _selected_objects();
	}
	Object *own = ObjectDB::get_instance(ObjectID(uint64_t(item->get_metadata(0))));
	if (own && !targets.has(own)) {
		targets.push_back(own);
	}
	LightOverview::apply(targets, _column_key(col), value, false, EditorNode::get_singleton()->get_edited_scene());
	_queue_refresh();
}

void LightOverviewPanel::_column_title_clicked(int p_column, int p_button) {
	if (p_column == sort_column) {
		sort_ascending = !sort_ascending;
	} else {
		sort_column = p_column;
		sort_ascending = true;
	}
	_rebuild();
}

void LightOverviewPanel::_item_activated() {
	TreeItem *item = tree->get_selected();
	if (!item) {
		return;
	}
	Object *obj = ObjectDB::get_instance(ObjectID(uint64_t(item->get_metadata(0))));
	if (obj) {
		EditorNode::get_singleton()->push_item(obj);
	}
}

void LightOverviewPanel::_bulk_column_changed(int p_index) {
	const int col = bulk_column->get_item_id(p_index);
	bulk_check->set_visible(col == COL_ENABLED || col == COL_SHADOW);
	bulk_number->set_visible(col == COL_ENERGY || col == COL_RANGE);
	bulk_multiply->set_visible(col == COL_ENERGY || col == COL_RANGE);
	bulk_color->set_visible(col == COL_COLOR);
}

void LightOverviewPanel::_apply_bulk() {
	const Array targets = _selected_objects();
	if (targets.is_empty()) {
		status->set_text(TTR("Select rows first (Ctrl or Shift for several)."));
		return;
	}
	const int col = bulk_column->get_item_id(bulk_column->get_selected());
	Variant value;
	bool multiply = false;
	if (col == COL_ENABLED || col == COL_SHADOW) {
		value = bulk_check->is_pressed();
	} else if (col == COL_COLOR) {
		value = bulk_color->get_pick_color();
	} else {
		value = bulk_number->get_value();
		multiply = bulk_multiply->is_pressed();
	}
	const int changed = LightOverview::apply(targets, _column_key(col), value, multiply, EditorNode::get_singleton()->get_edited_scene());
	_rebuild();
	status->set_text(vformat(TTR("Changed %d objects. Undo reverts all of them."), changed));
}

void LightOverviewPanel::_select_all() {
	TreeItem *item = tree->get_root() ? tree->get_root()->get_first_child() : nullptr;
	while (item) {
		item->select(COL_NAME);
		item = item->get_next();
	}
}

void LightOverviewPanel::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			EditorNode::get_singleton()->connect("scene_changed", callable_mp(this, &LightOverviewPanel::_queue_refresh));
			EditorUndoRedoManager::get_singleton()->connect("version_changed", callable_mp(this, &LightOverviewPanel::_queue_refresh));
		} break;
		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_visible_in_tree()) {
				_queue_refresh();
			}
		} break;
	}
}

void LightOverviewPanel::_bind_methods() {
	ClassDB::bind_method(D_METHOD("refresh"), &LightOverviewPanel::_rebuild);
}

LightOverviewPanel::LightOverviewPanel() {
	set_name(TTRC("Light Overview"));
	set_icon_name("PointLight3D");
	set_default_slot(EditorDock::DOCK_SLOT_BOTTOM);
	set_available_layouts(EditorDock::DOCK_LAYOUT_VERTICAL | EditorDock::DOCK_LAYOUT_HORIZONTAL | EditorDock::DOCK_LAYOUT_FLOATING);
	set_global(false);
	set_transient(true);

	VBoxContainer *vb = memnew(VBoxContainer);
	add_child(vb);

	HBoxContainer *top = memnew(HBoxContainer);
	vb->add_child(top);
	search = memnew(LineEdit);
	search->set_placeholder(TTR("Search lights, probes and materials"));
	search->set_clear_button_enabled(true);
	search->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	search->connect("text_changed", callable_mp(this, &LightOverviewPanel::_queue_refresh).unbind(1));
	top->add_child(search);
	filter = memnew(OptionButton);
	filter->add_item(TTR("All"));
	filter->add_item(TTR("Lights"));
	filter->add_item(TTR("Reflection Probes"));
	filter->add_item(TTR("Emissive Materials"));
	filter->connect("item_selected", callable_mp(this, &LightOverviewPanel::_queue_refresh).unbind(1));
	top->add_child(filter);
	Button *refresh = memnew(Button(TTR("Refresh")));
	refresh->connect(SceneStringName(pressed), callable_mp(this, &LightOverviewPanel::_rebuild));
	top->add_child(refresh);

	tree = memnew(Tree);
	tree->set_columns(COL_MAX);
	tree->set_column_titles_visible(true);
	const char *titles[] = { TTRC("Name"), TTRC("Type"), TTRC("On"), TTRC("Energy"), TTRC("Color"), TTRC("Shadows"), TTRC("Range") };
	for (int i = 0; i < COL_MAX; i++) {
		tree->set_column_title(i, TTR(titles[i]));
		tree->set_column_expand(i, i == COL_NAME);
		if (i >= COL_ENABLED) {
			tree->set_column_custom_minimum_width(i, (i == COL_COLOR ? 90 : 70) * EDSCALE);
		}
	}
	tree->set_column_expand(COL_TYPE, false);
	tree->set_column_custom_minimum_width(COL_TYPE, 130 * EDSCALE);
	tree->set_hide_root(true);
	tree->set_select_mode(Tree::SELECT_MULTI);
	tree->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	tree->connect("item_edited", callable_mp(this, &LightOverviewPanel::_item_edited));
	tree->connect("column_title_clicked", callable_mp(this, &LightOverviewPanel::_column_title_clicked));
	tree->connect("item_activated", callable_mp(this, &LightOverviewPanel::_item_activated));
	vb->add_child(tree);

	HBoxContainer *bulk = memnew(HBoxContainer);
	vb->add_child(bulk);
	bulk->add_child(memnew(Label(TTR("Selected rows:"))));
	bulk_column = memnew(OptionButton);
	bulk_column->add_item(TTR("On"), COL_ENABLED);
	bulk_column->add_item(TTR("Energy"), COL_ENERGY);
	bulk_column->add_item(TTR("Color"), COL_COLOR);
	bulk_column->add_item(TTR("Shadows"), COL_SHADOW);
	bulk_column->add_item(TTR("Range"), COL_RANGE);
	bulk_column->connect("item_selected", callable_mp(this, &LightOverviewPanel::_bulk_column_changed));
	bulk->add_child(bulk_column);
	bulk_check = memnew(CheckBox);
	bulk_check->set_text(TTR("Enabled"));
	bulk_check->set_pressed(true);
	bulk->add_child(bulk_check);
	bulk_number = memnew(SpinBox);
	bulk_number->set_min(0);
	bulk_number->set_max(100000);
	bulk_number->set_step(0.01);
	bulk_number->set_value(1);
	bulk->add_child(bulk_number);
	bulk_multiply = memnew(CheckBox);
	bulk_multiply->set_text(TTR("Multiply"));
	bulk_multiply->set_tooltip_text(TTR("Multiplies the current values instead of setting them."));
	bulk->add_child(bulk_multiply);
	bulk_color = memnew(ColorPickerButton);
	bulk_color->set_custom_minimum_size(Size2(60, 0) * EDSCALE);
	bulk->add_child(bulk_color);
	Button *apply = memnew(Button(TTR("Apply")));
	apply->connect(SceneStringName(pressed), callable_mp(this, &LightOverviewPanel::_apply_bulk));
	bulk->add_child(apply);
	Button *all = memnew(Button(TTR("Select All")));
	all->connect(SceneStringName(pressed), callable_mp(this, &LightOverviewPanel::_select_all));
	bulk->add_child(all);
	_bulk_column_changed(0);

	status = memnew(Label);
	vb->add_child(status);
}

void LightOverviewPlugin::register_classes() {
	GDREGISTER_ABSTRACT_CLASS(LightOverview);
	GDREGISTER_ABSTRACT_CLASS(LightOverviewPanel);
}

void LightOverviewPlugin::_open() {
	panel->make_visible();
}

LightOverviewPlugin::LightOverviewPlugin() {
	panel = memnew(LightOverviewPanel);
	panel->set_custom_minimum_size(Size2(0, 220) * EDSCALE);
	EditorDockManager::get_singleton()->add_dock(panel);
	panel->close();
	add_tool_menu_item(TTRC("Light Overview..."), callable_mp(this, &LightOverviewPlugin::_open));
}

LightOverviewPlugin::~LightOverviewPlugin() {
	remove_tool_menu_item(TTRC("Light Overview..."));
}

#endif // TOOLS_ENABLED
