/**************************************************************************/
/*  hair_groom_3d.cpp                                                     */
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

#include "hair_groom_3d.h"

#include "core/io/image.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/material.h"
#include "scene/resources/mesh.h"
#include "scene/resources/shader.h"

// The shader of the default cards. The strand shader of StrandHairMaterial lights a strand by its direction only (Kajiya-Kay, lifted by
// scatter), not by a surface normal, and a flat card must light up the same way to look like the strands it stands for: the light that
// hits the card does not depend on which way the card faces. The occlusion is used like the strand shader does (power 1.5).
static const char CARD_SHADER_CODE[] = R"GDSHADER(
shader_type spatial;
render_mode cull_disabled;

uniform vec4 hair_color : source_color = vec4(0.45, 0.30, 0.18, 1.0);
uniform sampler2D card_texture : source_color, filter_linear_mipmap, repeat_disable;
// The mean of the strand shader's diffuse term over all strand directions.
uniform float light_amount : hint_range(0.0, 2.0, 0.01) = 1.0;
// The highlights of the strand shader (the shifted primary one and the tinted secondary one), computed from the direction of the
// strand that the card stands for. 0 turns them off.
uniform float highlight_strength : hint_range(0.0, 4.0, 0.01) = 0.5;
uniform float highlight_roughness : hint_range(0.05, 1.0, 0.01) = 0.3;
uniform float cuticle_tilt_degrees : hint_range(0.0, 10.0, 0.1) = 3.0;
// Strands let some of what is behind them through; cards stacked in layers would hide it all. Each card layer is this opaque.
uniform float opacity : hint_range(0.0, 1.0, 0.01) = 0.85;
uniform float occlusion_strength : hint_range(0.0, 1.0, 0.01) = 1.0;
uniform float occlusion_power : hint_range(0.5, 4.0, 0.05) = 1.5;

varying float card_occlusion;
varying vec3 strand_direction_view;

void vertex() {
	card_occlusion = pow(clamp(mix(1.0, COLOR.r, occlusion_strength), 0.0, 1.0), occlusion_power);
	strand_direction_view = normalize((MODELVIEW_MATRIX * vec4(TANGENT, 0.0)).xyz);
}

void fragment() {
	vec4 texel = texture(card_texture, UV);
	ALBEDO = hair_color.rgb * texel.rgb;
	ALPHA = texel.a * opacity;
	ALPHA_HASH_SCALE = 1.0;
	AO = card_occlusion;
	AO_LIGHT_AFFECT = 0.0;
	ROUGHNESS = 1.0;
	SPECULAR = 0.0;
}

float gaussian(float width, float x) {
	return exp(-0.5 * x * x / (width * width)) / (width * 2.5066283);
}

float schlick(float f0, float c) {
	float m = 1.0 - clamp(c, 0.0, 1.0);
	float m2 = m * m;
	return f0 + (1.0 - f0) * m2 * m2 * m;
}

void light() {
	vec3 T = normalize(strand_direction_view);
	vec3 L = normalize(LIGHT);
	vec3 V = normalize(VIEW);
	float atten = ATTENUATION * card_occlusion;
	DIFFUSE_LIGHT += light_amount * LIGHT_COLOR * atten / PI;

	if (highlight_strength > 0.0) {
		// The same longitudinal and azimuthal terms as the strand shader (Marschner, closed form fits by Karis 2016), without the
		// transmission lobe.
		float sin_i = clamp(dot(L, T), -1.0, 1.0);
		float sin_o = clamp(dot(V, T), -1.0, 1.0);
		float theta_i = asin(sin_i);
		float theta_o = asin(sin_o);
		float theta_h = 0.5 * (theta_i + theta_o);
		float cos_d = cos(0.5 * (theta_i - theta_o));
		vec3 lp = L - T * sin_i;
		vec3 vp = V - T * sin_o;
		float cos_phi = dot(lp, vp) / max(length(lp) * length(vp), 1e-6);
		float cos_half_phi = sqrt(max(0.5 + 0.5 * cos_phi, 0.0));
		float cos_i = sqrt(max(1.0 - sin_i * sin_i, 0.0));

		float beta = mix(0.035, 0.35, highlight_roughness);
		float alpha = radians(cuticle_tilt_degrees);
		float m_r = gaussian(beta, theta_h + 2.0 * alpha);
		float m_trt = gaussian(2.0 * beta, theta_h - 4.0 * alpha);
		float n_r = 0.25 * cos_half_phi;
		float n_trt = exp(17.0 * cos_phi - 16.78);
		float f_r = schlick(0.0465, cos_d * cos_half_phi);
		vec3 trans = pow(max(ALBEDO, vec3(0.002)), vec3(0.8 / max(cos_d, 0.2)));
		float f_in = schlick(0.0465, cos_d * 0.5);
		vec3 a_trt = trans * trans * (1.0 - f_r) * (1.0 - f_r) * f_in;

		float inv_cos2 = 1.0 / max(cos_d * cos_d, 0.05);
		vec3 spec = vec3(f_r * m_r * n_r * 4.0) + a_trt * m_trt * n_trt;
		spec *= inv_cos2 * cos_i * highlight_strength;
		SPECULAR_LIGHT += spec * LIGHT_COLOR * atten / PI;
	}
}
)GDSHADER";

void HairGroom3D::_clear() {
	for (MeshInstance3D *mi : instances) {
		remove_child(mi);
		memdelete(mi);
	}
	instances.clear();
	level_strand_counts.clear();
	card_count = 0;
}

void HairGroom3D::_queue_rebuild() {
	if (rebuild_queued || !is_inside_tree()) {
		return;
	}
	rebuild_queued = true;
	callable_mp(this, &HairGroom3D::rebuild).call_deferred();
}

void HairGroom3D::_on_groom_changed() {
	_queue_rebuild();
}

void HairGroom3D::rebuild() {
	rebuild_queued = false;
	_clear();
	if (groom.is_null() || !groom->is_valid() || groom->get_strand_count() == 0) {
		return;
	}

	// The material: the one set, or a StrandHairMaterial with the width of the strands when the module is there.
	Ref<Material> used_material = material;
	const float width = strand_width > 0.0f ? strand_width : groom->get_average_width();
	if (used_material.is_null() && ClassDB::class_exists("StrandHairMaterial")) {
		Ref<ShaderMaterial> shader_material = Ref<ShaderMaterial>(Object::cast_to<ShaderMaterial>(ClassDB::instantiate("StrandHairMaterial")));
		if (shader_material.is_valid()) {
			shader_material->set_shader_parameter("strand_width", width);
			shader_material->set_shader_parameter("tip_width_scale", strand_width > 0.0f ? tip_width_scale : 1.0f);
			shader_material->set_shader_parameter("occlusion_strength", occlusion ? 1.0f : 0.0f);
			shader_material->set_shader_parameter("min_width_pixels", 1.0f);
			used_material = shader_material;
		}
	}

	// How open the hair is, once for the whole groom, so that all levels agree.
	PackedFloat32Array occlusion_values;
	if (occlusion) {
		occlusion_values = groom->compute_occlusion(occlusion_cell_size, Vector3(), false);
	}

	HairGroom::MeshOptions options;
	options.width = strand_width;
	options.tip_width_scale = tip_width_scale;
	options.occlusion = false;
	options.dynamic = dynamic_mesh;

	const int strands = groom->get_strand_count();
	const int levels = CLAMP(lod_levels, 1, 6);
	float count = strands;
	float range_begin = 0.0f;
	for (int level = 0; level < levels; level++) {
		const int level_count = MAX(1, (int)Math::round(count));
		const bool last = level == levels - 1;
		// With cards the last level of strands ends too, where the cards begin.
		const float range_end = (last && !card_enabled) ? 0.0f : lod_distance * Math::pow(2.0f, (float)level);

		options.width_scale = MIN(strands / (float)level_count, MAX_WIDTH_BOOST);
		Ref<ArrayMesh> mesh;
		if (level_count >= strands) {
			mesh = groom->build_ribbon_mesh_with(options, nullptr, occlusion ? &occlusion_values : nullptr);
		} else {
			const PackedInt32Array chosen = groom->get_strand_selection(level_count);
			mesh = groom->build_ribbon_mesh_with(options, &chosen, occlusion ? &occlusion_values : nullptr);
		}
		if (mesh.is_null()) {
			break;
		}
		MeshInstance3D *mi = memnew(MeshInstance3D);
		mi->set_mesh(mesh);
		mi->set_material_override(used_material);
		mi->set_cast_shadows_setting(shadow_casting == SHADOWS_ON ? GeometryInstance3D::SHADOW_CASTING_SETTING_ON : GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
		mi->set_visibility_range_begin(range_begin);
		mi->set_visibility_range_end(range_end);
		if (lod_fade_margin > 0.0f) {
			mi->set_visibility_range_begin_margin(level > 0 ? lod_fade_margin : 0.0f);
			mi->set_visibility_range_end_margin((last && !card_enabled) ? 0.0f : lod_fade_margin);
			mi->set_visibility_range_fade_mode(GeometryInstance3D::VISIBILITY_RANGE_FADE_SELF);
		}
		add_child(mi, false, INTERNAL_MODE_BACK);
		instances.push_back(mi);
		level_strand_counts.push_back(level_count);

		range_begin = range_end;
		count *= lod_strand_ratio;
	}

	if (card_enabled && !instances.is_empty() && lod_levels > 0) {
		_build_cards(occlusion_values, range_begin);
	}
	emit_signal(SNAME("rebuilt"));
}

void HairGroom3D::_build_cards(const PackedFloat32Array &p_occlusion, float p_range_begin) {
	HairGroom::CardOptions card_options;
	card_options.card_width = card_width;
	card_options.points_per_card = card_points;
	card_options.layers = card_layers;
	card_options.occlusion = false;
	Ref<ArrayMesh> mesh = groom->build_card_mesh_with(card_options, occlusion ? &p_occlusion : nullptr);
	if (mesh.is_null()) {
		return;
	}
	card_count = groom->get_card_count(card_width, card_layers);

	Ref<Material> used = card_material;
	if (used.is_null()) {
		Ref<Shader> shader;
		shader.instantiate();
		shader->set_code(CARD_SHADER_CODE);
		Ref<ShaderMaterial> card;
		card.instantiate();
		card->set_shader(shader);
		card->set_shader_parameter("hair_color", card_color);
		card->set_shader_parameter("card_texture", ImageTexture::create_from_image(HairGroom::make_card_image()));
		card->set_shader_parameter("occlusion_strength", occlusion ? 1.0f : 0.0f);
		used = card;
	}

	MeshInstance3D *mi = memnew(MeshInstance3D);
	mi->set_mesh(mesh);
	mi->set_material_override(used);
	mi->set_cast_shadows_setting(shadow_casting == SHADOWS_ON ? GeometryInstance3D::SHADOW_CASTING_SETTING_ON : GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	mi->set_visibility_range_begin(p_range_begin);
	if (lod_fade_margin > 0.0f) {
		mi->set_visibility_range_begin_margin(lod_fade_margin);
		mi->set_visibility_range_fade_mode(GeometryInstance3D::VISIBILITY_RANGE_FADE_SELF);
	}
	add_child(mi, false, INTERNAL_MODE_BACK);
	instances.push_back(mi);
}

void HairGroom3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			rebuild();
		} break;
		case NOTIFICATION_EXIT_TREE: {
			rebuild_queued = false;
		} break;
	}
}

MeshInstance3D *HairGroom3D::get_level_instance(int p_level) const {
	ERR_FAIL_INDEX_V(p_level, (int)instances.size(), nullptr);
	return instances[p_level];
}

void HairGroom3D::set_groom(const Ref<HairGroom> &p_groom) {
	if (groom == p_groom) {
		return;
	}
	if (groom.is_valid()) {
		groom->disconnect_changed(callable_mp(this, &HairGroom3D::_on_groom_changed));
	}
	groom = p_groom;
	if (groom.is_valid()) {
		groom->connect_changed(callable_mp(this, &HairGroom3D::_on_groom_changed));
	}
	_queue_rebuild();
}

void HairGroom3D::set_material(const Ref<Material> &p_material) {
	material = p_material;
	_queue_rebuild();
}

void HairGroom3D::set_occlusion(bool p_enabled) {
	occlusion = p_enabled;
	_queue_rebuild();
}

void HairGroom3D::set_dynamic_mesh(bool p_dynamic) {
	if (dynamic_mesh == p_dynamic) {
		return;
	}
	dynamic_mesh = p_dynamic;
	_queue_rebuild();
}

void HairGroom3D::set_shadow_casting(ShadowCasting p_mode) {
	shadow_casting = p_mode;
	for (MeshInstance3D *mi : instances) {
		mi->set_cast_shadows_setting(p_mode == SHADOWS_ON ? GeometryInstance3D::SHADOW_CASTING_SETTING_ON : GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	}
}

void HairGroom3D::set_card_enabled(bool p_enabled) {
	card_enabled = p_enabled;
	_queue_rebuild();
}

void HairGroom3D::set_card_width(float p_width) {
	card_width = MAX(p_width, 0.001f);
	_queue_rebuild();
}

void HairGroom3D::set_card_points(int p_points) {
	card_points = CLAMP(p_points, 2, 32);
	_queue_rebuild();
}

void HairGroom3D::set_card_layers(int p_layers) {
	card_layers = CLAMP(p_layers, 1, HairGroom::MAX_CARD_LAYERS);
	_queue_rebuild();
}

void HairGroom3D::set_card_color(const Color &p_color) {
	card_color = p_color;
	_queue_rebuild();
}

void HairGroom3D::set_card_material(const Ref<Material> &p_material) {
	card_material = p_material;
	_queue_rebuild();
}

void HairGroom3D::set_strand_width(float p_width) {
	strand_width = MAX(p_width, 0.0f);
	_queue_rebuild();
}

void HairGroom3D::set_tip_width_scale(float p_scale) {
	tip_width_scale = CLAMP(p_scale, 0.0f, 1.0f);
	_queue_rebuild();
}

void HairGroom3D::set_occlusion_cell_size(float p_size) {
	occlusion_cell_size = MAX(p_size, 0.0005f);
	_queue_rebuild();
}

void HairGroom3D::set_lod_levels(int p_levels) {
	lod_levels = CLAMP(p_levels, 1, 6);
	_queue_rebuild();
}

void HairGroom3D::set_lod_distance(float p_distance) {
	lod_distance = MAX(p_distance, 0.01f);
	_queue_rebuild();
}

void HairGroom3D::set_lod_strand_ratio(float p_ratio) {
	lod_strand_ratio = CLAMP(p_ratio, 0.01f, 0.9f);
	_queue_rebuild();
}

void HairGroom3D::set_lod_fade_margin(float p_margin) {
	lod_fade_margin = MAX(p_margin, 0.0f);
	_queue_rebuild();
}

void HairGroom3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_groom", "groom"), &HairGroom3D::set_groom);
	ClassDB::bind_method(D_METHOD("get_groom"), &HairGroom3D::get_groom);
	ClassDB::bind_method(D_METHOD("set_material", "material"), &HairGroom3D::set_material);
	ClassDB::bind_method(D_METHOD("get_material"), &HairGroom3D::get_material);
	ClassDB::bind_method(D_METHOD("set_strand_width", "width"), &HairGroom3D::set_strand_width);
	ClassDB::bind_method(D_METHOD("get_strand_width"), &HairGroom3D::get_strand_width);
	ClassDB::bind_method(D_METHOD("set_tip_width_scale", "scale"), &HairGroom3D::set_tip_width_scale);
	ClassDB::bind_method(D_METHOD("get_tip_width_scale"), &HairGroom3D::get_tip_width_scale);
	ClassDB::bind_method(D_METHOD("set_occlusion", "enabled"), &HairGroom3D::set_occlusion);
	ClassDB::bind_method(D_METHOD("has_occlusion"), &HairGroom3D::has_occlusion);
	ClassDB::bind_method(D_METHOD("set_occlusion_cell_size", "size"), &HairGroom3D::set_occlusion_cell_size);
	ClassDB::bind_method(D_METHOD("get_occlusion_cell_size"), &HairGroom3D::get_occlusion_cell_size);
	ClassDB::bind_method(D_METHOD("set_lod_levels", "levels"), &HairGroom3D::set_lod_levels);
	ClassDB::bind_method(D_METHOD("get_lod_levels"), &HairGroom3D::get_lod_levels);
	ClassDB::bind_method(D_METHOD("set_lod_distance", "distance"), &HairGroom3D::set_lod_distance);
	ClassDB::bind_method(D_METHOD("get_lod_distance"), &HairGroom3D::get_lod_distance);
	ClassDB::bind_method(D_METHOD("set_lod_strand_ratio", "ratio"), &HairGroom3D::set_lod_strand_ratio);
	ClassDB::bind_method(D_METHOD("get_lod_strand_ratio"), &HairGroom3D::get_lod_strand_ratio);
	ClassDB::bind_method(D_METHOD("set_lod_fade_margin", "margin"), &HairGroom3D::set_lod_fade_margin);
	ClassDB::bind_method(D_METHOD("get_lod_fade_margin"), &HairGroom3D::get_lod_fade_margin);
	ClassDB::bind_method(D_METHOD("set_shadow_casting", "mode"), &HairGroom3D::set_shadow_casting);
	ClassDB::bind_method(D_METHOD("get_shadow_casting"), &HairGroom3D::get_shadow_casting);
	ClassDB::bind_method(D_METHOD("set_card_enabled", "enabled"), &HairGroom3D::set_card_enabled);
	ClassDB::bind_method(D_METHOD("is_card_enabled"), &HairGroom3D::is_card_enabled);
	ClassDB::bind_method(D_METHOD("set_card_width", "width"), &HairGroom3D::set_card_width);
	ClassDB::bind_method(D_METHOD("get_card_width"), &HairGroom3D::get_card_width);
	ClassDB::bind_method(D_METHOD("set_card_points", "points"), &HairGroom3D::set_card_points);
	ClassDB::bind_method(D_METHOD("get_card_points"), &HairGroom3D::get_card_points);
	ClassDB::bind_method(D_METHOD("set_card_layers", "layers"), &HairGroom3D::set_card_layers);
	ClassDB::bind_method(D_METHOD("get_card_layers"), &HairGroom3D::get_card_layers);
	ClassDB::bind_method(D_METHOD("set_card_color", "color"), &HairGroom3D::set_card_color);
	ClassDB::bind_method(D_METHOD("get_card_color"), &HairGroom3D::get_card_color);
	ClassDB::bind_method(D_METHOD("set_card_material", "material"), &HairGroom3D::set_card_material);
	ClassDB::bind_method(D_METHOD("get_card_material"), &HairGroom3D::get_card_material);
	ClassDB::bind_method(D_METHOD("get_card_count"), &HairGroom3D::get_card_count);
	ClassDB::bind_method(D_METHOD("set_dynamic_mesh", "dynamic"), &HairGroom3D::set_dynamic_mesh);
	ClassDB::bind_method(D_METHOD("is_dynamic_mesh"), &HairGroom3D::is_dynamic_mesh);
	ClassDB::bind_method(D_METHOD("rebuild"), &HairGroom3D::rebuild);
	ClassDB::bind_method(D_METHOD("get_level_strand_counts"), &HairGroom3D::get_level_strand_counts);
	ClassDB::bind_method(D_METHOD("get_built_level_count"), &HairGroom3D::get_built_level_count);
	ClassDB::bind_method(D_METHOD("get_level_instance", "level"), &HairGroom3D::get_level_instance);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "groom", PROPERTY_HINT_RESOURCE_TYPE, "HairGroom"), "set_groom", "get_groom");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "material", PROPERTY_HINT_RESOURCE_TYPE, "Material"), "set_material", "get_material");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "strand_width", PROPERTY_HINT_RANGE, "0,0.01,0.00001,or_greater,suffix:m"), "set_strand_width", "get_strand_width");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "tip_width_scale", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_tip_width_scale", "get_tip_width_scale");
	ADD_GROUP("Occlusion", "occlusion");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "occlusion"), "set_occlusion", "has_occlusion");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "occlusion_cell_size", PROPERTY_HINT_RANGE, "0.0005,0.05,0.0005,suffix:m"), "set_occlusion_cell_size", "get_occlusion_cell_size");
	ADD_GROUP("Level of Detail", "lod_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "lod_levels", PROPERTY_HINT_RANGE, "1,6,1"), "set_lod_levels", "get_lod_levels");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "lod_distance", PROPERTY_HINT_RANGE, "0.1,100,0.1,or_greater,suffix:m"), "set_lod_distance", "get_lod_distance");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "lod_strand_ratio", PROPERTY_HINT_RANGE, "0.01,0.9,0.01"), "set_lod_strand_ratio", "get_lod_strand_ratio");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "lod_fade_margin", PROPERTY_HINT_RANGE, "0,10,0.1,or_greater,suffix:m"), "set_lod_fade_margin", "get_lod_fade_margin");
	ADD_GROUP("Cards", "card_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "card_enabled"), "set_card_enabled", "is_card_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "card_width", PROPERTY_HINT_RANGE, "0.001,0.2,0.001,or_greater,suffix:m"), "set_card_width", "get_card_width");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "card_points", PROPERTY_HINT_RANGE, "2,32,1"), "set_card_points", "get_card_points");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "card_layers", PROPERTY_HINT_RANGE, "1,4,1"), "set_card_layers", "get_card_layers");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "card_color"), "set_card_color", "get_card_color");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "card_material", PROPERTY_HINT_RESOURCE_TYPE, "Material"), "set_card_material", "get_card_material");
	ADD_GROUP("", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "shadow_casting", PROPERTY_HINT_ENUM, "Off,On"), "set_shadow_casting", "get_shadow_casting");

	ADD_SIGNAL(MethodInfo("rebuilt"));

	BIND_ENUM_CONSTANT(SHADOWS_OFF);
	BIND_ENUM_CONSTANT(SHADOWS_ON);
}
