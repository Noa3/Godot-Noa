/**************************************************************************/
/*  face_expression.cpp                                                   */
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

#include "face_expression.h"

#include "face_shapes.h"

#include "core/object/class_db.h"

void FaceExpression::set_weights(const Dictionary &p_weights) {
	weights = p_weights.duplicate();
	emit_changed();
}

Dictionary FaceExpression::get_weights() const {
	return weights;
}

void FaceExpression::set_weight(const String &p_shape, float p_weight) {
	// An ARKit channel is stored under its canonical name, whatever spelling was given.
	const int shape = FaceShapes::match_shape(p_shape);
	const String key = shape >= 0 ? FaceShapes::get_shape_name(shape) : p_shape;
	if (p_weight == 0.0f) {
		weights.erase(key);
	} else {
		weights[key] = p_weight;
	}
	emit_changed();
}

float FaceExpression::get_weight(const String &p_shape) const {
	const int shape = FaceShapes::match_shape(p_shape);
	const String key = shape >= 0 ? FaceShapes::get_shape_name(shape) : p_shape;
	return weights.get(key, 0.0f);
}

bool FaceExpression::has_shape(const String &p_shape) const {
	const int shape = FaceShapes::match_shape(p_shape);
	return weights.has(shape >= 0 ? FaceShapes::get_shape_name(shape) : p_shape);
}

void FaceExpression::erase_shape(const String &p_shape) {
	const int shape = FaceShapes::match_shape(p_shape);
	weights.erase(shape >= 0 ? FaceShapes::get_shape_name(shape) : p_shape);
	emit_changed();
}

void FaceExpression::clear() {
	weights.clear();
	emit_changed();
}

PackedStringArray FaceExpression::get_shape_names() const {
	PackedStringArray out;
	for (const Variant &key : weights.get_key_list()) {
		out.push_back(key);
	}
	return out;
}

Ref<FaceExpression> FaceExpression::get_mirrored() const {
	Ref<FaceExpression> out;
	out.instantiate();
	for (const Variant &key : weights.get_key_list()) {
		const String shape_name = key;
		const int shape = FaceShapes::match_shape(shape_name);
		const int mirrored = shape >= 0 ? FaceShapes::get_mirrored_shape(shape) : -1;
		out->weights[mirrored >= 0 ? FaceShapes::get_shape_name(mirrored) : shape_name] = weights[key];
	}
	return out;
}

Ref<FaceExpression> FaceExpression::blend_with(const Ref<FaceExpression> &p_other, float p_amount) const {
	ERR_FAIL_COND_V(p_other.is_null(), Ref<FaceExpression>());
	Ref<FaceExpression> out;
	out.instantiate();
	const float amount = CLAMP(p_amount, 0.0f, 1.0f);
	for (const Variant &key : weights.get_key_list()) {
		out->weights[key] = (float)weights[key] * (1.0f - amount);
	}
	for (const Variant &key : p_other->weights.get_key_list()) {
		out->weights[key] = (float)out->weights.get(key, 0.0f) + (float)p_other->weights[key] * amount;
	}
	return out;
}

PackedStringArray FaceExpression::get_preset_names() {
	PackedStringArray out;
	for (const String &n : FaceShapes::get_preset_names()) {
		out.push_back(n);
	}
	return out;
}

Ref<FaceExpression> FaceExpression::create_preset(const String &p_name) {
	ERR_FAIL_COND_V_MSG(!FaceShapes::has_preset(p_name), Ref<FaceExpression>(), vformat("Unknown face expression preset '%s'. See FaceExpression.get_preset_names().", p_name));
	Ref<FaceExpression> out;
	out.instantiate();
	for (const FaceShapes::ShapeWeight &sw : FaceShapes::get_preset(p_name)) {
		out->weights[FaceShapes::get_shape_name(sw.shape)] = sw.weight;
	}
	return out;
}

void FaceExpression::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_weights", "weights"), &FaceExpression::set_weights);
	ClassDB::bind_method(D_METHOD("get_weights"), &FaceExpression::get_weights);
	ClassDB::bind_method(D_METHOD("set_weight", "shape", "weight"), &FaceExpression::set_weight);
	ClassDB::bind_method(D_METHOD("get_weight", "shape"), &FaceExpression::get_weight);
	ClassDB::bind_method(D_METHOD("has_shape", "shape"), &FaceExpression::has_shape);
	ClassDB::bind_method(D_METHOD("erase_shape", "shape"), &FaceExpression::erase_shape);
	ClassDB::bind_method(D_METHOD("clear"), &FaceExpression::clear);
	ClassDB::bind_method(D_METHOD("get_shape_names"), &FaceExpression::get_shape_names);
	ClassDB::bind_method(D_METHOD("get_mirrored"), &FaceExpression::get_mirrored);
	ClassDB::bind_method(D_METHOD("blend_with", "other", "amount"), &FaceExpression::blend_with);
	ClassDB::bind_static_method("FaceExpression", D_METHOD("get_preset_names"), &FaceExpression::get_preset_names);
	ClassDB::bind_static_method("FaceExpression", D_METHOD("create_preset", "name"), &FaceExpression::create_preset);

	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "weights", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT), "set_weights", "get_weights");
}
