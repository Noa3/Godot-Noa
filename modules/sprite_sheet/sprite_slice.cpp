/**************************************************************************/
/*  sprite_slice.cpp                                                      */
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

#include "sprite_slice.h"

#include "core/object/class_db.h"

void SpriteSlice::set_slice_name(const String &p_name) {
	slice_name = p_name;
	emit_changed();
}

String SpriteSlice::get_slice_name() const {
	return slice_name;
}

void SpriteSlice::set_rect(const Rect2i &p_rect) {
	rect = p_rect;
	emit_changed();
}

Rect2i SpriteSlice::get_rect() const {
	return rect;
}

void SpriteSlice::set_pivot(const Vector2 &p_pivot) {
	pivot = p_pivot;
	emit_changed();
}

Vector2 SpriteSlice::get_pivot() const {
	return pivot;
}

void SpriteSlice::set_border(const Vector4i &p_border) {
	border = p_border;
	emit_changed();
}

Vector4i SpriteSlice::get_border() const {
	return border;
}

void SpriteSlice::set_outline(const PackedVector2Array &p_outline) {
	outline = p_outline;
	emit_changed();
}

PackedVector2Array SpriteSlice::get_outline() const {
	return outline;
}

void SpriteSlice::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_slice_name", "name"), &SpriteSlice::set_slice_name);
	ClassDB::bind_method(D_METHOD("get_slice_name"), &SpriteSlice::get_slice_name);
	ClassDB::bind_method(D_METHOD("set_rect", "rect"), &SpriteSlice::set_rect);
	ClassDB::bind_method(D_METHOD("get_rect"), &SpriteSlice::get_rect);
	ClassDB::bind_method(D_METHOD("set_pivot", "pivot"), &SpriteSlice::set_pivot);
	ClassDB::bind_method(D_METHOD("get_pivot"), &SpriteSlice::get_pivot);
	ClassDB::bind_method(D_METHOD("set_border", "border"), &SpriteSlice::set_border);
	ClassDB::bind_method(D_METHOD("get_border"), &SpriteSlice::get_border);
	ClassDB::bind_method(D_METHOD("set_outline", "outline"), &SpriteSlice::set_outline);
	ClassDB::bind_method(D_METHOD("get_outline"), &SpriteSlice::get_outline);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "slice_name"), "set_slice_name", "get_slice_name");
	ADD_PROPERTY(PropertyInfo(Variant::RECT2I, "rect", PROPERTY_HINT_NONE, "suffix:px"), "set_rect", "get_rect");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "pivot"), "set_pivot", "get_pivot");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR4I, "border", PROPERTY_HINT_NONE, "suffix:px"), "set_border", "get_border");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_VECTOR2_ARRAY, "outline"), "set_outline", "get_outline");
}
