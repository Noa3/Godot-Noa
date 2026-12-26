/**************************************************************************/
/*  post_process_overrides.cpp                                            */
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

#include "post_process_overrides.h"

#include "core/object/class_db.h"

void PostProcessOverride::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_active", "active"), &PostProcessOverride::set_active);
	ClassDB::bind_method(D_METHOD("is_active"), &PostProcessOverride::is_active);
	ClassDB::bind_method(D_METHOD("set_intensity", "intensity"), &PostProcessOverride::set_intensity);
	ClassDB::bind_method(D_METHOD("get_intensity"), &PostProcessOverride::get_intensity);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "active"), "set_active", "is_active");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "intensity", PROPERTY_HINT_RANGE, "0,1,0.01,or_greater"), "set_intensity", "get_intensity");
}

void PostProcessOverride::set_active(bool p_active) {
	active = p_active;
	emit_changed();
}

bool PostProcessOverride::is_active() const {
	return active;
}

void PostProcessOverride::set_intensity(float p_intensity) {
	intensity = MAX(p_intensity, 0.0f);
	emit_changed();
}

float PostProcessOverride::get_intensity() const {
	return intensity;
}

/* Vignette */

void PostProcessVignette::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_smoothness", "smoothness"), &PostProcessVignette::set_smoothness);
	ClassDB::bind_method(D_METHOD("get_smoothness"), &PostProcessVignette::get_smoothness);
	ClassDB::bind_method(D_METHOD("set_roundness", "roundness"), &PostProcessVignette::set_roundness);
	ClassDB::bind_method(D_METHOD("get_roundness"), &PostProcessVignette::get_roundness);
	ClassDB::bind_method(D_METHOD("set_color", "color"), &PostProcessVignette::set_color);
	ClassDB::bind_method(D_METHOD("get_color"), &PostProcessVignette::get_color);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "smoothness", PROPERTY_HINT_RANGE, "0.01,1,0.01"), "set_smoothness", "get_smoothness");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "roundness", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_roundness", "get_roundness");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "color", PROPERTY_HINT_COLOR_NO_ALPHA), "set_color", "get_color");
}

void PostProcessVignette::set_smoothness(float p_smoothness) {
	smoothness = CLAMP(p_smoothness, 0.01f, 1.0f);
	emit_changed();
}

float PostProcessVignette::get_smoothness() const {
	return smoothness;
}

void PostProcessVignette::set_roundness(float p_roundness) {
	roundness = CLAMP(p_roundness, 0.0f, 1.0f);
	emit_changed();
}

float PostProcessVignette::get_roundness() const {
	return roundness;
}

void PostProcessVignette::set_color(const Color &p_color) {
	color = p_color;
	emit_changed();
}

Color PostProcessVignette::get_color() const {
	return color;
}

PostProcessVignette::PostProcessVignette() {
	set_intensity(0.35f);
}

/* Chromatic aberration */

void PostProcessChromaticAberration::_bind_methods() {
}

PostProcessChromaticAberration::PostProcessChromaticAberration() {
	set_intensity(0.25f);
}

/* Film grain */

void PostProcessFilmGrain::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_size", "size"), &PostProcessFilmGrain::set_size);
	ClassDB::bind_method(D_METHOD("get_size"), &PostProcessFilmGrain::get_size);
	ClassDB::bind_method(D_METHOD("set_response", "response"), &PostProcessFilmGrain::set_response);
	ClassDB::bind_method(D_METHOD("get_response"), &PostProcessFilmGrain::get_response);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "size", PROPERTY_HINT_RANGE, "1,4,0.1"), "set_size", "get_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "response", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_response", "get_response");
}

void PostProcessFilmGrain::set_size(float p_size) {
	size = CLAMP(p_size, 1.0f, 4.0f);
	emit_changed();
}

float PostProcessFilmGrain::get_size() const {
	return size;
}

void PostProcessFilmGrain::set_response(float p_response) {
	response = CLAMP(p_response, 0.0f, 1.0f);
	emit_changed();
}

float PostProcessFilmGrain::get_response() const {
	return response;
}

PostProcessFilmGrain::PostProcessFilmGrain() {
	set_intensity(0.3f);
}
