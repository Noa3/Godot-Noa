/**************************************************************************/
/*  tile_rule.h                                                           */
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

#include "core/io/resource.h"
#include "core/variant/typed_array.h"

// One rule of a TileRuleSet, like a rule of Unity's Rule Tile: which of the 8 neighbors must be
// "this" tile or "not this" tile (or don't matter), and which tile(s) to place when it matches.
class TileRule : public Resource {
	GDCLASS(TileRule, Resource);

public:
	enum Neighbor {
		NEIGHBOR_ANY,
		NEIGHBOR_THIS,
		NEIGHBOR_NOT_THIS,
	};

	enum RuleTransform {
		TRANSFORM_FIXED, // Match the pattern as drawn.
		TRANSFORM_ROTATED, // Also match it rotated by 90, 180 and 270 degrees; the tile is rotated the same way.
		TRANSFORM_MIRROR_X, // Also match it mirrored left to right.
		TRANSFORM_MIRROR_Y, // Also match it mirrored top to bottom.
		TRANSFORM_MIRROR_XY, // Also match it mirrored both ways.
	};

	enum OutputMode {
		OUTPUT_SINGLE, // Always the first output.
		OUTPUT_RANDOM, // One of the outputs, chosen by the cell position.
	};

private:
	PackedInt32Array neighbors;
	RuleTransform rule_transform = TRANSFORM_FIXED;
	OutputMode output_mode = OUTPUT_SINGLE;
	TypedArray<Vector4i> outputs;

protected:
	static void _bind_methods();

public:
	static constexpr int NEIGHBOR_COUNT = 8;

	void set_neighbors(const PackedInt32Array &p_neighbors);
	PackedInt32Array get_neighbors() const;
	void set_neighbor(int p_index, Neighbor p_value);
	Neighbor get_neighbor(int p_index) const;

	void set_rule_transform(RuleTransform p_transform);
	RuleTransform get_rule_transform() const;
	void set_output_mode(OutputMode p_mode);
	OutputMode get_output_mode() const;
	void set_outputs(const TypedArray<Vector4i> &p_outputs);
	TypedArray<Vector4i> get_outputs() const;

	TileRule();
};

VARIANT_ENUM_CAST(TileRule::Neighbor);
VARIANT_ENUM_CAST(TileRule::RuleTransform);
VARIANT_ENUM_CAST(TileRule::OutputMode);
