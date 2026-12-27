/**************************************************************************/
/*  tile_rule_set.h                                                       */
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

#include "tile_rule.h"

#include "core/io/resource.h"
#include "core/templates/hash_set.h"

class TileMapLayer;

// A set of rules that picks the right tile of a group (grass edges, walls, roads...) from the
// neighbors, like Unity's Rule Tile. "This" means a neighbor cell that holds a tile of the same
// set: the tiles used by the rules and the default tile. Tiles are named by the 4 numbers
// Vector4i(source id, atlas x, atlas y, alternative tile).
class TileRuleSet : public Resource {
	GDCLASS(TileRuleSet, Resource);

	TypedArray<TileRule> rules;
	Vector4i default_tile = Vector4i(-1, -1, -1, 0);
	int seed = 0;

	mutable HashSet<Vector3i> members;
	mutable bool members_dirty = true;

	void _rule_changed();
	void _update_members() const;

protected:
	static void _bind_methods();

public:
	void set_rules(const TypedArray<TileRule> &p_rules);
	TypedArray<TileRule> get_rules() const;
	void set_default_tile(const Vector4i &p_tile);
	Vector4i get_default_tile() const;
	void set_seed(int p_seed);
	int get_seed() const;

	// True if a cell with this source id and atlas coordinates belongs to the set.
	bool is_member(int p_source_id, const Vector2i &p_atlas_coords) const;
	// The tile this set puts at the cell, as Vector4i(source id, atlas x, atlas y, alternative tile
	// with the flip and transpose flags). Vector4i(-1, -1, -1, 0) if the set has no tile for it.
	Vector4i resolve(const TileMapLayer *p_layer, const Vector2i &p_coords) const;
	// Resolves cells of the layer (all used cells of the set when empty) and sets the tiles that
	// differ. Returns the number of changed cells.
	int apply(TileMapLayer *p_layer, const TypedArray<Vector2i> &p_cells = TypedArray<Vector2i>()) const;

	TileRuleSet();
};
