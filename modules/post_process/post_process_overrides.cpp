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

/* Depth of field */

void PostProcessDepthOfField::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_mode", "mode"), &PostProcessDepthOfField::set_mode);
	ClassDB::bind_method(D_METHOD("get_mode"), &PostProcessDepthOfField::get_mode);
	ClassDB::bind_method(D_METHOD("set_focus_distance", "distance"), &PostProcessDepthOfField::set_focus_distance);
	ClassDB::bind_method(D_METHOD("get_focus_distance"), &PostProcessDepthOfField::get_focus_distance);
	ClassDB::bind_method(D_METHOD("set_focal_length", "length"), &PostProcessDepthOfField::set_focal_length);
	ClassDB::bind_method(D_METHOD("get_focal_length"), &PostProcessDepthOfField::get_focal_length);
	ClassDB::bind_method(D_METHOD("set_aperture", "aperture"), &PostProcessDepthOfField::set_aperture);
	ClassDB::bind_method(D_METHOD("get_aperture"), &PostProcessDepthOfField::get_aperture);
	ClassDB::bind_method(D_METHOD("set_far_enabled", "enabled"), &PostProcessDepthOfField::set_far_enabled);
	ClassDB::bind_method(D_METHOD("is_far_enabled"), &PostProcessDepthOfField::is_far_enabled);
	ClassDB::bind_method(D_METHOD("set_far_distance", "distance"), &PostProcessDepthOfField::set_far_distance);
	ClassDB::bind_method(D_METHOD("get_far_distance"), &PostProcessDepthOfField::get_far_distance);
	ClassDB::bind_method(D_METHOD("set_far_transition", "distance"), &PostProcessDepthOfField::set_far_transition);
	ClassDB::bind_method(D_METHOD("get_far_transition"), &PostProcessDepthOfField::get_far_transition);
	ClassDB::bind_method(D_METHOD("set_near_enabled", "enabled"), &PostProcessDepthOfField::set_near_enabled);
	ClassDB::bind_method(D_METHOD("is_near_enabled"), &PostProcessDepthOfField::is_near_enabled);
	ClassDB::bind_method(D_METHOD("set_near_distance", "distance"), &PostProcessDepthOfField::set_near_distance);
	ClassDB::bind_method(D_METHOD("get_near_distance"), &PostProcessDepthOfField::get_near_distance);
	ClassDB::bind_method(D_METHOD("set_near_transition", "distance"), &PostProcessDepthOfField::set_near_transition);
	ClassDB::bind_method(D_METHOD("get_near_transition"), &PostProcessDepthOfField::get_near_transition);
	ClassDB::bind_method(D_METHOD("set_blur_amount", "amount"), &PostProcessDepthOfField::set_blur_amount);
	ClassDB::bind_method(D_METHOD("get_blur_amount"), &PostProcessDepthOfField::get_blur_amount);

	ClassDB::bind_method(D_METHOD("set_method", "method"), &PostProcessDepthOfField::set_method);
	ClassDB::bind_method(D_METHOD("get_method"), &PostProcessDepthOfField::get_method);
	ClassDB::bind_method(D_METHOD("set_max_blur_radius", "radius"), &PostProcessDepthOfField::set_max_blur_radius);
	ClassDB::bind_method(D_METHOD("get_max_blur_radius"), &PostProcessDepthOfField::get_max_blur_radius);
	ClassDB::bind_method(D_METHOD("set_quality", "quality"), &PostProcessDepthOfField::set_quality);
	ClassDB::bind_method(D_METHOD("get_quality"), &PostProcessDepthOfField::get_quality);

	ClassDB::bind_method(D_METHOD("set_blade_count", "count"), &PostProcessDepthOfField::set_blade_count);
	ClassDB::bind_method(D_METHOD("get_blade_count"), &PostProcessDepthOfField::get_blade_count);
	ClassDB::bind_method(D_METHOD("set_blade_curvature", "curvature"), &PostProcessDepthOfField::set_blade_curvature);
	ClassDB::bind_method(D_METHOD("get_blade_curvature"), &PostProcessDepthOfField::get_blade_curvature);
	ClassDB::bind_method(D_METHOD("set_blade_rotation", "degrees"), &PostProcessDepthOfField::set_blade_rotation);
	ClassDB::bind_method(D_METHOD("get_blade_rotation"), &PostProcessDepthOfField::get_blade_rotation);
	ClassDB::bind_method(D_METHOD("set_highlight_discs", "enabled"), &PostProcessDepthOfField::set_highlight_discs);
	ClassDB::bind_method(D_METHOD("has_highlight_discs"), &PostProcessDepthOfField::has_highlight_discs);
	ClassDB::bind_method(D_METHOD("set_highlight_threshold", "threshold"), &PostProcessDepthOfField::set_highlight_threshold);
	ClassDB::bind_method(D_METHOD("get_highlight_threshold"), &PostProcessDepthOfField::get_highlight_threshold);
	ClassDB::bind_method(D_METHOD("set_highlight_intensity", "intensity"), &PostProcessDepthOfField::set_highlight_intensity);
	ClassDB::bind_method(D_METHOD("get_highlight_intensity"), &PostProcessDepthOfField::get_highlight_intensity);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "method", PROPERTY_HINT_ENUM, "Renderer,Layered"), "set_method", "get_method");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "mode", PROPERTY_HINT_ENUM, "Physical,Range"), "set_mode", "get_mode");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "focus_distance", PROPERTY_HINT_RANGE, "0.05,1000,0.01,or_greater,exp,suffix:m"), "set_focus_distance", "get_focus_distance");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "focal_length", PROPERTY_HINT_RANGE, "10,600,0.1,or_greater,suffix:mm"), "set_focal_length", "get_focal_length");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "aperture", PROPERTY_HINT_RANGE, "0.7,64,0.1,or_greater,suffix:f-stop"), "set_aperture", "get_aperture");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "far_enabled"), "set_far_enabled", "is_far_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "far_distance", PROPERTY_HINT_RANGE, "0,4096,0.01,or_greater,exp,suffix:m"), "set_far_distance", "get_far_distance");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "far_transition", PROPERTY_HINT_RANGE, "0.01,4096,0.01,or_greater,exp,suffix:m"), "set_far_transition", "get_far_transition");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "near_enabled"), "set_near_enabled", "is_near_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "near_distance", PROPERTY_HINT_RANGE, "0,4096,0.01,or_greater,exp,suffix:m"), "set_near_distance", "get_near_distance");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "near_transition", PROPERTY_HINT_RANGE, "0.01,4096,0.01,or_greater,exp,suffix:m"), "set_near_transition", "get_near_transition");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "blur_amount", PROPERTY_HINT_RANGE, "0,1,0.001,or_greater"), "set_blur_amount", "get_blur_amount");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_blur_radius", PROPERTY_HINT_RANGE, "0.002,0.1,0.001"), "set_max_blur_radius", "get_max_blur_radius");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "quality", PROPERTY_HINT_ENUM, "Automatic,Low,Medium,High,Ultra"), "set_quality", "get_quality");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "blade_count", PROPERTY_HINT_RANGE, "0,16,1"), "set_blade_count", "get_blade_count");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "blade_curvature", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_blade_curvature", "get_blade_curvature");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "blade_rotation", PROPERTY_HINT_RANGE, "-180,180,0.1,degrees"), "set_blade_rotation", "get_blade_rotation");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "highlight_discs"), "set_highlight_discs", "has_highlight_discs");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "highlight_threshold", PROPERTY_HINT_RANGE, "1,100,0.1,or_greater"), "set_highlight_threshold", "get_highlight_threshold");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "highlight_intensity", PROPERTY_HINT_RANGE, "0,8,0.01,or_greater"), "set_highlight_intensity", "get_highlight_intensity");

	BIND_ENUM_CONSTANT(MODE_PHYSICAL);
	BIND_ENUM_CONSTANT(MODE_RANGE);
	BIND_ENUM_CONSTANT(METHOD_RENDERER);
	BIND_ENUM_CONSTANT(METHOD_LAYERED);
	BIND_ENUM_CONSTANT(QUALITY_AUTOMATIC);
	BIND_ENUM_CONSTANT(QUALITY_LOW);
	BIND_ENUM_CONSTANT(QUALITY_MEDIUM);
	BIND_ENUM_CONSTANT(QUALITY_HIGH);
	BIND_ENUM_CONSTANT(QUALITY_ULTRA);
}

void PostProcessDepthOfField::_validate_property(PropertyInfo &p_property) const {
	// Only the values of the chosen mode are shown.
	const bool physical_only = p_property.name == "focus_distance" || p_property.name == "focal_length" || p_property.name == "aperture";
	const bool range_only = p_property.name.begins_with("far_") || p_property.name.begins_with("near_") || p_property.name == "blur_amount";
	if ((physical_only && mode != MODE_PHYSICAL) || (range_only && mode != MODE_RANGE)) {
		p_property.usage |= PROPERTY_USAGE_READ_ONLY;
	}
	const bool layered_only = p_property.name == "max_blur_radius" || p_property.name == "quality" || p_property.name.begins_with("blade_") || p_property.name.begins_with("highlight_");
	if (layered_only && method != METHOD_LAYERED) {
		p_property.usage |= PROPERTY_USAGE_READ_ONLY;
	}
	if ((p_property.name == "highlight_threshold" || p_property.name == "highlight_intensity") && !highlight_discs) {
		p_property.usage |= PROPERTY_USAGE_READ_ONLY;
	}
}

void PostProcessDepthOfField::set_blade_count(int p_count) {
	blade_count = CLAMP(p_count, 0, 16);
	emit_changed();
}

int PostProcessDepthOfField::get_blade_count() const {
	return blade_count;
}

void PostProcessDepthOfField::set_blade_curvature(float p_curvature) {
	blade_curvature = CLAMP(p_curvature, 0.0f, 1.0f);
	emit_changed();
}

float PostProcessDepthOfField::get_blade_curvature() const {
	return blade_curvature;
}

void PostProcessDepthOfField::set_blade_rotation(float p_degrees) {
	blade_rotation = CLAMP(p_degrees, -180.0f, 180.0f);
	emit_changed();
}

float PostProcessDepthOfField::get_blade_rotation() const {
	return blade_rotation;
}

void PostProcessDepthOfField::set_highlight_discs(bool p_enabled) {
	highlight_discs = p_enabled;
	notify_property_list_changed();
	emit_changed();
}

bool PostProcessDepthOfField::has_highlight_discs() const {
	return highlight_discs;
}

void PostProcessDepthOfField::set_highlight_threshold(float p_threshold) {
	highlight_threshold = MAX(p_threshold, 1.0f);
	emit_changed();
}

float PostProcessDepthOfField::get_highlight_threshold() const {
	return highlight_threshold;
}

void PostProcessDepthOfField::set_highlight_intensity(float p_intensity) {
	highlight_intensity = MAX(p_intensity, 0.0f);
	emit_changed();
}

float PostProcessDepthOfField::get_highlight_intensity() const {
	return highlight_intensity;
}

void PostProcessDepthOfField::set_method(Method p_method) {
	method = p_method;
	notify_property_list_changed();
	emit_changed();
}

PostProcessDepthOfField::Method PostProcessDepthOfField::get_method() const {
	return method;
}

void PostProcessDepthOfField::set_max_blur_radius(float p_radius) {
	max_blur_radius = CLAMP(p_radius, 0.002f, 0.1f);
	emit_changed();
}

float PostProcessDepthOfField::get_max_blur_radius() const {
	return max_blur_radius;
}

void PostProcessDepthOfField::set_quality(Quality p_quality) {
	quality = p_quality;
	emit_changed();
}

PostProcessDepthOfField::Quality PostProcessDepthOfField::get_quality() const {
	return quality;
}

void PostProcessDepthOfField::set_mode(Mode p_mode) {
	mode = p_mode;
	notify_property_list_changed();
	emit_changed();
}

PostProcessDepthOfField::Mode PostProcessDepthOfField::get_mode() const {
	return mode;
}

void PostProcessDepthOfField::set_focus_distance(float p_distance) {
	focus_distance = MAX(p_distance, 0.05f);
	emit_changed();
}

float PostProcessDepthOfField::get_focus_distance() const {
	return focus_distance;
}

void PostProcessDepthOfField::set_focal_length(float p_length) {
	focal_length = MAX(p_length, 1.0f);
	emit_changed();
}

float PostProcessDepthOfField::get_focal_length() const {
	return focal_length;
}

void PostProcessDepthOfField::set_aperture(float p_aperture) {
	aperture = MAX(p_aperture, 0.1f);
	emit_changed();
}

float PostProcessDepthOfField::get_aperture() const {
	return aperture;
}

void PostProcessDepthOfField::set_far_enabled(bool p_enabled) {
	far_enabled = p_enabled;
	emit_changed();
}

bool PostProcessDepthOfField::is_far_enabled() const {
	return far_enabled;
}

void PostProcessDepthOfField::set_far_distance(float p_distance) {
	far_distance = MAX(p_distance, 0.0f);
	emit_changed();
}

float PostProcessDepthOfField::get_far_distance() const {
	return far_distance;
}

void PostProcessDepthOfField::set_far_transition(float p_distance) {
	far_transition = MAX(p_distance, 0.01f);
	emit_changed();
}

float PostProcessDepthOfField::get_far_transition() const {
	return far_transition;
}

void PostProcessDepthOfField::set_near_enabled(bool p_enabled) {
	near_enabled = p_enabled;
	emit_changed();
}

bool PostProcessDepthOfField::is_near_enabled() const {
	return near_enabled;
}

void PostProcessDepthOfField::set_near_distance(float p_distance) {
	near_distance = MAX(p_distance, 0.0f);
	emit_changed();
}

float PostProcessDepthOfField::get_near_distance() const {
	return near_distance;
}

void PostProcessDepthOfField::set_near_transition(float p_distance) {
	near_transition = MAX(p_distance, 0.01f);
	emit_changed();
}

float PostProcessDepthOfField::get_near_transition() const {
	return near_transition;
}

void PostProcessDepthOfField::set_blur_amount(float p_amount) {
	blur_amount = MAX(p_amount, 0.0f);
	emit_changed();
}

float PostProcessDepthOfField::get_blur_amount() const {
	return blur_amount;
}

PostProcessDepthOfField::Result PostProcessDepthOfField::compute(Mode p_mode, float p_focus_distance, float p_focal_length, float p_aperture, bool p_far_enabled, float p_far_distance, float p_far_transition, bool p_near_enabled, float p_near_distance, float p_near_transition, float p_blur_amount, float p_intensity, float p_near, float p_far) {
	Result r;
	const float intensity = MAX(p_intensity, 0.0f);
	if (p_mode == MODE_RANGE) {
		r.far_enabled = p_far_enabled;
		r.far_distance = p_far_distance;
		r.far_transition = p_far_transition;
		r.near_enabled = p_near_enabled;
		r.near_distance = p_near_distance;
		r.near_transition = p_near_transition;
		r.amount = p_blur_amount * intensity;
		return r;
	}

	// The same lens model as CameraAttributesPhysical (35 mm full frame sensor, circle of confusion of d/1500), so that a volume
	// and a physical camera with the same numbers blur the same. The blur is only run where it is visible.
	const float sensor_diagonal = Vector2(36.0f, 24.0f).length();
	const float coc = sensor_diagonal / 1500.0f;
	const float focal = MAX(p_focal_length, 1.0f);
	const float u = MAX(p_focus_distance * 1000.0f, focal + 1.0f); // In mm, at least 1 mm from the lens.
	const float hyperfocal = focal + (focal * focal) / (p_aperture * coc);
	const float depth_near = ((hyperfocal * u) / (hyperfocal + (u - focal))) / 1000.0f; // In meters.
	const float depth_far = ((hyperfocal * u) / (hyperfocal - (u - focal))) / 1000.0f;
	const float scale = (focal / (u - focal)) * (focal / p_aperture);

	r.far_enabled = depth_far < p_far && depth_far > 0.0f;
	r.near_enabled = depth_near > p_near;
	r.far_distance = u / 1000.0f;
	r.near_distance = u / 1000.0f;
	r.far_transition = -1.0f;
	r.near_transition = -1.0f;
	r.amount = scale / 5.0f * intensity; // The same arbitrary scale as CameraAttributesPhysical.
	return r;
}

PostProcessDepthOfField::Result PostProcessDepthOfField::get_result(float p_near, float p_far) const {
	return compute(mode, focus_distance, focal_length, aperture, far_enabled, far_distance, far_transition, near_enabled, near_distance, near_transition, blur_amount, get_intensity(), p_near, p_far);
}

PostProcessDepthOfField::PostProcessDepthOfField() {
	set_intensity(1.0f);
}
