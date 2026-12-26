/**************************************************************************/
/*  fog_zone_3d.cpp                                                       */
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

#include "fog_zone_3d.h"

#include "core/config/engine.h"
#include "core/object/class_db.h"
#include "scene/3d/light_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "scene/resources/3d/primitive_meshes.h"

Ref<Shader> FogZone3D::box_shader;
Ref<Shader> FogZone3D::sphere_shader;
Ref<Mesh> FogZone3D::box_mesh;
Ref<Mesh> FogZone3D::sphere_mesh;

// The shader is made of parts: the same code for both shapes, and the part that knows the shape.
static const char *FOG_COMMON = R"(
// Godot-Noa: the volume of a FogZone3D. The back faces of a unit box (-0.5 .. 0.5) or unit sphere (radius 1) are drawn,
// and every pixel ray-marches the part of its view ray that lies inside the shape and in front of the scene.
shader_type spatial;
render_mode unshaded, blend_mix, cull_front, depth_test_disabled, depth_draw_never, fog_disabled;

uniform sampler2D depth_tex : hint_depth_texture, repeat_disable, filter_nearest;
uniform vec3 fog_color = vec3(0.8, 0.85, 0.9);
uniform float density = 0.08; // Per meter.
uniform vec3 shape_size = vec3(10.0, 4.0, 10.0); // Size of the shape in meters (for the soft edges and the height).
uniform float height_falloff = 0.0;
uniform float edge_softness = 0.5;
uniform float noise_amount = 0.4;
uniform float noise_scale = 0.3;
uniform float noise_speed = 0.05;
uniform vec3 wind = vec3(1.0, 0.0, 0.0);
uniform float ambient = 0.6;
uniform vec3 sun_light = vec3(0.0); // Colour times energy times glow; black if there is no sun.
uniform vec3 sun_direction = vec3(0.0, 1.0, 0.0); // Towards the sun, world space.
uniform float anisotropy = 0.5;
uniform float max_opacity = 0.95;
uniform int steps = 24;

varying vec3 v_o;
varying vec3 v_r0;
varying vec3 v_r1;
varying vec3 v_r2;

void vertex() {
	mat4 inv_mv = inverse(MODELVIEW_MATRIX);
	v_o = inv_mv[3].xyz;
	v_r0 = vec3(inv_mv[0][0], inv_mv[1][0], inv_mv[2][0]);
	v_r1 = vec3(inv_mv[0][1], inv_mv[1][1], inv_mv[2][1]);
	v_r2 = vec3(inv_mv[0][2], inv_mv[1][2], inv_mv[2][2]);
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

float cloud_noise(vec3 p) {
	return 0.6 * value_noise(p) + 0.3 * value_noise(p * 2.03 + 17.1) + 0.1 * value_noise(p * 4.1 + 3.7);
}

float phase(float c, float g) {
	float g2 = g * g;
	return (1.0 - g2) / pow(max(1.0 + g2 - 2.0 * g * c, 0.0001), 1.5);
}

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
)";
static const char *FOG_BOX = R"(
// Unit box from -0.5 to 0.5 on every axis.
bool shape_interval(vec3 o, vec3 d, out vec2 range_t) {
	vec3 dd = vec3(abs(d.x) < 1e-9 ? 1e-9 : d.x, abs(d.y) < 1e-9 ? 1e-9 : d.y, abs(d.z) < 1e-9 ? 1e-9 : d.z);
	vec3 inv = 1.0 / dd;
	vec3 t_a = (vec3(-0.5) - o) * inv;
	vec3 t_b = (vec3(0.5) - o) * inv;
	vec3 t_min = min(t_a, t_b);
	vec3 t_max = max(t_a, t_b);
	range_t = vec2(max(max(t_min.x, t_min.y), t_min.z), min(min(t_max.x, t_max.y), t_max.z));
	return range_t.y > range_t.x;
}

// 1 inside, going to 0 at the faces over a fraction of the size.
float shape_edge(vec3 p) {
	vec3 d = (vec3(0.5) - abs(p)) * shape_size; // Meters to the nearest face on every axis.
	float m = min(min(d.x, d.y), d.z);
	float width = max(edge_softness * 0.5 * min(min(shape_size.x, shape_size.y), shape_size.z), 0.001);
	return smoothstep(0.0, width, m);
}

float shape_height(vec3 p) {
	return p.y + 0.5;
}
)";
static const char *FOG_SPHERE = R"(
// Unit sphere.
bool shape_interval(vec3 o, vec3 d, out vec2 range_t) {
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

float shape_edge(vec3 p) {
	float soft = max(edge_softness, 0.001);
	return 1.0 - smoothstep(1.0 - soft, 1.0, length(p));
}

float shape_height(vec3 p) {
	return p.y * 0.5 + 0.5;
}
)";
static const char *FOG_FRAGMENT = R"(
void fragment() {
	vec3 dv = normalize(VERTEX);
	vec3 d = vec3(dot(v_r0, dv), dot(v_r1, dv), dot(v_r2, dv));
	vec2 range_t;
	if (!shape_interval(v_o, d, range_t)) {
		discard;
	}
	float t0 = max(range_t.x, 0.0);
	float t1 = min(range_t.y, scene_distance(SCREEN_UV, INV_PROJECTION_MATRIX));
	if (t1 <= t0) {
		discard;
	}

	int count = clamp(steps, 4, 64);
	float dt = (t1 - t0) / float(count);
	float jitter = fract(52.9829189 * fract(dot(FRAGCOORD.xy, vec2(0.06711056, 0.00583715))));
	vec3 sun_world = normalize(sun_direction);
	vec3 sun_view = normalize((VIEW_MATRIX * vec4(sun_world, 0.0)).xyz);
	// Seen from the camera: how much the sun's light is scattered toward the viewer along this ray.
	float sun_phase = phase(dot(sun_view, -dv), anisotropy);
	float tau = 0.0;
	for (int i = 0; i < count; i++) {
		float t = t0 + (float(i) + jitter) * dt;
		vec3 p = v_o + d * t;
		float dens = density * shape_edge(p) * exp(-shape_height(p) * height_falloff);
		if (noise_amount > 0.0) {
			vec3 pw = (INV_VIEW_MATRIX * vec4(dv * t, 1.0)).xyz;
			float n = cloud_noise(pw * noise_scale + wind * (TIME * noise_speed));
			dens *= mix(1.0, clamp(n * 2.0, 0.0, 2.0), noise_amount);
		}
		tau += dens * dt;
	}

	float opacity = min(1.0 - exp(-tau), max_opacity);
	vec3 light = fog_color * (ambient + sun_light * sun_phase);
	ALBEDO = light;
	ALPHA = opacity;
}
)";

// The ready-made looks. Colour, density, height falloff, noise (amount, scale, speed), ambient, sun glow, anisotropy.
struct FogPresetValues {
	Color color;
	float density;
	float height_falloff;
	float edge_softness;
	float noise_amount;
	float noise_scale;
	float noise_speed;
	float ambient;
	float sun_glow;
	float anisotropy;
};

static const FogPresetValues FOG_PRESETS[] = {
	{ Color(), 0, 0, 0, 0, 0, 0, 0, 0, 0 }, // Custom: not used.
	{ Color(0.78f, 0.85f, 0.95f), 0.10f, 3.5f, 0.6f, 0.5f, 0.25f, 0.05f, 0.7f, 1.0f, 0.6f }, // Morning mist
	{ Color(1.0f, 0.92f, 0.8f), 0.03f, 0.0f, 0.4f, 0.7f, 1.2f, 0.08f, 0.15f, 1.5f, 0.5f }, // Dusty room
	{ Color(0.7f, 0.85f, 0.7f), 0.04f, 1.0f, 0.5f, 0.35f, 0.2f, 0.04f, 0.5f, 1.2f, 0.5f }, // Forest haze
	{ Color(0.45f, 0.55f, 0.4f), 0.18f, 2.5f, 0.5f, 0.6f, 0.3f, 0.03f, 0.8f, 0.2f, 0.2f }, // Swamp
};

void FogZone3D::cleanup() {
	box_shader.unref();
	sphere_shader.unref();
	box_mesh.unref();
	sphere_mesh.unref();
}

void FogZone3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_shape", "shape"), &FogZone3D::set_shape);
	ClassDB::bind_method(D_METHOD("get_shape"), &FogZone3D::get_shape);
	ClassDB::bind_method(D_METHOD("set_preset", "preset"), &FogZone3D::set_preset);
	ClassDB::bind_method(D_METHOD("get_preset"), &FogZone3D::get_preset);
	ClassDB::bind_method(D_METHOD("set_size", "size"), &FogZone3D::set_size);
	ClassDB::bind_method(D_METHOD("get_size"), &FogZone3D::get_size);
	ClassDB::bind_method(D_METHOD("set_density", "density"), &FogZone3D::set_density);
	ClassDB::bind_method(D_METHOD("get_density"), &FogZone3D::get_density);
	ClassDB::bind_method(D_METHOD("set_color", "color"), &FogZone3D::set_color);
	ClassDB::bind_method(D_METHOD("get_color"), &FogZone3D::get_color);
	ClassDB::bind_method(D_METHOD("set_height_falloff", "falloff"), &FogZone3D::set_height_falloff);
	ClassDB::bind_method(D_METHOD("get_height_falloff"), &FogZone3D::get_height_falloff);
	ClassDB::bind_method(D_METHOD("set_edge_softness", "softness"), &FogZone3D::set_edge_softness);
	ClassDB::bind_method(D_METHOD("get_edge_softness"), &FogZone3D::get_edge_softness);
	ClassDB::bind_method(D_METHOD("set_noise_amount", "amount"), &FogZone3D::set_noise_amount);
	ClassDB::bind_method(D_METHOD("get_noise_amount"), &FogZone3D::get_noise_amount);
	ClassDB::bind_method(D_METHOD("set_noise_scale", "scale"), &FogZone3D::set_noise_scale);
	ClassDB::bind_method(D_METHOD("get_noise_scale"), &FogZone3D::get_noise_scale);
	ClassDB::bind_method(D_METHOD("set_noise_speed", "speed"), &FogZone3D::set_noise_speed);
	ClassDB::bind_method(D_METHOD("get_noise_speed"), &FogZone3D::get_noise_speed);
	ClassDB::bind_method(D_METHOD("set_wind", "wind"), &FogZone3D::set_wind);
	ClassDB::bind_method(D_METHOD("get_wind"), &FogZone3D::get_wind);
	ClassDB::bind_method(D_METHOD("set_ambient", "ambient"), &FogZone3D::set_ambient);
	ClassDB::bind_method(D_METHOD("get_ambient"), &FogZone3D::get_ambient);
	ClassDB::bind_method(D_METHOD("set_sun_glow", "glow"), &FogZone3D::set_sun_glow);
	ClassDB::bind_method(D_METHOD("get_sun_glow"), &FogZone3D::get_sun_glow);
	ClassDB::bind_method(D_METHOD("set_anisotropy", "anisotropy"), &FogZone3D::set_anisotropy);
	ClassDB::bind_method(D_METHOD("get_anisotropy"), &FogZone3D::get_anisotropy);
	ClassDB::bind_method(D_METHOD("set_max_opacity", "opacity"), &FogZone3D::set_max_opacity);
	ClassDB::bind_method(D_METHOD("get_max_opacity"), &FogZone3D::get_max_opacity);
	ClassDB::bind_method(D_METHOD("set_steps", "steps"), &FogZone3D::set_steps);
	ClassDB::bind_method(D_METHOD("get_steps"), &FogZone3D::get_steps);

	// The preset is a shortcut in the inspector: choosing one copies its values into the properties below, which are what gets saved.
	ADD_PROPERTY(PropertyInfo(Variant::INT, "preset", PROPERTY_HINT_ENUM, "Custom,Morning Mist,Dusty Room,Forest Haze,Swamp", PROPERTY_USAGE_EDITOR), "set_preset", "get_preset");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "shape", PROPERTY_HINT_ENUM, "Box,Ellipsoid"), "set_shape", "get_shape");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "size", PROPERTY_HINT_RANGE, "0.1,1000,0.1,or_greater,suffix:m"), "set_size", "get_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "density", PROPERTY_HINT_RANGE, "0,2,0.001,or_greater"), "set_density", "get_density");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "color", PROPERTY_HINT_COLOR_NO_ALPHA), "set_color", "get_color");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "height_falloff", PROPERTY_HINT_RANGE, "0,10,0.05,or_greater"), "set_height_falloff", "get_height_falloff");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "edge_softness", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_edge_softness", "get_edge_softness");
	ADD_GROUP("Noise", "noise_");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "noise_amount", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_noise_amount", "get_noise_amount");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "noise_scale", PROPERTY_HINT_RANGE, "0.02,5,0.01,or_greater"), "set_noise_scale", "get_noise_scale");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "noise_speed", PROPERTY_HINT_RANGE, "0,2,0.01"), "set_noise_speed", "get_noise_speed");
	ADD_GROUP("", "");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "wind"), "set_wind", "get_wind");
	ADD_GROUP("Light", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "ambient", PROPERTY_HINT_RANGE, "0,4,0.01,or_greater"), "set_ambient", "get_ambient");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "sun_glow", PROPERTY_HINT_RANGE, "0,8,0.01,or_greater"), "set_sun_glow", "get_sun_glow");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "anisotropy", PROPERTY_HINT_RANGE, "-0.95,0.95,0.01"), "set_anisotropy", "get_anisotropy");
	ADD_GROUP("Quality", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_opacity", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_max_opacity", "get_max_opacity");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "steps", PROPERTY_HINT_RANGE, "4,64,1"), "set_steps", "get_steps");

	BIND_ENUM_CONSTANT(SHAPE_BOX);
	BIND_ENUM_CONSTANT(SHAPE_ELLIPSOID);
	BIND_ENUM_CONSTANT(PRESET_CUSTOM);
	BIND_ENUM_CONSTANT(PRESET_MORNING_MIST);
	BIND_ENUM_CONSTANT(PRESET_DUSTY_ROOM);
	BIND_ENUM_CONSTANT(PRESET_FOREST_HAZE);
	BIND_ENUM_CONSTANT(PRESET_SWAMP);
}

void FogZone3D::_ensure_instance() {
	if (mesh_instance) {
		return;
	}
	mesh_instance = memnew(MeshInstance3D);
	mesh_instance->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	mesh_instance->set_gi_mode(GeometryInstance3D::GI_MODE_DISABLED);
	add_child(mesh_instance, false, INTERNAL_MODE_FRONT);
	material.instantiate();
}

// The strongest visible directional light in the world of this node: the sun the fog glows in.
DirectionalLight3D *FogZone3D::_find_sun() {
	Ref<World3D> world = get_world_3d();
	auto usable = [&](DirectionalLight3D *p_light) {
		return p_light && p_light->is_inside_tree() && p_light->is_visible_in_tree() && !p_light->is_negative() && p_light->get_world_3d() == world;
	};
	DirectionalLight3D *cached = ObjectDB::get_instance<DirectionalLight3D>(sun_id);
	if (usable(cached)) {
		return cached;
	}
	sun_id = ObjectID();

	// Looking through the whole tree costs, so a search that found nothing is not repeated every frame.
	const uint64_t frame = Engine::get_singleton()->get_frames_drawn();
	if (sun_scan_frame != 0 && frame - sun_scan_frame < 60) {
		return nullptr;
	}
	sun_scan_frame = frame;

	SceneTree *tree = get_tree();
	if (!tree || !tree->get_root()) {
		return nullptr;
	}
	DirectionalLight3D *best = nullptr;
	float best_energy = -1.0f;
	TypedArray<Node> found = tree->get_root()->find_children("*", "DirectionalLight3D", true, false);
	for (int i = 0; i < found.size(); i++) {
		DirectionalLight3D *light = Object::cast_to<DirectionalLight3D>(found[i]);
		if (usable(light) && light->get_param(Light3D::PARAM_ENERGY) > best_energy) {
			best = light;
			best_energy = light->get_param(Light3D::PARAM_ENERGY);
		}
	}
	if (best) {
		sun_id = best->get_instance_id();
	}
	return best;
}

FogZone3D::State FogZone3D::_compute_state() {
	State state;
	state.visible = is_visible_in_tree();
	state.shape = shape;
	state.size = size;
	state.sun_direction = Vector3(0, 1, 0);
	state.sun_color = Color(0, 0, 0);
	if (sun_glow > 0.0f && state.visible) {
		DirectionalLight3D *sun = _find_sun();
		if (sun) {
			// A light shines along its -Z axis; the sun is in the opposite direction.
			state.sun_direction = sun->get_global_transform().basis.get_column(2).normalized();
			const float energy = sun->get_param(Light3D::PARAM_ENERGY);
			const Color c = sun->get_color();
			state.sun_color = Color(c.r * energy * sun_glow, c.g * energy * sun_glow, c.b * energy * sun_glow);
		}
	}
	return state;
}

void FogZone3D::_push_parameters() {
	if (material.is_null()) {
		return;
	}
	material->set_shader_parameter("fog_color", Vector3(color.r, color.g, color.b));
	material->set_shader_parameter("density", density);
	material->set_shader_parameter("height_falloff", height_falloff);
	material->set_shader_parameter("edge_softness", edge_softness);
	material->set_shader_parameter("noise_amount", noise_amount);
	material->set_shader_parameter("noise_scale", noise_scale);
	material->set_shader_parameter("noise_speed", noise_speed);
	material->set_shader_parameter("wind", wind);
	material->set_shader_parameter("ambient", ambient);
	material->set_shader_parameter("anisotropy", anisotropy);
	material->set_shader_parameter("max_opacity", max_opacity);
	material->set_shader_parameter("steps", steps);
}

void FogZone3D::_update(bool p_force) {
	if (!is_inside_tree()) {
		return;
	}
	_ensure_instance();
	const State state = _compute_state();
	if (!p_force && !dirty && state == applied) {
		return;
	}
	const bool shape_changed = p_force || state.shape != applied.shape || material->get_shader().is_null();
	applied = state;
	dirty = false;

	if (shape_changed) {
		// One shader per shape: the code is built from the parts above.
		Ref<Shader> &use = state.shape == SHAPE_ELLIPSOID ? sphere_shader : box_shader;
		if (use.is_null()) {
			use.instantiate();
			use->set_code(String(FOG_COMMON) + String(state.shape == SHAPE_ELLIPSOID ? FOG_SPHERE : FOG_BOX) + String(FOG_FRAGMENT));
		}
		material->set_shader(use);
		if (state.shape == SHAPE_ELLIPSOID) {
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
		} else {
			if (box_mesh.is_null()) {
				Ref<BoxMesh> box;
				box.instantiate();
				box->set_size(Vector3(1, 1, 1));
				box_mesh = box;
			}
			mesh_instance->set_mesh(box_mesh);
		}
		mesh_instance->set_material_override(material);
		_push_parameters();
	}

	mesh_instance->set_visible(state.visible && density > 0.0f);
	// The unit shape is stretched to the real size.
	if (state.shape == SHAPE_ELLIPSOID) {
		mesh_instance->set_scale(state.size * 0.5f);
	} else {
		mesh_instance->set_scale(state.size);
	}
	material->set_shader_parameter("shape_size", state.size);
	material->set_shader_parameter("sun_direction", state.sun_direction);
	material->set_shader_parameter("sun_light", Vector3(state.sun_color.r, state.sun_color.g, state.sun_color.b));
}

void FogZone3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			_update(true);
			set_process(true);
		} break;
		case NOTIFICATION_VISIBILITY_CHANGED: {
			dirty = true;
		} break;
		case NOTIFICATION_PROCESS: {
			// Follows the sun: when the light turns or dims, the glow of the fog does too.
			_update(false);
		} break;
		case NOTIFICATION_EXIT_TREE: {
			set_process(false);
		} break;
	}
}

void FogZone3D::set_shape(Shape p_shape) {
	shape = p_shape;
	dirty = true;
}

FogZone3D::Shape FogZone3D::get_shape() const {
	return shape;
}

void FogZone3D::set_preset(Preset p_preset) {
	ERR_FAIL_INDEX(p_preset, PRESET_MAX);
	preset = p_preset;
	if (p_preset == PRESET_CUSTOM) {
		return;
	}
	const FogPresetValues &v = FOG_PRESETS[p_preset];
	color = v.color;
	density = v.density;
	height_falloff = v.height_falloff;
	edge_softness = v.edge_softness;
	noise_amount = v.noise_amount;
	noise_scale = v.noise_scale;
	noise_speed = v.noise_speed;
	ambient = v.ambient;
	sun_glow = v.sun_glow;
	anisotropy = v.anisotropy;
	dirty = true;
	_push_parameters();
	notify_property_list_changed();
}

FogZone3D::Preset FogZone3D::get_preset() const {
	return preset;
}

void FogZone3D::set_size(const Vector3 &p_size) {
	size = p_size.max(Vector3(0.1f, 0.1f, 0.1f));
	dirty = true;
}

Vector3 FogZone3D::get_size() const {
	return size;
}

#define FOG_ZONE_SETTER(m_name, m_type, m_expr) \
	void FogZone3D::set_##m_name(m_type p_value) { \
		m_name = m_expr; \
		dirty = true; \
		_push_parameters(); \
	} \
	m_type FogZone3D::get_##m_name() const { \
		return m_name; \
	}

FOG_ZONE_SETTER(density, float, MAX(p_value, 0.0f))
FOG_ZONE_SETTER(height_falloff, float, MAX(p_value, 0.0f))
FOG_ZONE_SETTER(edge_softness, float, CLAMP(p_value, 0.0f, 1.0f))
FOG_ZONE_SETTER(noise_amount, float, CLAMP(p_value, 0.0f, 1.0f))
FOG_ZONE_SETTER(noise_scale, float, MAX(p_value, 0.02f))
FOG_ZONE_SETTER(noise_speed, float, CLAMP(p_value, 0.0f, 2.0f))
FOG_ZONE_SETTER(ambient, float, MAX(p_value, 0.0f))
FOG_ZONE_SETTER(sun_glow, float, MAX(p_value, 0.0f))
FOG_ZONE_SETTER(anisotropy, float, CLAMP(p_value, -0.95f, 0.95f))
FOG_ZONE_SETTER(max_opacity, float, CLAMP(p_value, 0.0f, 1.0f))
FOG_ZONE_SETTER(steps, int, CLAMP(p_value, 4, 64))

void FogZone3D::set_color(const Color &p_color) {
	color = p_color;
	_push_parameters();
}

Color FogZone3D::get_color() const {
	return color;
}

void FogZone3D::set_wind(const Vector3 &p_wind) {
	wind = p_wind;
	_push_parameters();
}

Vector3 FogZone3D::get_wind() const {
	return wind;
}

FogZone3D::FogZone3D() {
}
