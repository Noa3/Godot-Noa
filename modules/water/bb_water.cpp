/**************************************************************************/
/*  bb_water.cpp                                                          */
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

#include "bb_water.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "scene/3d/camera_3d.h"
#include "scene/main/viewport.h"
#include "scene/resources/3d/world_3d.h"
#include "servers/rendering/rendering_server.h"

#ifdef TOOLS_ENABLED
#include "editor/editor_interface.h"
#endif

Ref<Shader> BBWater::shader;
Ref<Shader> BBWater::overlay_shader;

static const char *WATER_SHADER_CODE = R"(
// Godot-Noa: shader of BBWater (Gerstner waves, depth color, refraction, foam).
shader_type spatial;
render_mode cull_disabled, depth_draw_opaque, specular_schlick_ggx;

uniform vec4 waves[4];
uniform vec4 wave_extra[4];
uniform float wave_time = 0.0;
uniform float wave_steepness = 0.6;
uniform vec4 shallow_color : source_color = vec4(0.1, 0.5, 0.55, 1.0);
uniform vec4 deep_color : source_color = vec4(0.0, 0.12, 0.22, 1.0);
uniform float depth_fade = 4.0;
uniform float clarity = 2.5;
uniform float refraction_strength = 0.06;
uniform float roughness = 0.04;
uniform float detail_strength = 0.15;
uniform float detail_scale = 2.0;
uniform vec4 foam_color : source_color = vec4(0.95, 0.97, 1.0, 1.0);
uniform float foam_distance = 0.6;
uniform float foam_crest = 0.35;
uniform sampler2D screen_tex : hint_screen_texture, repeat_disable, filter_linear;
uniform sampler2D depth_tex : hint_depth_texture, repeat_disable, filter_nearest;

varying vec3 v_world;
varying vec3 v_wave_normal;
varying float v_crest;

void vertex() {
	vec3 wpos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	vec3 disp = vec3(0.0);
	float slope_x = 0.0;
	float slope_z = 0.0;
	float crest = 0.0;
	for (int i = 0; i < 4; i++) {
		vec2 d = waves[i].xy;
		float k = waves[i].z;
		float a = waves[i].w;
		float f = k * dot(d, wpos.xz) - wave_extra[i].x * wave_time;
		float c = cos(f);
		float s = sin(f);
		disp.xz += wave_extra[i].y * a * d * c;
		disp.y += a * s;
		slope_x += d.x * k * a * c;
		slope_z += d.y * k * a * c;
		crest += wave_extra[i].y * k * a * s;
	}
	v_world = wpos + disp;
	v_wave_normal = normalize(vec3(-slope_x, 1.0, -slope_z));
	v_crest = crest / max(wave_steepness, 0.01);
	VERTEX += inverse(mat3(MODEL_MATRIX)) * disp;
}

float view_depth(float raw, vec2 uv, mat4 inv_projection) {
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	vec3 ndc = vec3(uv, raw) * 2.0 - 1.0;
#else
	vec3 ndc = vec3(uv * 2.0 - 1.0, raw);
#endif
	vec4 v = inv_projection * vec4(ndc, 1.0);
	v.xyz /= v.w;
	return clamp(-v.z, 0.0, 2000.0);
}

void fragment() {
	vec3 n = v_wave_normal;
	vec2 g = vec2(0.0);
	for (int j = 0; j < 3; j++) {
		float fj = float(j);
		float s = detail_scale * (1.0 + fj * 1.9);
		vec2 dir = vec2(cos(fj * 2.1 + 0.4), sin(fj * 2.1 + 0.4));
		float ph = dot(dir, v_world.xz) * s + wave_time * (0.6 + 0.35 * fj);
		g += dir * cos(ph) * detail_strength / (1.0 + fj);
	}
	n = normalize(n + vec3(-g.x, 0.0, -g.y));
	if (!FRONT_FACING) {
		n = -n;
	}
	vec3 vn = normalize((VIEW_MATRIX * vec4(n, 0.0)).xyz);
	NORMAL = vn;

	float surface_depth = -VERTEX.z;
	float scene_depth = view_depth(texture(depth_tex, SCREEN_UV).x, SCREEN_UV, INV_PROJECTION_MATRIX);
	float thickness = max(scene_depth - surface_depth, 0.0);

	// Refraction: look through the surface at a shifted spot, but never at something that is in front of the water.
	vec2 ruv = clamp(SCREEN_UV + vn.xy * refraction_strength * clamp(thickness, 0.0, 1.0), vec2(0.002), vec2(0.998));
	float rd = view_depth(texture(depth_tex, ruv).x, ruv, INV_PROJECTION_MATRIX);
	if (rd < surface_depth) {
		ruv = SCREEN_UV;
		rd = scene_depth;
	}
	vec3 scene = textureLod(screen_tex, ruv, 0.0).rgb;
	float seen = max(rd - surface_depth, 0.0);

	if (!FRONT_FACING) {
		// Seen from below: a dark, tinted sheet with a hint of what is above.
		ALBEDO = deep_color.rgb * 0.3;
		EMISSION = scene * 0.35;
		ROUGHNESS = 0.2;
		SPECULAR = 0.3;
		ALPHA = 1.0;
	} else {
		float fade = 1.0 - exp(-seen / max(clarity, 0.01));
		vec3 col = mix(shallow_color.rgb, deep_color.rgb, clamp(seen / max(depth_fade, 0.01), 0.0, 1.0));

		float shore = 1.0 - clamp(thickness / max(foam_distance, 0.01), 0.0, 1.0);
		shore *= shore;
		float pattern = 0.5 + 0.25 * sin(v_world.x * 1.3 + wave_time * 0.5) * sin(v_world.z * 1.7 - wave_time * 0.4) + 0.25 * sin((v_world.x + v_world.z) * 2.9 + wave_time);
		float crest_foam = smoothstep(1.0 - foam_crest, 1.0 - foam_crest + 0.25, v_crest) * step(0.001, foam_crest);
		float foam = clamp(shore * (0.55 + 0.45 * pattern) + crest_foam * pattern, 0.0, 1.0);

		ALBEDO = mix(col * fade, foam_color.rgb, foam);
		// Red light is absorbed first, blue last, so deep water turns blue and the sea floor loses its warm colors.
		vec3 transmittance = exp(-seen / max(clarity, 0.01) * vec3(1.0, 0.45, 0.25));
		EMISSION = scene * transmittance * (1.0 - foam);
		ROUGHNESS = mix(roughness, 0.8, foam);
		SPECULAR = 0.5;
		METALLIC = 0.0;
		ALPHA = 1.0;
	}
}
)";

static const char *WATER_OVERLAY_SHADER_CODE = R"(
// Godot-Noa: fog that covers the screen while the camera is under a BBWater.
shader_type spatial;
render_mode unshaded, depth_test_disabled, cull_disabled, blend_mix, fog_disabled;

uniform sampler2D depth_tex : hint_depth_texture, repeat_disable, filter_nearest;
uniform vec4 fog_color : source_color = vec4(0.0, 0.12, 0.22, 1.0);
uniform float density = 0.12;

void vertex() {
	POSITION = vec4(VERTEX.xy, 1.0, 1.0);
}

void fragment() {
	float raw = texture(depth_tex, SCREEN_UV).x;
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	vec3 ndc = vec3(SCREEN_UV, raw) * 2.0 - 1.0;
#else
	vec3 ndc = vec3(SCREEN_UV * 2.0 - 1.0, raw);
#endif
	vec4 v = INV_PROJECTION_MATRIX * vec4(ndc, 1.0);
	v.xyz /= v.w;
	float dist = clamp(length(v.xyz), 0.0, 300.0);
	ALBEDO = fog_color.rgb;
	ALPHA = clamp(1.0 - exp(-dist * density), 0.0, 1.0) * 0.97 + 0.03;
}
)";

void BBWater::cleanup_static() {
	shader.unref();
	overlay_shader.unref();
}

void BBWater::_update_waves() {
	const float base_angle = Math::deg_to_rad(wave_direction);
	const float angle_offsets[WAVE_COUNT] = { 0.0f, 0.35f, -0.5f, 0.9f };
	const float length_factors[WAVE_COUNT] = { 1.0f, 0.62f, 0.38f, 0.23f };
	const float amplitude_factors[WAVE_COUNT] = { 1.0f, 0.55f, 0.3f, 0.15f };
	const int n = CLAMP(wave_count, 1, WAVE_COUNT);
	for (int i = 0; i < WAVE_COUNT; i++) {
		if (i >= n) {
			waves[i] = Vector4(1, 0, 1, 0);
			wave_extra[i] = Vector2(0, 0);
			continue;
		}
		const float angle = base_angle + angle_offsets[i] * wave_spread;
		const float k = Math::TAU / MAX(wave_length * length_factors[i], 0.05f);
		const float a = wave_amplitude * amplitude_factors[i];
		const float omega = Math::sqrt(9.81f * k) * wave_speed;
		// Steepness spread over the waves keeps the crests from looping over themselves.
		const float q = a > 0.0f ? wave_steepness / (k * a * n) : 0.0f;
		waves[i] = Vector4(Math::cos(angle), Math::sin(angle), k, a);
		wave_extra[i] = Vector2(omega, q);
	}
}

void BBWater::_push_parameters() {
	if (material.is_null()) {
		return;
	}
	PackedVector4Array w;
	PackedVector4Array e;
	for (int i = 0; i < WAVE_COUNT; i++) {
		w.push_back(waves[i]);
		e.push_back(Vector4(wave_extra[i].x, wave_extra[i].y, 0, 0));
	}
	material->set_shader_parameter("waves", w);
	material->set_shader_parameter("wave_extra", e);
	material->set_shader_parameter("wave_time", wave_time);
	material->set_shader_parameter("wave_steepness", wave_steepness);
	material->set_shader_parameter("shallow_color", shallow_color);
	material->set_shader_parameter("deep_color", deep_color);
	material->set_shader_parameter("depth_fade", depth_fade);
	material->set_shader_parameter("clarity", clarity);
	material->set_shader_parameter("refraction_strength", refraction_strength);
	material->set_shader_parameter("roughness", roughness);
	material->set_shader_parameter("detail_strength", detail_strength);
	material->set_shader_parameter("detail_scale", detail_scale);
	material->set_shader_parameter("foam_color", foam_color);
	material->set_shader_parameter("foam_distance", foam_distance);
	material->set_shader_parameter("foam_crest", foam_crest);
	if (overlay_material.is_valid()) {
		overlay_material->set_shader_parameter("fog_color", deep_color.lerp(shallow_color, 0.25f));
		overlay_material->set_shader_parameter("density", underwater_density);
	}
	if (instance.is_valid()) {
		RenderingServer::get_singleton()->instance_set_extra_visibility_margin(instance, wave_amplitude * 2.0f + 1.0f);
	}
}

void BBWater::_create_instances() {
	if (instance.is_valid() || !is_inside_tree()) {
		return;
	}
	if (shader.is_null()) {
		shader.instantiate();
		shader->set_code(WATER_SHADER_CODE);
	}
	if (overlay_shader.is_null()) {
		overlay_shader.instantiate();
		overlay_shader->set_code(WATER_OVERLAY_SHADER_CODE);
	}
	material.instantiate();
	material->set_shader(shader);
	overlay_material.instantiate();
	overlay_material->set_shader(overlay_shader);
	overlay_material->set_render_priority(127);
	plane.instantiate();
	plane->set_orientation(PlaneMesh::FACE_Y);
	overlay_quad.instantiate();
	overlay_quad->set_size(Vector2(2, 2));
	overlay_quad->set_flip_faces(false);

	RenderingServer *rs = RenderingServer::get_singleton();
	const RID scenario = get_world_3d()->get_scenario();
	instance = rs->instance_create2(plane->get_rid(), scenario);
	rs->instance_attach_object_instance_id(instance, get_instance_id());
	rs->instance_geometry_set_material_override(instance, material->get_rid());
	rs->instance_geometry_set_cast_shadows_setting(instance, RSE::SHADOW_CASTING_SETTING_OFF);
	overlay_instance = rs->instance_create2(overlay_quad->get_rid(), scenario);
	rs->instance_attach_object_instance_id(overlay_instance, get_instance_id());
	rs->instance_geometry_set_material_override(overlay_instance, overlay_material->get_rid());
	rs->instance_geometry_set_cast_shadows_setting(overlay_instance, RSE::SHADOW_CASTING_SETTING_OFF);
	rs->instance_set_custom_aabb(overlay_instance, AABB(Vector3(-100000, -100000, -100000), Vector3(200000, 200000, 200000)));
	rs->instance_set_visible(overlay_instance, false);
	mesh_dirty = true;
	_update_waves();
	_push_parameters();
}

void BBWater::_free_instances() {
	RenderingServer *rs = RenderingServer::get_singleton();
	if (instance.is_valid()) {
		rs->free_rid(instance);
		instance = RID();
	}
	if (overlay_instance.is_valid()) {
		rs->free_rid(overlay_instance);
		overlay_instance = RID();
	}
	plane.unref();
	overlay_quad.unref();
	material.unref();
	overlay_material.unref();
}

void BBWater::_update_mesh() {
	if (plane.is_null()) {
		return;
	}
	plane->set_size(size);
	plane->set_subdivide_width(MAX(subdivisions - 1, 0));
	plane->set_subdivide_depth(MAX(subdivisions - 1, 0));
	mesh_dirty = false;
}

Vector3 BBWater::_get_focus_position() const {
	Camera3D *cam = nullptr;
#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint() && EditorInterface::get_singleton()) {
		SubViewport *vp = EditorInterface::get_singleton()->get_editor_viewport_3d(0);
		if (vp) {
			cam = vp->get_camera_3d();
		}
	}
#endif
	if (!cam) {
		const Viewport *vp = get_viewport();
		if (vp) {
			cam = vp->get_camera_3d();
		}
	}
	return cam ? cam->get_global_position() : get_global_position();
}

void BBWater::_update_transform(const Vector3 &p_focus) {
	Vector3 origin = get_global_position();
	if (follow_camera) {
		// Move in whole cells, so the vertices stay where they are in the world and the waves do not swim.
		const float step_x = size.x / MAX(subdivisions, 1);
		const float step_z = size.y / MAX(subdivisions, 1);
		origin.x = Math::round(p_focus.x / step_x) * step_x;
		origin.z = Math::round(p_focus.z / step_z) * step_z;
	}
	RenderingServer::get_singleton()->instance_set_transform(instance, Transform3D(Basis(), origin));
}

void BBWater::_update_visibility() {
	if (!instance.is_valid()) {
		return;
	}
	RenderingServer *rs = RenderingServer::get_singleton();
	const bool show = is_visible_in_tree();
	rs->instance_set_visible(instance, show);
	rs->instance_set_visible(overlay_instance, show && underwater_effect && underwater_now);
}

Vector3 BBWater::_displacement(const Vector2 &p_world_xz) const {
	Vector3 d;
	for (int i = 0; i < WAVE_COUNT; i++) {
		const Vector4 &w = waves[i];
		if (w.w <= 0.0f) {
			continue;
		}
		const float f = w.z * (w.x * p_world_xz.x + w.y * p_world_xz.y) - wave_extra[i].x * wave_time;
		const float c = Math::cos(f);
		d.x += wave_extra[i].y * w.w * w.x * c;
		d.z += wave_extra[i].y * w.w * w.y * c;
		d.y += w.w * Math::sin(f);
	}
	return d;
}

float BBWater::get_height_at(const Vector3 &p_world_position) const {
	const Vector3 origin = get_global_position();
	if (!follow_camera) {
		if (Math::abs(p_world_position.x - origin.x) > size.x * 0.5f || Math::abs(p_world_position.z - origin.z) > size.y * 0.5f) {
			return NAN;
		}
	}
	// The wave moves the surface sideways as well: find the spot that ends up above the query position.
	const Vector2 target(p_world_position.x, p_world_position.z);
	Vector2 p = target;
	for (int i = 0; i < 4; i++) {
		const Vector3 d = _displacement(p);
		p = target - Vector2(d.x, d.z);
	}
	return origin.y + _displacement(p).y;
}

bool BBWater::is_point_underwater(const Vector3 &p_world_position) const {
	const float h = get_height_at(p_world_position);
	return !Math::is_nan(h) && p_world_position.y < h;
}

void BBWater::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			_create_instances();
			set_process_internal(true);
		} break;
		case NOTIFICATION_EXIT_TREE: {
			set_process_internal(false);
			_free_instances();
			underwater_now = false;
		} break;
		case NOTIFICATION_VISIBILITY_CHANGED: {
			_update_visibility();
		} break;
		case NOTIFICATION_INTERNAL_PROCESS: {
			if (!instance.is_valid()) {
				return;
			}
			if (mesh_dirty) {
				_update_mesh();
			}
			wave_time += get_process_delta_time();
			if (material.is_valid()) {
				material->set_shader_parameter("wave_time", wave_time);
			}
			const Vector3 focus = _get_focus_position();
			_update_transform(focus);
			const bool was = underwater_now;
			underwater_now = is_point_underwater(focus);
			if (was != underwater_now) {
				_update_visibility();
			}
		} break;
	}
}

#define WATER_SETTER(m_name, m_type, m_var, m_expr, m_after) \
	void BBWater::m_name(m_type p_value) { \
		m_var = m_expr; \
		m_after; \
	}

#define WATER_PUSH \
	_push_parameters()
#define WATER_WAVES \
	_update_waves(); \
	_push_parameters()

void BBWater::set_size(const Vector2 &p_size) {
	size = Vector2(MAX(p_size.x, 0.1f), MAX(p_size.y, 0.1f));
	mesh_dirty = true;
	update_configuration_warnings();
}

void BBWater::set_subdivisions(int p_subdivisions) {
	subdivisions = CLAMP(p_subdivisions, 1, 1024);
	mesh_dirty = true;
}

void BBWater::set_follow_camera(bool p_enabled) {
	follow_camera = p_enabled;
}

WATER_SETTER(set_shallow_color, const Color &, shallow_color, p_value, WATER_PUSH)
WATER_SETTER(set_deep_color, const Color &, deep_color, p_value, WATER_PUSH)
WATER_SETTER(set_depth_fade, float, depth_fade, MAX(p_value, 0.01f), WATER_PUSH)
WATER_SETTER(set_clarity, float, clarity, MAX(p_value, 0.01f), WATER_PUSH)
WATER_SETTER(set_refraction_strength, float, refraction_strength, MAX(p_value, 0.0f), WATER_PUSH)
WATER_SETTER(set_roughness, float, roughness, CLAMP(p_value, 0.0f, 1.0f), WATER_PUSH)
WATER_SETTER(set_wave_amplitude, float, wave_amplitude, MAX(p_value, 0.0f), WATER_WAVES)
WATER_SETTER(set_wave_length, float, wave_length, MAX(p_value, 0.1f), WATER_WAVES)
WATER_SETTER(set_wave_speed, float, wave_speed, MAX(p_value, 0.0f), WATER_WAVES)
WATER_SETTER(set_wave_steepness, float, wave_steepness, CLAMP(p_value, 0.0f, 1.0f), WATER_WAVES)
WATER_SETTER(set_wave_direction, float, wave_direction, p_value, WATER_WAVES)
WATER_SETTER(set_wave_count, int, wave_count, CLAMP(p_value, 1, WAVE_COUNT), WATER_WAVES)
WATER_SETTER(set_wave_spread, float, wave_spread, MAX(p_value, 0.0f), WATER_WAVES)
WATER_SETTER(set_detail_strength, float, detail_strength, MAX(p_value, 0.0f), WATER_PUSH)
WATER_SETTER(set_detail_scale, float, detail_scale, MAX(p_value, 0.01f), WATER_PUSH)
WATER_SETTER(set_foam_color, const Color &, foam_color, p_value, WATER_PUSH)
WATER_SETTER(set_foam_distance, float, foam_distance, MAX(p_value, 0.01f), WATER_PUSH)
WATER_SETTER(set_foam_crest, float, foam_crest, CLAMP(p_value, 0.0f, 1.0f), WATER_PUSH)
WATER_SETTER(set_underwater_density, float, underwater_density, MAX(p_value, 0.0f), WATER_PUSH)

void BBWater::set_underwater_effect(bool p_enabled) {
	underwater_effect = p_enabled;
	_update_visibility();
}

void BBWater::set_wave_time(float p_time) {
	wave_time = p_time;
	_push_parameters();
}

PackedStringArray BBWater::get_configuration_warnings() const {
	PackedStringArray warnings = Node3D::get_configuration_warnings();
	if (size.x * size.y > 0 && subdivisions > 0 && MAX(size.x, size.y) / subdivisions > wave_length * 0.5f && !follow_camera) {
		warnings.push_back(RTR("The cells of the water mesh are larger than half a wave length, so the waves look jagged. Raise Subdivisions or lower Size."));
	}
	return warnings;
}

void BBWater::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_size", "size"), &BBWater::set_size);
	ClassDB::bind_method(D_METHOD("get_size"), &BBWater::get_size);
	ClassDB::bind_method(D_METHOD("set_subdivisions", "subdivisions"), &BBWater::set_subdivisions);
	ClassDB::bind_method(D_METHOD("get_subdivisions"), &BBWater::get_subdivisions);
	ClassDB::bind_method(D_METHOD("set_follow_camera", "enabled"), &BBWater::set_follow_camera);
	ClassDB::bind_method(D_METHOD("is_following_camera"), &BBWater::is_following_camera);
	ClassDB::bind_method(D_METHOD("set_shallow_color", "color"), &BBWater::set_shallow_color);
	ClassDB::bind_method(D_METHOD("get_shallow_color"), &BBWater::get_shallow_color);
	ClassDB::bind_method(D_METHOD("set_deep_color", "color"), &BBWater::set_deep_color);
	ClassDB::bind_method(D_METHOD("get_deep_color"), &BBWater::get_deep_color);
	ClassDB::bind_method(D_METHOD("set_depth_fade", "depth"), &BBWater::set_depth_fade);
	ClassDB::bind_method(D_METHOD("get_depth_fade"), &BBWater::get_depth_fade);
	ClassDB::bind_method(D_METHOD("set_clarity", "clarity"), &BBWater::set_clarity);
	ClassDB::bind_method(D_METHOD("get_clarity"), &BBWater::get_clarity);
	ClassDB::bind_method(D_METHOD("set_refraction_strength", "strength"), &BBWater::set_refraction_strength);
	ClassDB::bind_method(D_METHOD("get_refraction_strength"), &BBWater::get_refraction_strength);
	ClassDB::bind_method(D_METHOD("set_roughness", "roughness"), &BBWater::set_roughness);
	ClassDB::bind_method(D_METHOD("get_roughness"), &BBWater::get_roughness);
	ClassDB::bind_method(D_METHOD("set_wave_amplitude", "amplitude"), &BBWater::set_wave_amplitude);
	ClassDB::bind_method(D_METHOD("get_wave_amplitude"), &BBWater::get_wave_amplitude);
	ClassDB::bind_method(D_METHOD("set_wave_length", "length"), &BBWater::set_wave_length);
	ClassDB::bind_method(D_METHOD("get_wave_length"), &BBWater::get_wave_length);
	ClassDB::bind_method(D_METHOD("set_wave_speed", "speed"), &BBWater::set_wave_speed);
	ClassDB::bind_method(D_METHOD("get_wave_speed"), &BBWater::get_wave_speed);
	ClassDB::bind_method(D_METHOD("set_wave_steepness", "steepness"), &BBWater::set_wave_steepness);
	ClassDB::bind_method(D_METHOD("get_wave_steepness"), &BBWater::get_wave_steepness);
	ClassDB::bind_method(D_METHOD("set_wave_direction", "degrees"), &BBWater::set_wave_direction);
	ClassDB::bind_method(D_METHOD("get_wave_direction"), &BBWater::get_wave_direction);
	ClassDB::bind_method(D_METHOD("set_wave_count", "count"), &BBWater::set_wave_count);
	ClassDB::bind_method(D_METHOD("get_wave_count"), &BBWater::get_wave_count);
	ClassDB::bind_method(D_METHOD("set_wave_spread", "spread"), &BBWater::set_wave_spread);
	ClassDB::bind_method(D_METHOD("get_wave_spread"), &BBWater::get_wave_spread);
	ClassDB::bind_method(D_METHOD("set_detail_strength", "strength"), &BBWater::set_detail_strength);
	ClassDB::bind_method(D_METHOD("get_detail_strength"), &BBWater::get_detail_strength);
	ClassDB::bind_method(D_METHOD("set_detail_scale", "scale"), &BBWater::set_detail_scale);
	ClassDB::bind_method(D_METHOD("get_detail_scale"), &BBWater::get_detail_scale);
	ClassDB::bind_method(D_METHOD("set_foam_color", "color"), &BBWater::set_foam_color);
	ClassDB::bind_method(D_METHOD("get_foam_color"), &BBWater::get_foam_color);
	ClassDB::bind_method(D_METHOD("set_foam_distance", "distance"), &BBWater::set_foam_distance);
	ClassDB::bind_method(D_METHOD("get_foam_distance"), &BBWater::get_foam_distance);
	ClassDB::bind_method(D_METHOD("set_foam_crest", "amount"), &BBWater::set_foam_crest);
	ClassDB::bind_method(D_METHOD("get_foam_crest"), &BBWater::get_foam_crest);
	ClassDB::bind_method(D_METHOD("set_underwater_effect", "enabled"), &BBWater::set_underwater_effect);
	ClassDB::bind_method(D_METHOD("has_underwater_effect"), &BBWater::has_underwater_effect);
	ClassDB::bind_method(D_METHOD("set_underwater_density", "density"), &BBWater::set_underwater_density);
	ClassDB::bind_method(D_METHOD("get_underwater_density"), &BBWater::get_underwater_density);
	ClassDB::bind_method(D_METHOD("set_wave_time", "time"), &BBWater::set_wave_time);
	ClassDB::bind_method(D_METHOD("get_wave_time"), &BBWater::get_wave_time);

	ClassDB::bind_method(D_METHOD("get_height_at", "world_position"), &BBWater::get_height_at);
	ClassDB::bind_method(D_METHOD("is_point_underwater", "world_position"), &BBWater::is_point_underwater);
	ClassDB::bind_method(D_METHOD("is_camera_underwater"), &BBWater::is_camera_underwater);

	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "size", PROPERTY_HINT_RANGE, "1,10000,0.1,or_greater,suffix:m"), "set_size", "get_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "subdivisions", PROPERTY_HINT_RANGE, "1,1024,1"), "set_subdivisions", "get_subdivisions");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "follow_camera"), "set_follow_camera", "is_following_camera");

	ADD_GROUP("Color", "");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "shallow_color"), "set_shallow_color", "get_shallow_color");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "deep_color"), "set_deep_color", "get_deep_color");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "depth_fade", PROPERTY_HINT_RANGE, "0.01,100,0.01,or_greater,suffix:m"), "set_depth_fade", "get_depth_fade");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "clarity", PROPERTY_HINT_RANGE, "0.01,100,0.01,or_greater,suffix:m"), "set_clarity", "get_clarity");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "refraction_strength", PROPERTY_HINT_RANGE, "0,0.5,0.001"), "set_refraction_strength", "get_refraction_strength");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "roughness", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_roughness", "get_roughness");

	ADD_GROUP("Waves", "wave_");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wave_amplitude", PROPERTY_HINT_RANGE, "0,10,0.01,or_greater,suffix:m"), "set_wave_amplitude", "get_wave_amplitude");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wave_length", PROPERTY_HINT_RANGE, "0.1,500,0.1,or_greater,suffix:m"), "set_wave_length", "get_wave_length");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wave_speed", PROPERTY_HINT_RANGE, "0,5,0.01,or_greater"), "set_wave_speed", "get_wave_speed");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wave_steepness", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_wave_steepness", "get_wave_steepness");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wave_direction", PROPERTY_HINT_RANGE, "-180,180,0.1,suffix:°"), "set_wave_direction", "get_wave_direction");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "wave_count", PROPERTY_HINT_RANGE, "1,4,1"), "set_wave_count", "get_wave_count");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wave_spread", PROPERTY_HINT_RANGE, "0,3,0.01"), "set_wave_spread", "get_wave_spread");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wave_time", PROPERTY_HINT_NONE, "suffix:s", PROPERTY_USAGE_NONE), "set_wave_time", "get_wave_time");

	ADD_GROUP("Ripples", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "detail_strength", PROPERTY_HINT_RANGE, "0,1,0.01,or_greater"), "set_detail_strength", "get_detail_strength");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "detail_scale", PROPERTY_HINT_RANGE, "0.1,20,0.1,or_greater"), "set_detail_scale", "get_detail_scale");

	ADD_GROUP("Foam", "foam_");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "foam_color"), "set_foam_color", "get_foam_color");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "foam_distance", PROPERTY_HINT_RANGE, "0.01,10,0.01,or_greater,suffix:m"), "set_foam_distance", "get_foam_distance");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "foam_crest", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_foam_crest", "get_foam_crest");

	ADD_GROUP("Underwater", "underwater_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "underwater_effect"), "set_underwater_effect", "has_underwater_effect");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "underwater_density", PROPERTY_HINT_RANGE, "0,2,0.001,or_greater"), "set_underwater_density", "get_underwater_density");
}

BBWater::BBWater() {
	_update_waves();
}

BBWater::~BBWater() {
	_free_instances();
}
