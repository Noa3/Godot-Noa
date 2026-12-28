/**************************************************************************/
/*  tile_rule_resolver.h                                                  */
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

#include "tile_rule_set.h"

#include "scene/main/node.h"

class TileMapLayer;

// Put it under a TileMapLayer. Whenever cells of the layer change, the tiles that belong to one of
// its rule sets are replaced by the tile the rules pick for them, and so are their neighbors.
// Paint with the default tile of a set and the edges, corners and variants appear by themselves.
class TileRuleResolver : public Node {
	GDCLASS(TileRuleResolver, Node);

	TypedArray<TileRuleSet> rule_sets;
	bool enabled = true;
	bool resolving = false;

	TileMapLayer *_get_layer() const;
	Ref<TileRuleSet> _find_set(TileMapLayer *p_layer, const Vector2i &p_coords) const;
	void _on_cells_updated(const TypedArray<Vector2i> &p_coords, bool p_forced_cleanup);
	void _on_sets_changed();

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_rule_sets(const TypedArray<TileRuleSet> &p_rule_sets);
	TypedArray<TileRuleSet> get_rule_sets() const;
	void set_enabled(bool p_enabled);
	bool is_enabled() const;

	// Resolves every cell of the layer. Returns the number of cells that changed.
	int resolve_all();

	PackedStringArray get_configuration_warnings() const override;
};
