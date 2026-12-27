/**************************************************************************/
/*  tile_rule_editor.cpp                                                  */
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

#include "tile_rule_editor.h"

#include "../tile_rule.h"

#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/grid_container.h"
#include "scene/gui/label.h"

class TileRuleNeighborGrid : public VBoxContainer {
	GDCLASS(TileRuleNeighborGrid, VBoxContainer);

	ObjectID rule_id;
	Button *cells[TileRule::NEIGHBOR_COUNT] = {};

	TileRule *_get_rule() const {
		return Object::cast_to<TileRule>(ObjectDB::get_instance(rule_id));
	}

	void _refresh() {
		TileRule *rule = _get_rule();
		if (!rule) {
			return;
		}
		for (int i = 0; i < TileRule::NEIGHBOR_COUNT; i++) {
			switch (rule->get_neighbor(i)) {
				case TileRule::NEIGHBOR_THIS:
					cells[i]->set_button_icon(get_editor_theme_icon(SNAME("StatusSuccess")));
					cells[i]->set_tooltip_text(TTR("This tile. Click to change."));
					break;
				case TileRule::NEIGHBOR_NOT_THIS:
					cells[i]->set_button_icon(get_editor_theme_icon(SNAME("StatusError")));
					cells[i]->set_tooltip_text(TTR("Not this tile. Click to change."));
					break;
				default:
					cells[i]->set_button_icon(Ref<Texture2D>());
					cells[i]->set_tooltip_text(TTR("Doesn't matter. Click to change."));
					break;
			}
		}
	}

	void _cycle(int p_index) {
		TileRule *rule = _get_rule();
		if (!rule) {
			return;
		}
		const PackedInt32Array old_neighbors = rule->get_neighbors();
		PackedInt32Array new_neighbors = old_neighbors;
		new_neighbors.write[p_index] = (old_neighbors[p_index] + 1) % 3;
		EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
		undo_redo->create_action(TTR("Change Rule Neighbor"));
		undo_redo->add_do_property(rule, "neighbors", new_neighbors);
		undo_redo->add_undo_property(rule, "neighbors", old_neighbors);
		undo_redo->commit_action();
	}

protected:
	void _notification(int p_what) {
		if (p_what == NOTIFICATION_ENTER_TREE || p_what == NOTIFICATION_THEME_CHANGED) {
			_refresh();
		}
	}

public:
	TileRuleNeighborGrid(TileRule *p_rule) {
		rule_id = p_rule->get_instance_id();

		Label *header = memnew(Label);
		header->set_text(TTR("Neighbors"));
		header->set_tooltip_text(TTR("Which of the 8 neighbors must be this tile (check) or something else (cross) for the rule to match."));
		add_child(header);

		GridContainer *grid = memnew(GridContainer);
		grid->set_columns(3);
		add_child(grid);
		// Same order as TileRule::neighbors: the middle square is the tile itself.
		int index = 0;
		for (int i = 0; i < 9; i++) {
			if (i == 4) {
				Label *center = memnew(Label);
				center->set_text(TTR("Tile"));
				center->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
				center->set_custom_minimum_size(Size2(48, 32));
				grid->add_child(center);
				continue;
			}
			Button *cell = memnew(Button);
			cell->set_custom_minimum_size(Size2(48, 32));
			cell->set_icon_alignment(HORIZONTAL_ALIGNMENT_CENTER);
			cell->connect(SceneStringName(pressed), callable_mp(this, &TileRuleNeighborGrid::_cycle).bind(index));
			grid->add_child(cell);
			cells[index++] = cell;
		}
		p_rule->connect_changed(callable_mp(this, &TileRuleNeighborGrid::_refresh));
	}
};

bool TileRuleInspectorPlugin::can_handle(Object *p_object) {
	return Object::cast_to<TileRule>(p_object) != nullptr;
}

bool TileRuleInspectorPlugin::parse_property(Object *p_object, const Variant::Type p_type, const String &p_path, const PropertyHint p_hint, const String &p_hint_text, const BitField<PropertyUsageFlags> p_usage, const bool p_wide) {
	if (p_path == "neighbors") {
		TileRule *rule = Object::cast_to<TileRule>(p_object);
		if (rule) {
			add_custom_control(memnew(TileRuleNeighborGrid(rule)));
			return true; // Replaces the plain array editor.
		}
	}
	return false;
}

void TileRuleEditorPlugin::register_classes() {
	GDREGISTER_ABSTRACT_CLASS(TileRuleNeighborGrid);
}

TileRuleEditorPlugin::TileRuleEditorPlugin() {
	inspector_plugin.instantiate();
	add_inspector_plugin(inspector_plugin);
}

TileRuleEditorPlugin::~TileRuleEditorPlugin() {
	remove_inspector_plugin(inspector_plugin);
}

#endif // TOOLS_ENABLED
