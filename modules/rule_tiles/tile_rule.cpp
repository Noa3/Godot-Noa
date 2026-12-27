/**************************************************************************/
/*  tile_rule.cpp                                                         */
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

#include "tile_rule.h"

#include "core/object/class_db.h"

void TileRule::set_neighbors(const PackedInt32Array &p_neighbors) {
	neighbors = p_neighbors;
	neighbors.resize(NEIGHBOR_COUNT);
	for (int i = 0; i < NEIGHBOR_COUNT; i++) {
		neighbors.write[i] = CLAMP(neighbors[i], 0, 2);
	}
	emit_changed();
}

PackedInt32Array TileRule::get_neighbors() const {
	return neighbors;
}

void TileRule::set_neighbor(int p_index, Neighbor p_value) {
	ERR_FAIL_INDEX(p_index, NEIGHBOR_COUNT);
	neighbors.write[p_index] = p_value;
	emit_changed();
}

TileRule::Neighbor TileRule::get_neighbor(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, NEIGHBOR_COUNT, NEIGHBOR_ANY);
	return Neighbor(neighbors[p_index]);
}

void TileRule::set_rule_transform(RuleTransform p_transform) {
	rule_transform = p_transform;
	emit_changed();
}

TileRule::RuleTransform TileRule::get_rule_transform() const {
	return rule_transform;
}

void TileRule::set_output_mode(OutputMode p_mode) {
	output_mode = p_mode;
	emit_changed();
}

TileRule::OutputMode TileRule::get_output_mode() const {
	return output_mode;
}

void TileRule::set_outputs(const TypedArray<Vector4i> &p_outputs) {
	outputs = p_outputs;
	emit_changed();
}

TypedArray<Vector4i> TileRule::get_outputs() const {
	return outputs;
}

void TileRule::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_neighbors", "neighbors"), &TileRule::set_neighbors);
	ClassDB::bind_method(D_METHOD("get_neighbors"), &TileRule::get_neighbors);
	ClassDB::bind_method(D_METHOD("set_neighbor", "index", "value"), &TileRule::set_neighbor);
	ClassDB::bind_method(D_METHOD("get_neighbor", "index"), &TileRule::get_neighbor);
	ClassDB::bind_method(D_METHOD("set_rule_transform", "transform"), &TileRule::set_rule_transform);
	ClassDB::bind_method(D_METHOD("get_rule_transform"), &TileRule::get_rule_transform);
	ClassDB::bind_method(D_METHOD("set_output_mode", "mode"), &TileRule::set_output_mode);
	ClassDB::bind_method(D_METHOD("get_output_mode"), &TileRule::get_output_mode);
	ClassDB::bind_method(D_METHOD("set_outputs", "outputs"), &TileRule::set_outputs);
	ClassDB::bind_method(D_METHOD("get_outputs"), &TileRule::get_outputs);

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_INT32_ARRAY, "neighbors"), "set_neighbors", "get_neighbors");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "rule_transform", PROPERTY_HINT_ENUM, "Fixed,Rotated,Mirror X,Mirror Y,Mirror XY"), "set_rule_transform", "get_rule_transform");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "output_mode", PROPERTY_HINT_ENUM, "Single,Random"), "set_output_mode", "get_output_mode");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "outputs", PROPERTY_HINT_TYPE_STRING, itos(Variant::VECTOR4I) + ":"), "set_outputs", "get_outputs");

	BIND_ENUM_CONSTANT(NEIGHBOR_ANY);
	BIND_ENUM_CONSTANT(NEIGHBOR_THIS);
	BIND_ENUM_CONSTANT(NEIGHBOR_NOT_THIS);

	BIND_ENUM_CONSTANT(TRANSFORM_FIXED);
	BIND_ENUM_CONSTANT(TRANSFORM_ROTATED);
	BIND_ENUM_CONSTANT(TRANSFORM_MIRROR_X);
	BIND_ENUM_CONSTANT(TRANSFORM_MIRROR_Y);
	BIND_ENUM_CONSTANT(TRANSFORM_MIRROR_XY);

	BIND_ENUM_CONSTANT(OUTPUT_SINGLE);
	BIND_ENUM_CONSTANT(OUTPUT_RANDOM);
}

TileRule::TileRule() {
	neighbors.resize(NEIGHBOR_COUNT);
	neighbors.fill(NEIGHBOR_ANY);
}
