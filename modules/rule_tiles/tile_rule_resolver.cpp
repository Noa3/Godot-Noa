/**************************************************************************/
/*  tile_rule_resolver.cpp                                                */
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

#include "tile_rule_resolver.h"

#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/string/translation_server.h"

#include "modules/tilemap/tile_map_layer.h"

TileMapLayer *TileRuleResolver::_get_layer() const {
	return Object::cast_to<TileMapLayer>(get_parent());
}

Ref<TileRuleSet> TileRuleResolver::_find_set(TileMapLayer *p_layer, const Vector2i &p_coords) const {
	const int source = p_layer->get_cell_source_id(p_coords);
	if (source < 0) {
		return Ref<TileRuleSet>();
	}
	const Vector2i atlas = p_layer->get_cell_atlas_coords(p_coords);
	for (int i = 0; i < rule_sets.size(); i++) {
		Ref<TileRuleSet> rule_set = rule_sets[i];
		if (rule_set.is_valid() && rule_set->is_member(source, atlas)) {
			return rule_set;
		}
	}
	return Ref<TileRuleSet>();
}

void TileRuleResolver::_on_cells_updated(const TypedArray<Vector2i> &p_coords, bool p_forced_cleanup) {
	TileMapLayer *layer = _get_layer();
	if (!enabled || resolving || p_forced_cleanup || !layer || rule_sets.is_empty()) {
		return;
	}
	// The changed cells and their neighbors: a new tile changes which rule fits next to it.
	HashSet<Vector2i> affected;
	for (int i = 0; i < p_coords.size(); i++) {
		const Vector2i c = p_coords[i];
		for (int y = -1; y <= 1; y++) {
			for (int x = -1; x <= 1; x++) {
				affected.insert(c + Vector2i(x, y));
			}
		}
	}
	resolving = true;
	for (const Vector2i &c : affected) {
		Ref<TileRuleSet> rule_set = _find_set(layer, c);
		if (rule_set.is_null()) {
			continue;
		}
		const Vector4i tile = rule_set->resolve(layer, c);
		if (tile.x < 0) {
			continue;
		}
		if (tile.x != layer->get_cell_source_id(c) || Vector2i(tile.y, tile.z) != layer->get_cell_atlas_coords(c) || tile.w != layer->get_cell_alternative_tile(c)) {
			layer->set_cell(c, tile.x, Vector2i(tile.y, tile.z), tile.w);
		}
	}
	resolving = false;
}

void TileRuleResolver::_on_sets_changed() {
	if (is_inside_tree() && enabled) {
		callable_mp(this, &TileRuleResolver::resolve_all).call_deferred();
	}
}

int TileRuleResolver::resolve_all() {
	TileMapLayer *layer = _get_layer();
	if (!layer || rule_sets.is_empty()) {
		return 0;
	}
	const TypedArray<Vector2i> cells = layer->get_used_cells();
	int changed = 0;
	resolving = true;
	for (int i = 0; i < cells.size(); i++) {
		const Vector2i c = cells[i];
		Ref<TileRuleSet> rule_set = _find_set(layer, c);
		if (rule_set.is_null()) {
			continue;
		}
		const Vector4i tile = rule_set->resolve(layer, c);
		if (tile.x < 0) {
			continue;
		}
		if (tile.x != layer->get_cell_source_id(c) || Vector2i(tile.y, tile.z) != layer->get_cell_atlas_coords(c) || tile.w != layer->get_cell_alternative_tile(c)) {
			layer->set_cell(c, tile.x, Vector2i(tile.y, tile.z), tile.w);
			changed++;
		}
	}
	resolving = false;
	return changed;
}

void TileRuleResolver::set_rule_sets(const TypedArray<TileRuleSet> &p_rule_sets) {
	for (int i = 0; i < rule_sets.size(); i++) {
		Ref<TileRuleSet> rule_set = rule_sets[i];
		if (rule_set.is_valid()) {
			rule_set->disconnect_changed(callable_mp(this, &TileRuleResolver::_on_sets_changed));
		}
	}
	rule_sets = p_rule_sets;
	for (int i = 0; i < rule_sets.size(); i++) {
		Ref<TileRuleSet> rule_set = rule_sets[i];
		if (rule_set.is_valid()) {
			rule_set->connect_changed(callable_mp(this, &TileRuleResolver::_on_sets_changed));
		}
	}
	_on_sets_changed();
}

TypedArray<TileRuleSet> TileRuleResolver::get_rule_sets() const {
	return rule_sets;
}

void TileRuleResolver::set_enabled(bool p_enabled) {
	enabled = p_enabled;
	_on_sets_changed();
}

bool TileRuleResolver::is_enabled() const {
	return enabled;
}

void TileRuleResolver::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			TileMapLayer *layer = _get_layer();
			if (layer) {
				layer->connect(SNAME("cells_updated"), callable_mp(this, &TileRuleResolver::_on_cells_updated));
				_on_sets_changed();
			}
		} break;
		case NOTIFICATION_EXIT_TREE: {
			TileMapLayer *layer = _get_layer();
			if (layer && layer->is_connected(SNAME("cells_updated"), callable_mp(this, &TileRuleResolver::_on_cells_updated))) {
				layer->disconnect(SNAME("cells_updated"), callable_mp(this, &TileRuleResolver::_on_cells_updated));
			}
		} break;
	}
}

PackedStringArray TileRuleResolver::get_configuration_warnings() const {
	PackedStringArray warnings = Node::get_configuration_warnings();
	if (!_get_layer()) {
		warnings.push_back(RTR("A TileRuleResolver only works as a child of a TileMapLayer."));
	}
	return warnings;
}

void TileRuleResolver::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_rule_sets", "rule_sets"), &TileRuleResolver::set_rule_sets);
	ClassDB::bind_method(D_METHOD("get_rule_sets"), &TileRuleResolver::get_rule_sets);
	ClassDB::bind_method(D_METHOD("set_enabled", "enabled"), &TileRuleResolver::set_enabled);
	ClassDB::bind_method(D_METHOD("is_enabled"), &TileRuleResolver::is_enabled);
	ClassDB::bind_method(D_METHOD("resolve_all"), &TileRuleResolver::resolve_all);

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "rule_sets", PROPERTY_HINT_TYPE_STRING, itos(Variant::OBJECT) + "/" + itos(PROPERTY_HINT_RESOURCE_TYPE) + ":TileRuleSet"), "set_rule_sets", "get_rule_sets");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
}
