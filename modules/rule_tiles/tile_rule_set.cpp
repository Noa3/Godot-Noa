/**************************************************************************/
/*  tile_rule_set.cpp                                                     */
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

#include "tile_rule_set.h"

#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/templates/hashfuncs.h"

#include "modules/tilemap/tile_map_layer.h"
#include "modules/tilemap/tile_set.h"

namespace {

// The neighbors in the order of TileRule::neighbors, y pointing down:
// top left, top, top right, left, right, bottom left, bottom, bottom right.
// This is also the order of the neighbor list of Unity's Rule Tile.
const Vector2i NEIGHBOR_OFFSETS[TileRule::NEIGHBOR_COUNT] = {
	Vector2i(-1, -1), Vector2i(0, -1), Vector2i(1, -1),
	Vector2i(-1, 0), Vector2i(1, 0),
	Vector2i(-1, 1), Vector2i(0, 1), Vector2i(1, 1)
};

int offset_to_index(const Vector2i &p_offset) {
	for (int i = 0; i < TileRule::NEIGHBOR_COUNT; i++) {
		if (NEIGHBOR_OFFSETS[i] == p_offset) {
			return i;
		}
	}
	return -1;
}

// One way to read a rule: the offset of the cell that is tested for each pattern position, and
// the flags that turn the output tile the same way.
struct Variant_ {
	int flip_x; // 1: mirror the offsets left to right.
	int flip_y;
	int rotation; // Quarter turns clockwise, applied after the mirroring.
	int tile_flags;
};

Vector2i transform_offset(const Vector2i &p_offset, const Variant_ &p_variant) {
	Vector2i o = p_offset;
	if (p_variant.flip_x) {
		o.x = -o.x;
	}
	if (p_variant.flip_y) {
		o.y = -o.y;
	}
	for (int i = 0; i < p_variant.rotation; i++) {
		o = Vector2i(-o.y, o.x); // Clockwise with y pointing down.
	}
	return o;
}

constexpr int FLAG_H = TileSetAtlasSource::TRANSFORM_FLIP_H;
constexpr int FLAG_V = TileSetAtlasSource::TRANSFORM_FLIP_V;
constexpr int FLAG_T = TileSetAtlasSource::TRANSFORM_TRANSPOSE;

// The order matters: the first variant that matches wins.
int get_variants(TileRule::RuleTransform p_transform, Variant_ *r_variants) {
	int n = 0;
	r_variants[n++] = { 0, 0, 0, 0 };
	switch (p_transform) {
		case TileRule::TRANSFORM_ROTATED:
			r_variants[n++] = { 0, 0, 1, FLAG_T | FLAG_H };
			r_variants[n++] = { 0, 0, 2, FLAG_H | FLAG_V };
			r_variants[n++] = { 0, 0, 3, FLAG_T | FLAG_V };
			break;
		case TileRule::TRANSFORM_MIRROR_X:
			r_variants[n++] = { 1, 0, 0, FLAG_H };
			break;
		case TileRule::TRANSFORM_MIRROR_Y:
			r_variants[n++] = { 0, 1, 0, FLAG_V };
			break;
		case TileRule::TRANSFORM_MIRROR_XY:
			r_variants[n++] = { 1, 0, 0, FLAG_H };
			r_variants[n++] = { 0, 1, 0, FLAG_V };
			r_variants[n++] = { 1, 1, 0, FLAG_H | FLAG_V };
			break;
		default:
			break;
	}
	return n;
}

uint32_t position_hash(const Vector2i &p_coords, int p_seed) {
	uint32_t h = hash_murmur3_one_32((uint32_t)p_coords.x);
	h = hash_murmur3_one_32((uint32_t)p_coords.y, h);
	h = hash_murmur3_one_32((uint32_t)p_seed, h);
	return hash_fmix32(h);
}

} // namespace

void TileRuleSet::_rule_changed() {
	members_dirty = true;
	emit_changed();
}

void TileRuleSet::_update_members() const {
	members.clear();
	if (default_tile.x >= 0) {
		members.insert(Vector3i(default_tile.x, default_tile.y, default_tile.z));
	}
	for (int i = 0; i < rules.size(); i++) {
		Ref<TileRule> rule = rules[i];
		if (rule.is_null()) {
			continue;
		}
		const TypedArray<Vector4i> outputs = rule->get_outputs();
		for (int j = 0; j < outputs.size(); j++) {
			const Vector4i out = outputs[j];
			if (out.x >= 0) {
				members.insert(Vector3i(out.x, out.y, out.z));
			}
		}
	}
	members_dirty = false;
}

void TileRuleSet::set_rules(const TypedArray<TileRule> &p_rules) {
	for (int i = 0; i < rules.size(); i++) {
		Ref<TileRule> rule = rules[i];
		if (rule.is_valid()) {
			rule->disconnect_changed(callable_mp(this, &TileRuleSet::_rule_changed));
		}
	}
	rules = p_rules;
	for (int i = 0; i < rules.size(); i++) {
		Ref<TileRule> rule = rules[i];
		if (rule.is_valid()) {
			rule->connect_changed(callable_mp(this, &TileRuleSet::_rule_changed));
		}
	}
	_rule_changed();
}

TypedArray<TileRule> TileRuleSet::get_rules() const {
	return rules;
}

void TileRuleSet::set_default_tile(const Vector4i &p_tile) {
	default_tile = p_tile;
	_rule_changed();
}

Vector4i TileRuleSet::get_default_tile() const {
	return default_tile;
}

void TileRuleSet::set_seed(int p_seed) {
	seed = p_seed;
	emit_changed();
}

int TileRuleSet::get_seed() const {
	return seed;
}

bool TileRuleSet::is_member(int p_source_id, const Vector2i &p_atlas_coords) const {
	if (members_dirty) {
		_update_members();
	}
	return members.has(Vector3i(p_source_id, p_atlas_coords.x, p_atlas_coords.y));
}

Vector4i TileRuleSet::resolve(const TileMapLayer *p_layer, const Vector2i &p_coords) const {
	ERR_FAIL_NULL_V(p_layer, Vector4i(-1, -1, -1, 0));

	bool is_this[TileRule::NEIGHBOR_COUNT];
	for (int i = 0; i < TileRule::NEIGHBOR_COUNT; i++) {
		const Vector2i cell = p_coords + NEIGHBOR_OFFSETS[i];
		const int source = p_layer->get_cell_source_id(cell);
		is_this[i] = source >= 0 && is_member(source, p_layer->get_cell_atlas_coords(cell));
	}

	for (int r = 0; r < rules.size(); r++) {
		Ref<TileRule> rule = rules[r];
		if (rule.is_null()) {
			continue;
		}
		const TypedArray<Vector4i> outputs = rule->get_outputs();
		if (outputs.is_empty()) {
			continue;
		}
		const PackedInt32Array pattern = rule->get_neighbors();

		Variant_ variants[4];
		const int variant_count = get_variants(rule->get_rule_transform(), variants);
		for (int v = 0; v < variant_count; v++) {
			bool matches = true;
			for (int i = 0; i < TileRule::NEIGHBOR_COUNT && matches; i++) {
				if (pattern[i] == TileRule::NEIGHBOR_ANY) {
					continue;
				}
				const int tested = offset_to_index(transform_offset(NEIGHBOR_OFFSETS[i], variants[v]));
				if (tested < 0) {
					matches = false;
					break;
				}
				matches = (pattern[i] == TileRule::NEIGHBOR_THIS) == is_this[tested];
			}
			if (!matches) {
				continue;
			}
			int pick = 0;
			if (rule->get_output_mode() == TileRule::OUTPUT_RANDOM && outputs.size() > 1) {
				pick = position_hash(p_coords, seed) % outputs.size();
			}
			Vector4i tile = outputs[pick];
			tile.w |= variants[v].tile_flags;
			return tile;
		}
	}

	if (default_tile.x >= 0) {
		return default_tile;
	}
	return Vector4i(-1, -1, -1, 0);
}

int TileRuleSet::apply(TileMapLayer *p_layer, const TypedArray<Vector2i> &p_cells) const {
	ERR_FAIL_NULL_V(p_layer, 0);
	TypedArray<Vector2i> cells = p_cells.is_empty() ? p_layer->get_used_cells() : p_cells;
	int changed = 0;
	for (int i = 0; i < cells.size(); i++) {
		const Vector2i coords = cells[i];
		const int source = p_layer->get_cell_source_id(coords);
		if (source < 0 || !is_member(source, p_layer->get_cell_atlas_coords(coords))) {
			continue;
		}
		const Vector4i tile = resolve(p_layer, coords);
		if (tile.x < 0) {
			continue;
		}
		if (tile.x != source || Vector2i(tile.y, tile.z) != p_layer->get_cell_atlas_coords(coords) || tile.w != p_layer->get_cell_alternative_tile(coords)) {
			p_layer->set_cell(coords, tile.x, Vector2i(tile.y, tile.z), tile.w);
			changed++;
		}
	}
	return changed;
}

void TileRuleSet::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_rules", "rules"), &TileRuleSet::set_rules);
	ClassDB::bind_method(D_METHOD("get_rules"), &TileRuleSet::get_rules);
	ClassDB::bind_method(D_METHOD("set_default_tile", "tile"), &TileRuleSet::set_default_tile);
	ClassDB::bind_method(D_METHOD("get_default_tile"), &TileRuleSet::get_default_tile);
	ClassDB::bind_method(D_METHOD("set_seed", "seed"), &TileRuleSet::set_seed);
	ClassDB::bind_method(D_METHOD("get_seed"), &TileRuleSet::get_seed);
	ClassDB::bind_method(D_METHOD("is_member", "source_id", "atlas_coords"), &TileRuleSet::is_member);
	ClassDB::bind_method(D_METHOD("resolve", "layer", "coords"), &TileRuleSet::resolve);
	ClassDB::bind_method(D_METHOD("apply", "layer", "cells"), &TileRuleSet::apply, DEFVAL(TypedArray<Vector2i>()));

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "rules", PROPERTY_HINT_TYPE_STRING, itos(Variant::OBJECT) + "/" + itos(PROPERTY_HINT_RESOURCE_TYPE) + ":TileRule"), "set_rules", "get_rules");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR4I, "default_tile"), "set_default_tile", "get_default_tile");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "seed"), "set_seed", "get_seed");
}

TileRuleSet::TileRuleSet() {
}
