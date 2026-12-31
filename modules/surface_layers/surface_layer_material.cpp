/**************************************************************************/
/*  surface_layer_material.cpp                                            */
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

#include "surface_layer_material.h"

#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "servers/rendering/rendering_server.h"

Mutex SurfaceLayerMaterial::shader_mutex;
RID SurfaceLayerMaterial::shader_cache;

// The code is plain spatial shader code, so it can also be copied into a ShaderMaterial and changed there.
// The line "//NOA_ORIGIN//" is replaced by the declaration of noa_origin(): the position of the zero point of a
// FloatingOrigin (a global shader parameter) or zero.
static const char *surface_layer_shader_code = R"(
// Godot-Noa: shader of SurfaceLayerMaterial (a layer blended over a surface by direction, height and noise).
shader_type spatial;
//NOA_ORIGIN//
render_mode blend_mix, depth_draw_never, cull_back, diffuse_burley, specular_schlick_ggx;

uniform vec4 albedo : source_color = vec4(1.0);
uniform sampler2D albedo_texture : source_color, filter_linear_mipmap, repeat_enable, hint_default_white;
uniform sampler2D normal_texture : hint_normal, filter_linear_mipmap, repeat_enable;
uniform sampler2D orm_texture : filter_linear_mipmap, repeat_enable, hint_default_white;
uniform float normal_strength = 1.0;
uniform float roughness = 1.0;
uniform float metallic = 0.0;
uniform float ao_strength = 1.0;
uniform float uv_scale = 0.5;
uniform bool world_space = false;
uniform float triplanar_sharpness = 4.0;
uniform vec3 direction = vec3(0.0, 1.0, 0.0);
uniform float coverage = 0.5;
uniform float sharpness = 4.0;
uniform float noise_scale = 0.6;
uniform float noise_strength = 0.6;
uniform float height_blend = 0.3;
uniform int height_mode = 0;
uniform float height_base = 0.0;
uniform float height_range = 1.0;
uniform bool use_vertex_color = false;
uniform float opacity = 1.0;

varying vec3 v_pos;
varying vec3 v_normal;
varying vec3 v_world_normal;
varying vec3 v_world_pos;
varying float v_vertex_mask;
varying vec3 v_to_view0;
varying vec3 v_to_view1;
varying vec3 v_to_view2;

float hash13(vec3 p) {
	p = fract(p * 0.1031);
	p += dot(p, p.zyx + 31.32);
	return fract((p.x + p.y) * p.z);
}

float value_noise(vec3 p) {
	vec3 i = floor(p);
	vec3 f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	float a = hash13(i);
	float b = hash13(i + vec3(1.0, 0.0, 0.0));
	float c = hash13(i + vec3(0.0, 1.0, 0.0));
	float d = hash13(i + vec3(1.0, 1.0, 0.0));
	float e = hash13(i + vec3(0.0, 0.0, 1.0));
	float g = hash13(i + vec3(1.0, 0.0, 1.0));
	float h = hash13(i + vec3(0.0, 1.0, 1.0));
	float k = hash13(i + vec3(1.0, 1.0, 1.0));
	return mix(mix(mix(a, b, f.x), mix(c, d, f.x), f.y), mix(mix(e, g, f.x), mix(h, k, f.x), f.y), f.z);
}

float fbm(vec3 p) {
	float sum = 0.0;
	float amp = 0.5;
	for (int i = 0; i < 4; i++) {
		sum += amp * value_noise(p);
		p = p * 2.03 + vec3(11.7);
		amp *= 0.5;
	}
	return sum / 0.9375;
}

void vertex() {
	v_pos = world_space ? (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz + noa_origin() : VERTEX;
	v_normal = NORMAL;
	v_world_normal = normalize(MODEL_NORMAL_MATRIX * NORMAL);
	v_world_pos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz + noa_origin();
	v_vertex_mask = use_vertex_color ? COLOR.r : 1.0;
	v_to_view0 = MODELVIEW_NORMAL_MATRIX[0];
	v_to_view1 = MODELVIEW_NORMAL_MATRIX[1];
	v_to_view2 = MODELVIEW_NORMAL_MATRIX[2];
	// A tiny push along the normal keeps the layer in front of the surface it covers.
	VERTEX += NORMAL * 0.0015;
}

void fragment() {
	vec3 n = normalize(world_space ? v_world_normal : v_normal);
	vec3 w = pow(abs(n), vec3(triplanar_sharpness));
	w /= (w.x + w.y + w.z + 1e-5);
	vec3 p = v_pos * uv_scale;

	vec4 tex = texture(albedo_texture, p.zy) * w.x + texture(albedo_texture, p.xz) * w.y + texture(albedo_texture, p.xy) * w.z;
	vec4 orm = texture(orm_texture, p.zy) * w.x + texture(orm_texture, p.xz) * w.y + texture(orm_texture, p.xy) * w.z;

	// Where the layer lies: faces that look into the chosen direction, broken up by noise and the brightness of the layer texture.
	vec3 wn = normalize(v_world_normal);
	float align = dot(wn, normalize(direction));
	float threshold = 1.0 - coverage * 2.0;
	float noise = fbm(v_world_pos * noise_scale) - 0.5;
	vec3 tex_linear = tex.rgb;
	//SRGB_FIXUP//
	float height_tex = dot(tex_linear, vec3(0.299, 0.587, 0.114)) - 0.5;
	float mask = clamp((align + noise * noise_strength * 2.0 + height_tex * height_blend - threshold) * sharpness, 0.0, 1.0);

	if (height_mode == 1) {
		mask *= 1.0 - smoothstep(height_base, height_base + max(height_range, 0.001), v_world_pos.y);
	} else if (height_mode == 2) {
		mask *= smoothstep(height_base, height_base + max(height_range, 0.001), v_world_pos.y);
	}
	mask *= v_vertex_mask * opacity * albedo.a;

	// Triplanar normal map (whiteout blend).
	vec3 tx = texture(normal_texture, p.zy).xyz * 2.0 - 1.0;
	vec3 ty = texture(normal_texture, p.xz).xyz * 2.0 - 1.0;
	vec3 tz = texture(normal_texture, p.xy).xyz * 2.0 - 1.0;
	tx = vec3(tx.xy * normal_strength + n.zy, abs(tx.z) * n.x);
	ty = vec3(ty.xy * normal_strength + n.xz, abs(ty.z) * n.y);
	tz = vec3(tz.xy * normal_strength + n.xy, abs(tz.z) * n.z);
	vec3 blended = normalize(tx.zyx * w.x + ty.xzy * w.y + tz.xyz * w.z);
	if (world_space) {
		NORMAL = normalize((VIEW_MATRIX * vec4(blended, 0.0)).xyz);
	} else {
		NORMAL = normalize(mat3(v_to_view0, v_to_view1, v_to_view2) * blended);
	}

	ALBEDO = tex.rgb * albedo.rgb;
	ALPHA = mask;
	ROUGHNESS = clamp(orm.g * roughness, 0.0, 1.0);
	METALLIC = clamp(orm.b * metallic, 0.0, 1.0);
	AO = mix(1.0, orm.r, ao_strength);
	AO_LIGHT_AFFECT = 1.0;
}
)";

static String _surface_layer_code(const StringName &p_origin_parameter) {
	String declaration;
	if (p_origin_parameter == StringName()) {
		declaration = "vec3 noa_origin() { return vec3(0.0); }";
	} else {
		declaration = vformat("global uniform vec3 %s;\nvec3 noa_origin() { return %s; }", p_origin_parameter, p_origin_parameter);
	}
	// The shader goes to the renderer as it is (no preprocessor), so the Compatibility difference is decided here: its albedo texture holds
	// sRGB values, while the brightness that shapes the mask is meant in linear light.
	String srgb_fixup;
	if (OS::get_singleton()->get_current_rendering_method() == "gl_compatibility") {
		srgb_fixup = "tex_linear = pow(tex_linear, vec3(2.2));";
	}
	return String(surface_layer_shader_code).replace("//NOA_ORIGIN//", declaration).replace("//SRGB_FIXUP//", srgb_fixup);
}

HashMap<StringName, RID> SurfaceLayerMaterial::origin_shaders;

void SurfaceLayerMaterial::_update_shader() {
	MutexLock shader_lock(shader_mutex);
	if (shader_cache.is_valid()) {
		return;
	}
	shader_cache = RS::get_singleton()->shader_create();
	RS::get_singleton()->shader_set_code(shader_cache, _surface_layer_code(StringName()));
}

RID SurfaceLayerMaterial::_shader_for(const StringName &p_origin_parameter) {
	if (p_origin_parameter == StringName()) {
		_update_shader();
		return shader_cache;
	}
	MutexLock shader_lock(shader_mutex);
	const RID *found = origin_shaders.getptr(p_origin_parameter);
	if (found) {
		return *found;
	}
	RID shader = RS::get_singleton()->shader_create();
	RS::get_singleton()->shader_set_code(shader, _surface_layer_code(p_origin_parameter));
	origin_shaders[p_origin_parameter] = shader;
	return shader;
}

void SurfaceLayerMaterial::cleanup_shader() {
	for (const KeyValue<StringName, RID> &E : origin_shaders) {
		RS::get_singleton()->free_rid(E.value);
	}
	origin_shaders.clear();
	if (shader_cache.is_valid()) {
		RS::get_singleton()->free_rid(shader_cache);
		shader_cache = RID();
	}
}

void SurfaceLayerMaterial::_set_param(const StringName &p_name, const Variant &p_value) {
	RS::get_singleton()->material_set_param(_get_material(), p_name, p_value);
}

static Variant _texture_rid(const Ref<Texture2D> &p_texture) {
	return p_texture.is_valid() ? Variant(p_texture->get_rid()) : Variant();
}

void SurfaceLayerMaterial::_push_uniforms() {
	_set_param("albedo", albedo);
	_set_param("albedo_texture", _texture_rid(albedo_texture));
	_set_param("normal_texture", _texture_rid(normal_texture));
	_set_param("orm_texture", _texture_rid(orm_texture));
	_set_param("normal_strength", normal_strength);
	_set_param("roughness", roughness);
	_set_param("metallic", metallic);
	_set_param("ao_strength", ao_strength);
	_set_param("uv_scale", uv_scale);
	_set_param("world_space", world_space);
	_set_param("triplanar_sharpness", triplanar_sharpness);
	_set_param("direction", direction);
	_set_param("coverage", coverage);
	_set_param("sharpness", sharpness);
	_set_param("noise_scale", noise_scale);
	_set_param("noise_strength", noise_strength);
	_set_param("height_blend", height_blend);
	_set_param("height_mode", height_mode);
	_set_param("height_base", height_base);
	_set_param("height_range", height_range);
	_set_param("use_vertex_color", use_vertex_color);
	_set_param("opacity", opacity);
}

void SurfaceLayerMaterial::_texture_changed() {
	// The texture of a resource can get a new RID when it reloads.
	_set_param("albedo_texture", _texture_rid(albedo_texture));
	_set_param("normal_texture", _texture_rid(normal_texture));
	_set_param("orm_texture", _texture_rid(orm_texture));
}

void SurfaceLayerMaterial::_set_texture(Ref<Texture2D> &r_slot, const Ref<Texture2D> &p_texture) {
	if (r_slot == p_texture) {
		return;
	}
	if (r_slot.is_valid()) {
		r_slot->disconnect_changed(callable_mp(this, &SurfaceLayerMaterial::_texture_changed));
	}
	r_slot = p_texture;
	if (r_slot.is_valid()) {
		r_slot->connect_changed(callable_mp(this, &SurfaceLayerMaterial::_texture_changed));
	}
}

#define LAYER_SETTER(m_name, m_type, m_expr) \
	void SurfaceLayerMaterial::set_##m_name(m_type p_value) { \
		m_name = m_expr; \
		_set_param(#m_name, m_name); \
	}

LAYER_SETTER(normal_strength, float, MAX(p_value, 0.0f))
LAYER_SETTER(roughness, float, CLAMP(p_value, 0.0f, 1.0f))
LAYER_SETTER(metallic, float, CLAMP(p_value, 0.0f, 1.0f))
LAYER_SETTER(ao_strength, float, CLAMP(p_value, 0.0f, 1.0f))
LAYER_SETTER(uv_scale, float, MAX(p_value, 0.0001f))
LAYER_SETTER(world_space, bool, p_value)
LAYER_SETTER(triplanar_sharpness, float, MAX(p_value, 0.0f))
LAYER_SETTER(coverage, float, CLAMP(p_value, 0.0f, 1.0f))
LAYER_SETTER(sharpness, float, MAX(p_value, 0.01f))
LAYER_SETTER(noise_scale, float, MAX(p_value, 0.0001f))
LAYER_SETTER(noise_strength, float, MAX(p_value, 0.0f))
LAYER_SETTER(height_blend, float, MAX(p_value, 0.0f))
LAYER_SETTER(height_mode, int, CLAMP(p_value, 0, 2))
LAYER_SETTER(height_base, float, p_value)
LAYER_SETTER(height_range, float, MAX(p_value, 0.001f))
LAYER_SETTER(use_vertex_color, bool, p_value)
LAYER_SETTER(opacity, float, CLAMP(p_value, 0.0f, 1.0f))

void SurfaceLayerMaterial::set_albedo(const Color &p_value) {
	albedo = p_value;
	_set_param("albedo", albedo);
}

void SurfaceLayerMaterial::set_direction(const Vector3 &p_value) {
	direction = p_value.is_zero_approx() ? Vector3(0, 1, 0) : p_value.normalized();
	_set_param("direction", direction);
}

void SurfaceLayerMaterial::set_albedo_texture(const Ref<Texture2D> &p_value) {
	_set_texture(albedo_texture, p_value);
	_set_param("albedo_texture", _texture_rid(albedo_texture));
}

void SurfaceLayerMaterial::set_normal_texture(const Ref<Texture2D> &p_value) {
	_set_texture(normal_texture, p_value);
	_set_param("normal_texture", _texture_rid(normal_texture));
}

void SurfaceLayerMaterial::set_orm_texture(const Ref<Texture2D> &p_value) {
	_set_texture(orm_texture, p_value);
	_set_param("orm_texture", _texture_rid(orm_texture));
}

Shader::Mode SurfaceLayerMaterial::get_shader_mode() const {
	return Shader::MODE_SPATIAL;
}

RID SurfaceLayerMaterial::get_shader_rid() const {
	return _shader_for(world_origin_parameter);
}

void SurfaceLayerMaterial::set_world_origin_parameter(const StringName &p_name) {
	world_origin_parameter = p_name;
	if (shader_set) {
		RS::get_singleton()->material_set_shader(_get_material(), _shader_for(world_origin_parameter));
	}
	emit_changed();
}

RID SurfaceLayerMaterial::get_rid() const {
	if (!shader_set) {
		RS::get_singleton()->material_set_shader(_get_material(), _shader_for(world_origin_parameter));
		shader_set = true;
	}
	return _get_material();
}

void SurfaceLayerMaterial::_bind_methods() {
#define BIND_LAYER(m_name) \
	ClassDB::bind_method(D_METHOD("set_" #m_name, #m_name), &SurfaceLayerMaterial::set_##m_name); \
	ClassDB::bind_method(D_METHOD("get_" #m_name), &SurfaceLayerMaterial::get_##m_name);

	BIND_LAYER(albedo)
	BIND_LAYER(albedo_texture)
	BIND_LAYER(normal_texture)
	BIND_LAYER(normal_strength)
	BIND_LAYER(orm_texture)
	BIND_LAYER(roughness)
	BIND_LAYER(metallic)
	BIND_LAYER(ao_strength)
	BIND_LAYER(uv_scale)
	BIND_LAYER(world_space)
	ClassDB::bind_method(D_METHOD("set_world_origin_parameter", "name"), &SurfaceLayerMaterial::set_world_origin_parameter);
	ClassDB::bind_method(D_METHOD("get_world_origin_parameter"), &SurfaceLayerMaterial::get_world_origin_parameter);
	BIND_LAYER(triplanar_sharpness)
	BIND_LAYER(direction)
	BIND_LAYER(coverage)
	BIND_LAYER(sharpness)
	BIND_LAYER(noise_scale)
	BIND_LAYER(noise_strength)
	BIND_LAYER(height_blend)
	BIND_LAYER(height_mode)
	BIND_LAYER(height_base)
	BIND_LAYER(height_range)
	BIND_LAYER(use_vertex_color)
	BIND_LAYER(opacity)

	ADD_GROUP("Layer", "");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "albedo"), "set_albedo", "get_albedo");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "albedo_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_class_static()), "set_albedo_texture", "get_albedo_texture");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "normal_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_class_static()), "set_normal_texture", "get_normal_texture");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "normal_strength", PROPERTY_HINT_RANGE, "0,4,0.01,or_greater"), "set_normal_strength", "get_normal_strength");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "orm_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_class_static()), "set_orm_texture", "get_orm_texture");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "roughness", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_roughness", "get_roughness");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "metallic", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_metallic", "get_metallic");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "ao_strength", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_ao_strength", "get_ao_strength");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "opacity", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_opacity", "get_opacity");

	ADD_GROUP("Mapping", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "uv_scale", PROPERTY_HINT_RANGE, "0.001,16,0.001,or_greater"), "set_uv_scale", "get_uv_scale");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "world_space"), "set_world_space", "get_world_space");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "world_origin_parameter"), "set_world_origin_parameter", "get_world_origin_parameter");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "triplanar_sharpness", PROPERTY_HINT_RANGE, "0,16,0.1,or_greater"), "set_triplanar_sharpness", "get_triplanar_sharpness");

	ADD_GROUP("Where It Lies", "");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "direction"), "set_direction", "get_direction");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "coverage", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_coverage", "get_coverage");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "sharpness", PROPERTY_HINT_RANGE, "0.1,32,0.1,or_greater"), "set_sharpness", "get_sharpness");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "noise_scale", PROPERTY_HINT_RANGE, "0.01,8,0.01,or_greater"), "set_noise_scale", "get_noise_scale");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "noise_strength", PROPERTY_HINT_RANGE, "0,2,0.01,or_greater"), "set_noise_strength", "get_noise_strength");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "height_blend", PROPERTY_HINT_RANGE, "0,2,0.01,or_greater"), "set_height_blend", "get_height_blend");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "height_mode", PROPERTY_HINT_ENUM, "Off,Below,Above"), "set_height_mode", "get_height_mode");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "height_base", PROPERTY_HINT_NONE, "suffix:m"), "set_height_base", "get_height_base");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "height_range", PROPERTY_HINT_RANGE, "0.001,100,0.01,or_greater,suffix:m"), "set_height_range", "get_height_range");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_vertex_color"), "set_use_vertex_color", "get_use_vertex_color");

	BIND_ENUM_CONSTANT(HEIGHT_OFF);
	BIND_ENUM_CONSTANT(HEIGHT_BELOW);
	BIND_ENUM_CONSTANT(HEIGHT_ABOVE);
}

SurfaceLayerMaterial::SurfaceLayerMaterial() {
	_set_material(RS::get_singleton()->material_create());
	_push_uniforms();
}

SurfaceLayerMaterial::~SurfaceLayerMaterial() {
}
