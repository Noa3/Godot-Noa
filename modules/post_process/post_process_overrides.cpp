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

/* Local exposure */

void PostProcessLocalExposure::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_shadows", "shadows"), &PostProcessLocalExposure::set_shadows);
	ClassDB::bind_method(D_METHOD("get_shadows"), &PostProcessLocalExposure::get_shadows);
	ClassDB::bind_method(D_METHOD("set_highlights", "highlights"), &PostProcessLocalExposure::set_highlights);
	ClassDB::bind_method(D_METHOD("get_highlights"), &PostProcessLocalExposure::get_highlights);
	ClassDB::bind_method(D_METHOD("set_max_stops", "max_stops"), &PostProcessLocalExposure::set_max_stops);
	ClassDB::bind_method(D_METHOD("get_max_stops"), &PostProcessLocalExposure::get_max_stops);
	ClassDB::bind_method(D_METHOD("set_blur_radius", "blur_radius"), &PostProcessLocalExposure::set_blur_radius);
	ClassDB::bind_method(D_METHOD("get_blur_radius"), &PostProcessLocalExposure::get_blur_radius);
	ClassDB::bind_method(D_METHOD("set_edge_preserve", "edge_preserve"), &PostProcessLocalExposure::set_edge_preserve);
	ClassDB::bind_method(D_METHOD("get_edge_preserve"), &PostProcessLocalExposure::get_edge_preserve);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "shadows", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_shadows", "get_shadows");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "highlights", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_highlights", "get_highlights");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_stops", PROPERTY_HINT_RANGE, "0,4,0.1,suffix:EV"), "set_max_stops", "get_max_stops");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "blur_radius", PROPERTY_HINT_RANGE, "0.02,0.5,0.01"), "set_blur_radius", "get_blur_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "edge_preserve", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_edge_preserve", "get_edge_preserve");
}

void PostProcessLocalExposure::set_shadows(float p_shadows) {
	shadows = CLAMP(p_shadows, 0.0f, 1.0f);
	emit_changed();
}

float PostProcessLocalExposure::get_shadows() const {
	return shadows;
}

void PostProcessLocalExposure::set_highlights(float p_highlights) {
	highlights = CLAMP(p_highlights, 0.0f, 1.0f);
	emit_changed();
}

float PostProcessLocalExposure::get_highlights() const {
	return highlights;
}

void PostProcessLocalExposure::set_max_stops(float p_max_stops) {
	max_stops = CLAMP(p_max_stops, 0.0f, 4.0f);
	emit_changed();
}

float PostProcessLocalExposure::get_max_stops() const {
	return max_stops;
}

void PostProcessLocalExposure::set_blur_radius(float p_blur_radius) {
	blur_radius = CLAMP(p_blur_radius, 0.02f, 0.5f);
	emit_changed();
}

float PostProcessLocalExposure::get_blur_radius() const {
	return blur_radius;
}

void PostProcessLocalExposure::set_edge_preserve(float p_edge_preserve) {
	edge_preserve = CLAMP(p_edge_preserve, 0.0f, 1.0f);
	emit_changed();
}

float PostProcessLocalExposure::get_edge_preserve() const {
	return edge_preserve;
}

PostProcessLocalExposure::PostProcessLocalExposure() {
	set_intensity(1.0f);
}

/* Ambient occlusion */

void PostProcessAmbientOcclusion::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_method", "method"), &PostProcessAmbientOcclusion::set_method);
	ClassDB::bind_method(D_METHOD("get_method"), &PostProcessAmbientOcclusion::get_method);
	ClassDB::bind_method(D_METHOD("set_radius", "radius"), &PostProcessAmbientOcclusion::set_radius);
	ClassDB::bind_method(D_METHOD("get_radius"), &PostProcessAmbientOcclusion::get_radius);
	ClassDB::bind_method(D_METHOD("set_strength", "strength"), &PostProcessAmbientOcclusion::set_strength);
	ClassDB::bind_method(D_METHOD("get_strength"), &PostProcessAmbientOcclusion::get_strength);
	ClassDB::bind_method(D_METHOD("set_power", "power"), &PostProcessAmbientOcclusion::set_power);
	ClassDB::bind_method(D_METHOD("get_power"), &PostProcessAmbientOcclusion::get_power);
	ClassDB::bind_method(D_METHOD("set_direct_light_affect", "direct_light_affect"), &PostProcessAmbientOcclusion::set_direct_light_affect);
	ClassDB::bind_method(D_METHOD("get_direct_light_affect"), &PostProcessAmbientOcclusion::get_direct_light_affect);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "method", PROPERTY_HINT_ENUM, "SSAO,GTAO"), "set_method", "get_method");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "radius", PROPERTY_HINT_RANGE, "0.01,16,0.01,or_greater,suffix:m"), "set_radius", "get_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "strength", PROPERTY_HINT_RANGE, "0,16,0.01,or_greater"), "set_strength", "get_strength");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "power", PROPERTY_HINT_RANGE, "0.01,16,0.01,or_greater"), "set_power", "get_power");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "direct_light_affect", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_direct_light_affect", "get_direct_light_affect");

	BIND_ENUM_CONSTANT(METHOD_SSAO);
	BIND_ENUM_CONSTANT(METHOD_GTAO);
}

void PostProcessAmbientOcclusion::set_method(Method p_method) {
	method = p_method;
	emit_changed();
}

PostProcessAmbientOcclusion::Method PostProcessAmbientOcclusion::get_method() const {
	return method;
}

void PostProcessAmbientOcclusion::set_radius(float p_radius) {
	radius = MAX(p_radius, 0.01f);
	emit_changed();
}

float PostProcessAmbientOcclusion::get_radius() const {
	return radius;
}

void PostProcessAmbientOcclusion::set_strength(float p_strength) {
	strength = MAX(p_strength, 0.0f);
	emit_changed();
}

float PostProcessAmbientOcclusion::get_strength() const {
	return strength;
}

void PostProcessAmbientOcclusion::set_power(float p_power) {
	power = MAX(p_power, 0.01f);
	emit_changed();
}

float PostProcessAmbientOcclusion::get_power() const {
	return power;
}

void PostProcessAmbientOcclusion::set_direct_light_affect(float p_direct_light_affect) {
	direct_light_affect = CLAMP(p_direct_light_affect, 0.0f, 1.0f);
	emit_changed();
}

float PostProcessAmbientOcclusion::get_direct_light_affect() const {
	return direct_light_affect;
}

PostProcessAmbientOcclusion::PostProcessAmbientOcclusion() {
	set_intensity(1.0f);
}

/* Motion blur */

void PostProcessMotionBlur::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_shutter_angle", "shutter_angle"), &PostProcessMotionBlur::set_shutter_angle);
	ClassDB::bind_method(D_METHOD("get_shutter_angle"), &PostProcessMotionBlur::get_shutter_angle);
	ClassDB::bind_method(D_METHOD("set_max_blur_length", "max_blur_length"), &PostProcessMotionBlur::set_max_blur_length);
	ClassDB::bind_method(D_METHOD("get_max_blur_length"), &PostProcessMotionBlur::get_max_blur_length);
	ClassDB::bind_method(D_METHOD("set_quality", "quality"), &PostProcessMotionBlur::set_quality);
	ClassDB::bind_method(D_METHOD("get_quality"), &PostProcessMotionBlur::get_quality);
	ClassDB::bind_method(D_METHOD("set_camera_motion", "camera_motion"), &PostProcessMotionBlur::set_camera_motion);
	ClassDB::bind_method(D_METHOD("is_camera_motion"), &PostProcessMotionBlur::is_camera_motion);
	ClassDB::bind_method(D_METHOD("set_object_motion", "object_motion"), &PostProcessMotionBlur::set_object_motion);
	ClassDB::bind_method(D_METHOD("is_object_motion"), &PostProcessMotionBlur::is_object_motion);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "shutter_angle", PROPERTY_HINT_RANGE, "0,360,1,degrees"), "set_shutter_angle", "get_shutter_angle");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_blur_length", PROPERTY_HINT_RANGE, "0.005,0.2,0.001"), "set_max_blur_length", "get_max_blur_length");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "quality", PROPERTY_HINT_ENUM, "Automatic,Low,Medium,High,Ultra"), "set_quality", "get_quality");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "camera_motion"), "set_camera_motion", "is_camera_motion");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "object_motion"), "set_object_motion", "is_object_motion");

	BIND_ENUM_CONSTANT(QUALITY_AUTOMATIC);
	BIND_ENUM_CONSTANT(QUALITY_LOW);
	BIND_ENUM_CONSTANT(QUALITY_MEDIUM);
	BIND_ENUM_CONSTANT(QUALITY_HIGH);
	BIND_ENUM_CONSTANT(QUALITY_ULTRA);
}

void PostProcessMotionBlur::set_shutter_angle(float p_shutter_angle) {
	shutter_angle = CLAMP(p_shutter_angle, 0.0f, 360.0f);
	emit_changed();
}

float PostProcessMotionBlur::get_shutter_angle() const {
	return shutter_angle;
}

void PostProcessMotionBlur::set_max_blur_length(float p_max_blur_length) {
	max_blur_length = CLAMP(p_max_blur_length, 0.005f, 0.2f);
	emit_changed();
}

float PostProcessMotionBlur::get_max_blur_length() const {
	return max_blur_length;
}

void PostProcessMotionBlur::set_quality(Quality p_quality) {
	ERR_FAIL_INDEX(p_quality, QUALITY_MAX);
	quality = p_quality;
	emit_changed();
}

PostProcessMotionBlur::Quality PostProcessMotionBlur::get_quality() const {
	return quality;
}

void PostProcessMotionBlur::set_camera_motion(bool p_camera_motion) {
	camera_motion = p_camera_motion;
	emit_changed();
}

bool PostProcessMotionBlur::is_camera_motion() const {
	return camera_motion;
}

void PostProcessMotionBlur::set_object_motion(bool p_object_motion) {
	object_motion = p_object_motion;
	emit_changed();
}

bool PostProcessMotionBlur::is_object_motion() const {
	return object_motion;
}

PostProcessMotionBlur::PostProcessMotionBlur() {
	set_intensity(1.0f);
}
