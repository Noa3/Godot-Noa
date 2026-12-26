/**************************************************************************/
/*  light_beam_3d.cpp                                                     */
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

#include "light_beam_3d.h"

#include "core/object/class_db.h"
#include "scene/3d/light_3d.h"
#include "scene/resources/3d/primitive_meshes.h"

Ref<Shader> LightBeam3D::cone_shader;
Ref<Shader> LightBeam3D::sphere_shader;
Ref<ArrayMesh> LightBeam3D::cone_mesh;
Ref<Mesh> LightBeam3D::sphere_mesh;

// The shader is made of parts: the same code for both shapes, and the part that knows the shape.
static const char *BEAM_COMMON = R"(
// Godot-Noa: the volume of a LightBeam3D. The back faces of a unit shape are drawn, and every pixel ray-marches the
// part of its ray that lies inside the shape and in front of the scene.
shader_type spatial;
render_mode unshaded, blend_add, cull_front, depth_test_disabled, depth_draw_never, fog_disabled;

uniform sampler2D depth_tex : hint_depth_texture, repeat_disable, filter_nearest;
uniform vec3 beam_color = vec3(1.0);
uniform float length_m = 10.0;
uniform float edge_softness = 0.6;
uniform float falloff = 1.5;
uniform float core_size = 0.3;
uniform float dust = 0.3;
uniform float dust_scale = 1.5;
uniform float dust_speed = 0.1;
uniform float anisotropy = 0.3;
uniform float near_fade = 1.0;
uniform int steps = 20;
uniform bool shadow_maps = true; // Read the shadow map of the light (Forward+ and Mobile).

// The camera ray in the space of the unit shape: origin and the three rows of the linear part of the inverse model-view matrix.
varying vec3 v_o;
varying vec3 v_r0;
varying vec3 v_r1;
varying vec3 v_r2;
varying vec3 v_apex; // The light, in view space.

void vertex() {
	mat4 inv_mv = inverse(MODELVIEW_MATRIX);
	v_o = inv_mv[3].xyz;
	v_r0 = vec3(inv_mv[0][0], inv_mv[1][0], inv_mv[2][0]);
	v_r1 = vec3(inv_mv[0][1], inv_mv[1][1], inv_mv[2][1]);
	v_r2 = vec3(inv_mv[0][2], inv_mv[1][2], inv_mv[2][2]);
	v_apex = MODELVIEW_MATRIX[3].xyz;
}

float hash13(vec3 p) {
	p = fract(p * 0.1031);
	p += dot(p, p.zyx + 31.32);
	return fract((p.x + p.y) * p.z);
}

float value_noise(vec3 x) {
	vec3 i = floor(x);
	vec3 f = fract(x);
	f = f * f * (3.0 - 2.0 * f);
	float n000 = hash13(i);
	float n100 = hash13(i + vec3(1.0, 0.0, 0.0));
	float n010 = hash13(i + vec3(0.0, 1.0, 0.0));
	float n110 = hash13(i + vec3(1.0, 1.0, 0.0));
	float n001 = hash13(i + vec3(0.0, 0.0, 1.0));
	float n101 = hash13(i + vec3(1.0, 0.0, 1.0));
	float n011 = hash13(i + vec3(0.0, 1.0, 1.0));
	float n111 = hash13(i + vec3(1.0, 1.0, 1.0));
	return mix(mix(mix(n000, n100, f.x), mix(n010, n110, f.x), f.y), mix(mix(n001, n101, f.x), mix(n011, n111, f.x), f.y), f.z);
}

// Henyey-Greenstein, scaled so that anisotropy 0 gives 1: light that comes toward the viewer is scattered more.
float phase(float c, float g) {
	float g2 = g * g;
	return (1.0 - g2) / pow(max(1.0 + g2 - 2.0 * g * c, 0.0001), 1.5);
}

// Distance along the view ray to the scene (a big number for the sky).
float scene_distance(vec2 uv, mat4 inv_projection) {
	float d = textureLod(depth_tex, uv, 0.0).x;
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	if (d >= 0.99999) {
		return 1e9;
	}
	vec3 ndc = vec3(uv, d) * 2.0 - 1.0;
#else
	if (d <= 0.00001) {
		return 1e9;
	}
	vec3 ndc = vec3(uv * 2.0 - 1.0, d);
#endif
	vec4 v = inv_projection * vec4(ndc, 1.0);
	return length(v.xyz / v.w);
}

// Keeps c0 + c1 * t >= 0 on [lo, hi].
void clip_half_line(float c0, float c1, inout float lo, inout float hi) {
	if (abs(c1) < 1e-8) {
		if (c0 < 0.0) {
			lo = 1e9;
			hi = -1e9;
		}
	} else if (c1 > 0.0) {
		lo = max(lo, -c0 / c1);
	} else {
		hi = min(hi, -c0 / c1);
	}
}

// The real shadow map of the light, where the renderer gives it to the shader (Forward+ and Mobile).
#if CURRENT_RENDERER != RENDERER_COMPATIBILITY
const bool MAPS_AVAILABLE = true;
int map_find_spot(vec3 position) {
	return shadow_find_spot(position);
}
int map_find_omni(vec3 position) {
	return shadow_find_omni(position);
}
float map_shadow_spot(int light, vec3 position) {
	return shadow_spot(light, position);
}
float map_shadow_omni(int light, vec3 position) {
	return shadow_omni(light, position);
}
#else
const bool MAPS_AVAILABLE = false;
int map_find_spot(vec3 position) {
	return -1;
}
int map_find_omni(vec3 position) {
	return -1;
}
float map_shadow_spot(int light, vec3 position) {
	return 1.0;
}
float map_shadow_omni(int light, vec3 position) {
	return 1.0;
}
#endif
)";
static const char *BEAM_CONE = R"(
const bool BEAM_IS_SPOT = true;
// Unit cone: tip at the origin, axis along -Z, radius equal to the length (so the radius is 1 at the far end, z = -1).
bool shape_interval(vec3 o, vec3 d, out vec2 range_t) {
	range_t = vec2(0.0); // Set first: an out parameter that is only set after an early return makes invalid SPIR-V in some compilers.
	float lo = -1e9;
	float hi = 1e9;
	float s0 = -o.z;
	float sd = -d.z;
	clip_half_line(s0, sd, lo, hi); // s >= 0
	clip_half_line(1.0 - s0, -sd, lo, hi); // s <= 1
	// |xy| <= s, with s >= 0 already guaranteed: the solid cone is where |xy|^2 - s^2 <= 0.
	float a = dot(d.xy, d.xy) - sd * sd;
	float b = 2.0 * (dot(o.xy, d.xy) - s0 * sd);
	float c = dot(o.xy, o.xy) - s0 * s0;
	if (abs(a) < 1e-9) {
		if (abs(b) < 1e-9) {
			if (c > 0.0) {
				return false;
			}
		} else if (b > 0.0) {
			hi = min(hi, -c / b);
		} else {
			lo = max(lo, -c / b);
		}
	} else {
		float disc = b * b - 4.0 * a * c;
		if (disc < 0.0) {
			if (a > 0.0) {
				return false;
			}
		} else {
			float q = sqrt(disc);
			float r1 = (-b - q) / (2.0 * a);
			float r2 = (-b + q) / (2.0 * a);
			if (r1 > r2) {
				float tmp = r1;
				r1 = r2;
				r2 = tmp;
			}
			if (a > 0.0) {
				lo = max(lo, r1);
				hi = min(hi, r2);
			} else {
				// Inside on both outer sides of the roots, one of them belongs to the mirrored cone behind the tip.
				float a_hi = min(hi, r1);
				float b_lo = max(lo, r2);
				if (a_hi - lo >= hi - b_lo) {
					hi = a_hi;
				} else {
					lo = b_lo;
				}
			}
		}
	}
	range_t = vec2(lo, hi);
	return hi > lo;
}

float shape_density(vec3 p) {
	float s = -p.z;
	if (s <= 0.0 || s >= 1.0) {
		return 0.0;
	}
	float u = length(p.xy) / s;
	if (u >= 1.0) {
		return 0.0;
	}
	float soft = max(edge_softness, 0.001);
	float edge = 1.0 - smoothstep(1.0 - soft, 1.0, u);
	return edge * edge * pow(1.0 - s, falloff);
}
)";
static const char *BEAM_SPHERE = R"(
const bool BEAM_IS_SPOT = false;
// Unit sphere around the light.
bool shape_interval(vec3 o, vec3 d, out vec2 range_t) {
	range_t = vec2(0.0); // Set first: an out parameter that is only set after an early return makes invalid SPIR-V in some compilers.
	float a = dot(d, d);
	float b = dot(o, d);
	float c = dot(o, o) - 1.0;
	float disc = b * b - a * c;
	if (disc <= 0.0) {
		return false;
	}
	float q = sqrt(disc);
	range_t = vec2((-b - q) / a, (-b + q) / a);
	return true;
}

float shape_density(vec3 p) {
	float r = length(p);
	if (r >= 1.0) {
		return 0.0;
	}
	float core = r * length_m / max(core_size, 0.01);
	return pow(1.0 - r, falloff) / (1.0 + core * core);
}
)";
static const char *BEAM_FRAGMENT = R"(
void fragment() {
	vec3 dv = normalize(VERTEX);
	vec3 o = v_o;
	vec3 d = vec3(dot(v_r0, dv), dot(v_r1, dv), dot(v_r2, dv));
	vec2 range_t;
	if (!shape_interval(o, d, range_t)) {
		discard;
	}
	float t0 = max(range_t.x, 0.0);
	float t1 = min(range_t.y, scene_distance(SCREEN_UV, INV_PROJECTION_MATRIX));
	if (t1 <= t0) {
		discard;
	}

	int count = clamp(steps, 4, 64);
	float dt = (t1 - t0) / float(count);
	// A different start for every pixel hides the steps.
	float jitter = fract(52.9829189 * fract(dot(FRAGCOORD.xy, vec2(0.06711056, 0.00583715))));
	float sum = 0.0;
	bool use_maps = MAPS_AVAILABLE && shadow_maps;
	int light_index = -1;
	if (use_maps) {
		light_index = BEAM_IS_SPOT ? map_find_spot(v_apex) : map_find_omni(v_apex);
	}
	for (int i = 0; i < count; i++) {
		float t = t0 + (float(i) + jitter) * dt;
		float dens = shape_density(o + d * t);
		if (dens > 0.0) {
			vec3 pv = dv * t;
			float ph = phase(dot(normalize(pv - v_apex), -dv), anisotropy);
			vec3 pw = (INV_VIEW_MATRIX * vec4(pv, 1.0)).xyz;
			float n = mix(1.0, 2.0 * value_noise(pw * dust_scale + vec3(0.0, TIME * dust_speed, 0.0)), dust);
			float fade = smoothstep(0.0, max(near_fade, 0.001), t);
			float vis = 1.0;
			if (use_maps) {
				vis = BEAM_IS_SPOT ? map_shadow_spot(light_index, pv) : map_shadow_omni(light_index, pv);
			}
			sum += dens * ph * n * fade * vis * dt;
		}
	}
	ALBEDO = beam_color * (sum / max(length_m, 0.01));
	ALPHA = 1.0;
}
)";

void LightBeam3D::cleanup() {
	cone_shader.unref();
	sphere_shader.unref();
	cone_mesh.unref();
	sphere_mesh.unref();
}

void LightBeam3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_shape", "shape"), &LightBeam3D::set_shape);
	ClassDB::bind_method(D_METHOD("get_shape"), &LightBeam3D::get_shape);
	ClassDB::bind_method(D_METHOD("set_follow_light", "follow"), &LightBeam3D::set_follow_light);
	ClassDB::bind_method(D_METHOD("get_follow_light"), &LightBeam3D::get_follow_light);
	ClassDB::bind_method(D_METHOD("set_color", "color"), &LightBeam3D::set_color);
	ClassDB::bind_method(D_METHOD("get_color"), &LightBeam3D::get_color);
	ClassDB::bind_method(D_METHOD("set_strength", "strength"), &LightBeam3D::set_strength);
	ClassDB::bind_method(D_METHOD("get_strength"), &LightBeam3D::get_strength);
	ClassDB::bind_method(D_METHOD("set_range", "range"), &LightBeam3D::set_range);
	ClassDB::bind_method(D_METHOD("get_range"), &LightBeam3D::get_range);
	ClassDB::bind_method(D_METHOD("set_angle", "angle"), &LightBeam3D::set_angle);
	ClassDB::bind_method(D_METHOD("get_angle"), &LightBeam3D::get_angle);
	ClassDB::bind_method(D_METHOD("set_edge_softness", "softness"), &LightBeam3D::set_edge_softness);
	ClassDB::bind_method(D_METHOD("get_edge_softness"), &LightBeam3D::get_edge_softness);
	ClassDB::bind_method(D_METHOD("set_falloff", "falloff"), &LightBeam3D::set_falloff);
	ClassDB::bind_method(D_METHOD("get_falloff"), &LightBeam3D::get_falloff);
	ClassDB::bind_method(D_METHOD("set_core_size", "size"), &LightBeam3D::set_core_size);
	ClassDB::bind_method(D_METHOD("get_core_size"), &LightBeam3D::get_core_size);
	ClassDB::bind_method(D_METHOD("set_dust", "dust"), &LightBeam3D::set_dust);
	ClassDB::bind_method(D_METHOD("get_dust"), &LightBeam3D::get_dust);
	ClassDB::bind_method(D_METHOD("set_dust_scale", "scale"), &LightBeam3D::set_dust_scale);
	ClassDB::bind_method(D_METHOD("get_dust_scale"), &LightBeam3D::get_dust_scale);
	ClassDB::bind_method(D_METHOD("set_dust_speed", "speed"), &LightBeam3D::set_dust_speed);
	ClassDB::bind_method(D_METHOD("get_dust_speed"), &LightBeam3D::get_dust_speed);
	ClassDB::bind_method(D_METHOD("set_anisotropy", "anisotropy"), &LightBeam3D::set_anisotropy);
	ClassDB::bind_method(D_METHOD("get_anisotropy"), &LightBeam3D::get_anisotropy);
	ClassDB::bind_method(D_METHOD("set_near_fade", "distance"), &LightBeam3D::set_near_fade);
	ClassDB::bind_method(D_METHOD("get_near_fade"), &LightBeam3D::get_near_fade);
	ClassDB::bind_method(D_METHOD("set_receive_shadows", "receive"), &LightBeam3D::set_receive_shadows);
	ClassDB::bind_method(D_METHOD("get_receive_shadows"), &LightBeam3D::get_receive_shadows);
	ClassDB::bind_method(D_METHOD("set_steps", "steps"), &LightBeam3D::set_steps);
	ClassDB::bind_method(D_METHOD("get_steps"), &LightBeam3D::get_steps);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "shape", PROPERTY_HINT_ENUM, "Auto,Cone,Sphere"), "set_shape", "get_shape");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "follow_light"), "set_follow_light", "get_follow_light");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "color", PROPERTY_HINT_COLOR_NO_ALPHA), "set_color", "get_color");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "strength", PROPERTY_HINT_RANGE, "0,10,0.01,or_greater"), "set_strength", "get_strength");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "range", PROPERTY_HINT_RANGE, "0,200,0.1,or_greater,suffix:m"), "set_range", "get_range");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "angle", PROPERTY_HINT_RANGE, "0,89,0.1,degrees"), "set_angle", "get_angle");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "edge_softness", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_edge_softness", "get_edge_softness");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "falloff", PROPERTY_HINT_RANGE, "0.1,8,0.05"), "set_falloff", "get_falloff");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "core_size", PROPERTY_HINT_RANGE, "0.01,5,0.01,or_greater,suffix:m"), "set_core_size", "get_core_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "dust", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_dust", "get_dust");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "dust_scale", PROPERTY_HINT_RANGE, "0.05,20,0.05"), "set_dust_scale", "get_dust_scale");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "dust_speed", PROPERTY_HINT_RANGE, "0,2,0.01"), "set_dust_speed", "get_dust_speed");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "anisotropy", PROPERTY_HINT_RANGE, "-0.95,0.95,0.01"), "set_anisotropy", "get_anisotropy");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "near_fade", PROPERTY_HINT_RANGE, "0,10,0.1,or_greater,suffix:m"), "set_near_fade", "get_near_fade");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "receive_shadows"), "set_receive_shadows", "get_receive_shadows");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "steps", PROPERTY_HINT_RANGE, "4,64,1"), "set_steps", "get_steps");

	BIND_ENUM_CONSTANT(SHAPE_AUTO);
	BIND_ENUM_CONSTANT(SHAPE_CONE);
	BIND_ENUM_CONSTANT(SHAPE_SPHERE);
}

// A cone with its tip at the origin, pointing down -Z, one unit long and one unit wide at the far end (closed).
static Ref<ArrayMesh> _make_cone_mesh() {
	const int segments = 32;
	Vector<Vector3> vertices;
	Vector<Vector3> normals;
	Vector<int32_t> indices;

	// Ring of the far end (index 0 .. segments-1), tip (segments), center of the cap (segments + 1).
	for (int i = 0; i < segments; i++) {
		const float a = Math::TAU * float(i) / float(segments);
		vertices.push_back(Vector3(Math::cos(a), Math::sin(a), -1.0f));
		normals.push_back(Vector3(Math::cos(a), Math::sin(a), 0.0f));
	}
	vertices.push_back(Vector3(0, 0, 0));
	normals.push_back(Vector3(0, 0, 1));
	vertices.push_back(Vector3(0, 0, -1));
	normals.push_back(Vector3(0, 0, -1));
	for (int i = 0; i < segments; i++) {
		const int j = (i + 1) % segments;
		// Side, seen from outside counter-clockwise.
		indices.push_back(segments);
		indices.push_back(j);
		indices.push_back(i);
		// Cap.
		indices.push_back(segments + 1);
		indices.push_back(i);
		indices.push_back(j);
	}

	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = vertices;
	arrays[Mesh::ARRAY_NORMAL] = normals;
	arrays[Mesh::ARRAY_INDEX] = indices;
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	return mesh;
}

void LightBeam3D::_ensure_instance() {
	if (mesh_instance) {
		return;
	}
	mesh_instance = memnew(MeshInstance3D);
	mesh_instance->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	mesh_instance->set_gi_mode(GeometryInstance3D::GI_MODE_DISABLED);
	add_child(mesh_instance, false, INTERNAL_MODE_FRONT);

	material.instantiate();
}

LightBeam3D::State LightBeam3D::_compute_state() const {
	State state;
	Light3D *light = follow_light ? Object::cast_to<Light3D>(get_parent()) : nullptr;
	SpotLight3D *spot = Object::cast_to<SpotLight3D>(light);
	OmniLight3D *omni = Object::cast_to<OmniLight3D>(light);

	state.cone = shape == SHAPE_CONE || (shape == SHAPE_AUTO && !omni);
	state.visible = is_visible_in_tree();

	float energy = 1.0f;
	Color light_color(1, 1, 1);
	float light_range = 10.0f;
	float light_angle = 30.0f;
	if (light) {
		state.visible = state.visible && light->is_visible_in_tree();
		energy = light->get_param(Light3D::PARAM_ENERGY);
		light_color = light->get_color().srgb_to_linear();
		light_range = light->get_param(Light3D::PARAM_RANGE);
		if (spot) {
			light_angle = spot->get_param(Light3D::PARAM_SPOT_ANGLE);
		}
	}
	state.length = range > 0.0f ? range : light_range;
	const float deg = angle > 0.0f ? angle : light_angle;
	state.half_angle = Math::deg_to_rad(CLAMP(deg, 0.5f, 89.0f));
	state.color = Color(color.r * light_color.r * energy * strength, color.g * light_color.g * energy * strength, color.b * light_color.b * energy * strength);
	if (state.color.r + state.color.g + state.color.b <= 0.0f) {
		state.visible = false;
	}
	return state;
}

void LightBeam3D::_push_parameters() {
	if (material.is_null()) {
		return;
	}
	material->set_shader_parameter("edge_softness", edge_softness);
	material->set_shader_parameter("falloff", falloff);
	material->set_shader_parameter("core_size", core_size);
	material->set_shader_parameter("dust", dust);
	material->set_shader_parameter("dust_scale", dust_scale);
	material->set_shader_parameter("dust_speed", dust_speed);
	material->set_shader_parameter("anisotropy", anisotropy);
	material->set_shader_parameter("near_fade", near_fade);
	material->set_shader_parameter("steps", steps);
	material->set_shader_parameter("shadow_maps", receive_shadows);
}

void LightBeam3D::_update(bool p_force) {
	if (!is_inside_tree()) {
		return;
	}
	_ensure_instance();
	const State state = _compute_state();
	if (!p_force && !dirty && state == applied) {
		return;
	}

	const bool shape_changed = p_force || state.cone != applied.cone || material->get_shader().is_null();
	applied = state;
	dirty = false;

	if (shape_changed) {
		Ref<Shader> &shader = state.cone ? cone_shader : sphere_shader;
		if (shader.is_null()) {
			shader.instantiate();
			shader->set_code(String(BEAM_COMMON) + String(state.cone ? BEAM_CONE : BEAM_SPHERE) + String(BEAM_FRAGMENT));
		}
		material->set_shader(shader);
		if (state.cone) {
			if (cone_mesh.is_null()) {
				cone_mesh = _make_cone_mesh();
			}
			mesh_instance->set_mesh(cone_mesh);
		} else {
			if (sphere_mesh.is_null()) {
				Ref<SphereMesh> sphere;
				sphere.instantiate();
				sphere->set_radius(1.0f);
				sphere->set_height(2.0f);
				sphere->set_radial_segments(24);
				sphere->set_rings(12);
				sphere_mesh = sphere;
			}
			mesh_instance->set_mesh(sphere_mesh);
		}
		mesh_instance->set_material_override(material);
		_push_parameters();
	}

	mesh_instance->set_visible(state.visible);
	// The unit shape is stretched to the real size: a cone is as long as the range and as wide as its angle says.
	if (state.cone) {
		const float radius = state.length * Math::tan(state.half_angle);
		mesh_instance->set_scale(Vector3(radius, radius, state.length));
	} else {
		mesh_instance->set_scale(Vector3(state.length, state.length, state.length));
	}
	material->set_shader_parameter("length_m", state.length);
	material->set_shader_parameter("beam_color", Vector3(state.color.r, state.color.g, state.color.b));
}

void LightBeam3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			_update(true);
			set_process(true);
		} break;
		case NOTIFICATION_PARENTED:
		case NOTIFICATION_VISIBILITY_CHANGED: {
			dirty = true;
		} break;
		case NOTIFICATION_PROCESS: {
			// Follows the light: turning it off, dimming it or changing its range changes the beam.
			_update(false);
		} break;
		case NOTIFICATION_EXIT_TREE: {
			set_process(false);
		} break;
	}
}

#define LIGHT_BEAM_SETTER(m_name, m_type, m_var, m_expr, m_push) \
	void LightBeam3D::set_##m_name(m_type p_value) { \
		m_var = m_expr; \
		dirty = true; \
		if (m_push) { \
			_push_parameters(); \
		} \
	}

void LightBeam3D::set_shape(Shape p_shape) {
	shape = p_shape;
	dirty = true;
}

LightBeam3D::Shape LightBeam3D::get_shape() const {
	return shape;
}

void LightBeam3D::set_receive_shadows(bool p_receive) {
	receive_shadows = p_receive;
	_push_parameters();
}

bool LightBeam3D::get_receive_shadows() const {
	return receive_shadows;
}

void LightBeam3D::set_follow_light(bool p_follow) {
	follow_light = p_follow;
	dirty = true;
}

bool LightBeam3D::get_follow_light() const {
	return follow_light;
}

void LightBeam3D::set_color(const Color &p_color) {
	color = p_color;
	dirty = true;
}

Color LightBeam3D::get_color() const {
	return color;
}

void LightBeam3D::set_strength(float p_strength) {
	strength = MAX(p_strength, 0.0f);
	dirty = true;
}

float LightBeam3D::get_strength() const {
	return strength;
}

void LightBeam3D::set_range(float p_range) {
	range = MAX(p_range, 0.0f);
	dirty = true;
}

float LightBeam3D::get_range() const {
	return range;
}

void LightBeam3D::set_angle(float p_angle) {
	angle = CLAMP(p_angle, 0.0f, 89.0f);
	dirty = true;
}

float LightBeam3D::get_angle() const {
	return angle;
}

LIGHT_BEAM_SETTER(edge_softness, float, edge_softness, CLAMP(p_value, 0.0f, 1.0f), true)
LIGHT_BEAM_SETTER(falloff, float, falloff, CLAMP(p_value, 0.1f, 8.0f), true)
LIGHT_BEAM_SETTER(core_size, float, core_size, MAX(p_value, 0.01f), true)
LIGHT_BEAM_SETTER(dust, float, dust, CLAMP(p_value, 0.0f, 1.0f), true)
LIGHT_BEAM_SETTER(dust_scale, float, dust_scale, CLAMP(p_value, 0.05f, 20.0f), true)
LIGHT_BEAM_SETTER(dust_speed, float, dust_speed, CLAMP(p_value, 0.0f, 2.0f), true)
LIGHT_BEAM_SETTER(anisotropy, float, anisotropy, CLAMP(p_value, -0.95f, 0.95f), true)
LIGHT_BEAM_SETTER(near_fade, float, near_fade, MAX(p_value, 0.0f), true)
LIGHT_BEAM_SETTER(steps, int, steps, CLAMP(p_value, 4, 64), true)

float LightBeam3D::get_edge_softness() const {
	return edge_softness;
}

float LightBeam3D::get_falloff() const {
	return falloff;
}

float LightBeam3D::get_core_size() const {
	return core_size;
}

float LightBeam3D::get_dust() const {
	return dust;
}

float LightBeam3D::get_dust_scale() const {
	return dust_scale;
}

float LightBeam3D::get_dust_speed() const {
	return dust_speed;
}

float LightBeam3D::get_anisotropy() const {
	return anisotropy;
}

float LightBeam3D::get_near_fade() const {
	return near_fade;
}

int LightBeam3D::get_steps() const {
	return steps;
}

LightBeam3D::LightBeam3D() {
}
