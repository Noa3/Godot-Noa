/**************************************************************************/
/*  material_types.cpp                                                    */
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

#include "material_types.h"

#include "core/object/class_db.h"

HashMap<StringName, Ref<Shader>> ShaderPresetMaterial::shaders;

void ShaderPresetMaterial::_bind_methods() {
}

void ShaderPresetMaterial::_validate_property(PropertyInfo &p_property) const {
	// The shader belongs to the class. It is neither shown nor saved, so a later version of the shader reaches
	// every scene and no scene carries a copy of the code.
	if (p_property.name == "shader") {
		p_property.usage = PROPERTY_USAGE_NONE;
	}
}

bool ShaderPresetMaterial::_is_uniform(const StringName &p_name) const {
	Ref<Shader> sh = get_shader();
	if (sh.is_null()) {
		return false;
	}
	if (uniform_names_shader != sh) {
		uniform_names.clear();
		List<PropertyInfo> list;
		sh->get_shader_uniform_list(&list);
		for (const PropertyInfo &pi : list) {
			uniform_names.insert(pi.name);
		}
		uniform_names_shader = sh;
	}
	return uniform_names.has(p_name);
}

// The settings of these materials are shader parameters, and set("hair_color", color) is the natural way to write one in a script.
// Without this it was silently ignored (Object::set only knows "shader_parameter/hair_color"), and the material kept its default.
bool ShaderPresetMaterial::_set(const StringName &p_name, const Variant &p_value) {
	if (_is_uniform(p_name)) {
		set_shader_parameter(p_name, p_value);
		return true;
	}
	return false;
}

bool ShaderPresetMaterial::_get(const StringName &p_name, Variant &r_ret) const {
	if (_is_uniform(p_name)) {
		r_ret = get_shader_parameter(p_name);
		return true;
	}
	return false;
}

void ShaderPresetMaterial::_use_shader(const StringName &p_id, const char *p_code) {
	Ref<Shader> shader;
	HashMap<StringName, Ref<Shader>>::Iterator it = shaders.find(p_id);
	if (it) {
		shader = it->value;
	} else {
		shader.instantiate();
		shader->set_code(String::utf8(p_code));
		shaders[p_id] = shader;
	}
	set_shader(shader);
}

void ShaderPresetMaterial::cleanup_shaders() {
	shaders.clear();
}

static const char *sheen_shader_code = R"GDSHADER(
// Godot-Noa: shader of SheenMaterial (cloth, velvet, satin).
shader_type spatial;
render_mode diffuse_lambert, specular_schlick_ggx;

group_uniforms surface;
uniform vec4 albedo : source_color = vec4(0.45, 0.06, 0.1, 1.0);
uniform sampler2D albedo_texture : source_color, filter_linear_mipmap, repeat_enable, hint_default_white;
uniform sampler2D normal_texture : hint_normal, filter_linear_mipmap, repeat_enable;
uniform float normal_strength : hint_range(0.0, 4.0, 0.01) = 1.0;
uniform float roughness : hint_range(0.0, 1.0, 0.01) = 0.85;
uniform vec2 uv_scale = vec2(1.0, 1.0);

group_uniforms sheen;
uniform vec4 sheen_color : source_color = vec4(0.95, 0.5, 0.55, 1.0);
uniform float sheen_strength : hint_range(0.0, 4.0, 0.01) = 1.0;
uniform float sheen_roughness : hint_range(0.05, 1.0, 0.01) = 0.35;

void fragment() {
	vec2 uv = UV * uv_scale;
	ALBEDO = albedo.rgb * texture(albedo_texture, uv).rgb;
	ROUGHNESS = roughness;
	SPECULAR = 0.25;
	NORMAL_MAP = texture(normal_texture, uv).rgb;
	NORMAL_MAP_DEPTH = normal_strength;
}

void light() {
	// Area lights only reach this function because of the LIGHT_AREA_* built-ins: their Lambert form factor replaces n_dot_l / PI, and the
	// light's radiance times its solid angle is the intensity of the sheen term.
	vec3 l = normalize(LIGHT);
	float n_dot_l = clamp(dot(NORMAL, l), 0.0, 1.0);
	// Diffuse: plain Lambert (cloth has no hard specular highlight).
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	// Compatibility keeps colour uniforms in sRGB and converts only ALBEDO and EMISSION itself, so the sheen colour needs it done here.
	vec3 sheen_srgb = sheen_color.rgb;
	vec3 sheen_rgb = mix(pow((sheen_srgb + 0.055) / 1.055, vec3(2.4)), sheen_srgb / 12.92, step(sheen_srgb, vec3(0.04045)));
#else
	vec3 sheen_rgb = sheen_color.rgb;
#endif
	DIFFUSE_LIGHT += (LIGHT_IS_AREA ? LIGHT_AREA_DIFFUSE_MULTIPLIER : vec3(n_dot_l / PI)) * ATTENUATION * LIGHT_COLOR;

	// Sheen: Charlie distribution with the Neubelt visibility term (the cloth model of the Filament renderer).
	float n_dot_v = clamp(dot(NORMAL, VIEW), 0.001, 1.0);
	vec3 h = normalize(l + VIEW);
	float n_dot_h = clamp(dot(NORMAL, h), 0.0, 1.0);
	float alpha = sheen_roughness * sheen_roughness;
	float inv_alpha = 1.0 / alpha;
	float sin2h = max(1.0 - n_dot_h * n_dot_h, 0.0078125);
	float d = (2.0 + inv_alpha) * pow(sin2h, inv_alpha * 0.5) / (2.0 * PI);
	float v = 1.0 / (4.0 * (n_dot_l + n_dot_v - n_dot_l * n_dot_v));
	SPECULAR_LIGHT += sheen_rgb * sheen_strength * d * v * n_dot_l * ATTENUATION * LIGHT_COLOR * (LIGHT_IS_AREA ? LIGHT_AREA_SOLID_ANGLE : 1.0);
}
)GDSHADER";

SheenMaterial::SheenMaterial() {
	_use_shader(SNAME("SheenMaterial"), sheen_shader_code);
}

static const char *iridescent_shader_code = R"GDSHADER(
// Godot-Noa: shader of IridescentMaterial (thin-film interference, an approximation). Thickness in nm.
shader_type spatial;
render_mode diffuse_burley, specular_schlick_ggx;

group_uniforms surface;
uniform vec4 albedo : source_color = vec4(0.04, 0.04, 0.06, 1.0);
uniform sampler2D albedo_texture : source_color, filter_linear_mipmap, repeat_enable, hint_default_white;
uniform sampler2D normal_texture : hint_normal, filter_linear_mipmap, repeat_enable;
uniform float normal_strength : hint_range(0.0, 4.0, 0.01) = 1.0;
uniform float roughness : hint_range(0.0, 1.0, 0.01) = 0.15;
uniform float metallic : hint_range(0.0, 1.0, 0.01) = 0.0;
uniform vec2 uv_scale = vec2(1.0, 1.0);

group_uniforms film;
uniform float iridescence : hint_range(0.0, 1.0, 0.01) = 1.0;
uniform float film_thickness : hint_range(50.0, 1500.0, 1.0) = 420.0;
uniform float film_ior : hint_range(1.0, 2.6, 0.01) = 1.45;
uniform sampler2D thickness_texture : filter_linear_mipmap, repeat_enable, hint_default_white;
uniform float thickness_variation : hint_range(0.0, 1.0, 0.01) = 0.0;
uniform float film_metallic : hint_range(0.0, 1.0, 0.01) = 0.8;

void fragment() {
	vec2 uv = UV * uv_scale;
	vec3 base = albedo.rgb * texture(albedo_texture, uv).rgb;
	NORMAL_MAP = texture(normal_texture, uv).rgb;
	NORMAL_MAP_DEPTH = normal_strength;

	// Path difference inside the film for the red, green and blue wavelengths (nm).
	float cos_i = clamp(dot(normalize(NORMAL), normalize(VIEW)), 0.0, 1.0);
	float sin2_t = (1.0 - cos_i * cos_i) / (film_ior * film_ior);
	float cos_t = sqrt(max(1.0 - sin2_t, 0.0));
	float thickness = film_thickness * mix(1.0, texture(thickness_texture, uv).r * 2.0, thickness_variation);
	vec3 wavelength = vec3(650.0, 532.0, 450.0);
	vec3 phase = 4.0 * PI * film_ior * thickness * cos_t / wavelength;
	// One phase jump of half a wave at the top of the film: no thickness, no reflection.
	vec3 film = 0.5 - 0.5 * cos(phase);
	// The thin-film reflection tints the specular colour, so the film acts like a colored metal.
	vec3 tint = clamp(film * 1.7, 0.0, 1.0);
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	// The film colour is worked out in linear light; Compatibility reads ALBEDO as sRGB, like the base colour next to it.
	tint = pow(tint, vec3(1.0 / 2.2));
#endif

	ALBEDO = mix(base, tint, iridescence);
	METALLIC = mix(metallic, film_metallic, iridescence);
	ROUGHNESS = roughness;
	SPECULAR = 0.5;
}
)GDSHADER";

IridescentMaterial::IridescentMaterial() {
	_use_shader(SNAME("IridescentMaterial"), iridescent_shader_code);
}

static const char *skin_shader_code = R"GDSHADER(
// Godot-Noa: shader of SkinMaterial (human skin).
// Everything added after the first version is off by default (strength 0 or no texture), so existing materials look the same.
shader_type spatial;
render_mode diffuse_burley, specular_schlick_ggx, sss_mode_skin;

group_uniforms surface;
uniform vec4 albedo : source_color = vec4(0.86, 0.62, 0.52, 1.0);
uniform sampler2D albedo_texture : source_color, filter_linear_mipmap, repeat_enable, hint_default_white;
uniform sampler2D normal_texture : hint_normal, filter_linear_mipmap, repeat_enable;
uniform float normal_strength : hint_range(0.0, 4.0, 0.01) = 1.0;
uniform float roughness : hint_range(0.0, 1.0, 0.01) = 0.5;
uniform float specular : hint_range(0.0, 1.0, 0.01) = 0.4;
uniform sampler2D ao_texture : filter_linear_mipmap, repeat_enable, hint_default_white;
uniform vec4 ao_tint : source_color = vec4(0.6, 0.2, 0.15, 1.0);
uniform vec2 uv_scale = vec2(1.0, 1.0);

group_uniforms pores;
// Relief at three scales: the normal map above (wrinkles), these pore tiles, and a rotated finer copy (micro detail).
uniform sampler2D detail_normal_texture : hint_normal, filter_linear_mipmap, repeat_enable;
uniform float detail_scale : hint_range(1.0, 64.0, 0.1) = 16.0;
uniform float detail_strength : hint_range(0.0, 2.0, 0.01) = 0.0;
// Optional region tiles: round sparse pores on cheeks (the tile above), open pores on the nose, fine crossing lines on the
// forehead. The region texture holds the weights (R nose, G forehead, B rest) in the UV layout of the head.
uniform sampler2D detail_normal_nose : hint_normal, filter_linear_mipmap, repeat_enable;
uniform sampler2D detail_normal_forehead : hint_normal, filter_linear_mipmap, repeat_enable;
uniform sampler2D detail_region : filter_linear_mipmap, repeat_enable;
uniform bool use_detail_regions = false;
uniform float micro_strength : hint_range(0.0, 1.0, 0.01) = 0.0;

group_uniforms specular_lobes;
// Second specular lobe: the oily film on the skin. A narrow lobe on top of the broad one, strongest where the roughness texture
// says the skin is smooth (nose, forehead) and broken up by the pores.
uniform sampler2D roughness_texture : filter_linear_mipmap, repeat_enable, hint_default_white;
uniform float roughness_texture_weight : hint_range(0.0, 1.0, 0.01) = 0.0;
uniform float oil_strength : hint_range(0.0, 1.0, 0.01) = 0.0;
uniform float oil_roughness : hint_range(0.02, 0.6, 0.01) = 0.22;
uniform float oil_pore_breakup : hint_range(0.0, 1.0, 0.01) = 0.7;

group_uniforms veins;
// Veins and capillaries under the skin. R of the texture = veins, G = fine red capillaries. Veins absorb light, so they show
// as a soft bluish-green shade (the subsurface blur softens it further), lift the surface a little and make it smoother.
uniform sampler2D vein_texture : filter_linear_mipmap, repeat_enable, hint_default_black;
uniform float vein_strength : hint_range(0.0, 1.0, 0.01) = 0.0;
uniform vec4 vein_color : source_color = vec4(0.62, 0.74, 0.80, 1.0);
uniform float vein_relief : hint_range(0.0, 2.0, 0.01) = 0.5;
uniform float vein_smoothing : hint_range(0.0, 1.0, 0.01) = 0.3;
uniform float capillary_strength : hint_range(0.0, 1.0, 0.01) = 0.0;

group_uniforms subsurface;
uniform float sss_strength : hint_range(0.0, 1.0, 0.01) = 0.6;
// Per region scattering: ears, nostrils and lips white (wide, red), cheeks and forehead gray. Also scales the thickness light
// travels through for transmittance.
uniform sampler2D sss_mask : filter_linear_mipmap, repeat_enable, hint_default_white;
uniform vec4 transmittance_color : source_color = vec4(0.85, 0.2, 0.12, 1.0);
// Distance in cm at which light shining through falls to 37 percent (ears are about 0.5 cm thick). Needs a light with shadows.
uniform float light_distance_cm : hint_range(0.05, 20.0, 0.05) = 0.6;
uniform float transmittance_boost : hint_range(0.0, 1.0, 0.01) = 0.2;

group_uniforms fuzz;
uniform float fuzz : hint_range(0.0, 1.0, 0.01) = 0.25;

// The pore tiles repeat over the mesh UV (not scaled by uv_scale, as before); the region weights use the same UV.
#ifdef SKIN_SWEAT
group_uniforms sweat;
// Sweat layer (SkinMaterial.sweat_enabled, filled by the SkinSweat node): one RGBA8 map in UV2, which must not overlap on the head.
// R, G = normal x, y of the water surface (0.5 = flat); B = time of the last wetting in units of sweat_time_window; A = wetness.
uniform sampler2D sweat_map : filter_linear, repeat_disable, hint_default_black;
uniform float sweat_time = 0.0;
uniform float sweat_time_window = 600.0;
uniform float sweat_dry_time = 25.0;
uniform float sweat_relief : hint_range(0.0, 2.0, 0.01) = 1.0;
uniform float sweat_edge_darkening : hint_range(0.0, 0.5, 0.01) = 0.06;
uniform float sweat_roughness : hint_range(0.0, 0.3, 0.005) = 0.04;
uniform float sweat_trail_gloss : hint_range(0.0, 1.0, 0.01) = 0.35;
uniform float sweat_sheen : hint_range(0.0, 1.0, 0.01) = 0.9;
#endif

vec3 skin_detail(vec2 uv) {
	vec2 duv = uv * detail_scale;
	vec3 d = texture(detail_normal_texture, duv).rgb * 2.0 - 1.0;
	if (use_detail_regions) {
		vec3 w = texture(detail_region, uv).rgb;
		vec3 dn = texture(detail_normal_nose, duv).rgb * 2.0 - 1.0;
		vec3 df = texture(detail_normal_forehead, duv).rgb * 2.0 - 1.0;
		d = d * w.b + dn * w.r + df * w.g;
	}
	return d;
}

void fragment() {
	vec2 uv = UV * uv_scale;
	vec4 albedo_sample = texture(albedo_texture, uv);
	vec3 base = albedo.rgb * albedo_sample.rgb;
	float ao = texture(ao_texture, uv).r;

	vec3 vein = vec3(0.0);
	if (vein_strength > 0.0 || capillary_strength > 0.0) {
		vein = texture(vein_texture, uv).rgb;
		// Absorption below the skin: less red comes back, so the shade is cool and soft instead of a painted line.
		base *= mix(vec3(1.0), vein_color.rgb, clamp(vein.r * vein_strength, 0.0, 1.0));
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
		// Compatibility multiplies colors in sRGB space (textures and ALBEDO are sRGB there), so a linear factor must be encoded first.
		base *= mix(vec3(1.0), vec3(1.0, 0.805, 0.805), clamp(vein.g * capillary_strength, 0.0, 1.0));
#else
		base *= mix(vec3(1.0), vec3(1.0, 0.62, 0.62), clamp(vein.g * capillary_strength, 0.0, 1.0));
#endif
	}
	// Cavities are not just darker, they are redder: blood shows through the thin skin there.
	ALBEDO = base * mix(ao_tint.rgb, vec3(1.0), ao);

	float rough = roughness;
	float rough_sample = 0.5;
	if (roughness_texture_weight > 0.0 || oil_strength > 0.0) {
		rough_sample = texture(roughness_texture, uv).r;
		rough = mix(roughness, rough_sample, roughness_texture_weight);
	}
	SPECULAR = specular;

	vec3 n = texture(normal_texture, uv).rgb * 2.0 - 1.0;
	float pore_depth = 0.0;
	if (detail_strength > 0.0) {
		// Pores and fine wrinkles: a second normal map at a small scale, added to the first.
		vec3 d = skin_detail(UV);
		n = normalize(vec3(n.xy + d.xy * detail_strength, n.z));
		pore_depth = clamp(length(d.xy) * 3.0, 0.0, 1.0);
		if (micro_strength > 0.0) {
			// Third scale: the same tile rotated and 3.7 times finer, so the pattern never repeats visibly.
			vec2 m_uv = mat2(vec2(0.857, 0.515), vec2(-0.515, 0.857)) * (UV * detail_scale * 3.7);
			vec3 m = texture(detail_normal_texture, m_uv).rgb * 2.0 - 1.0;
			n = normalize(vec3(n.xy + m.xy * micro_strength * detail_strength, n.z));
		}
	}
	if (vein_strength > 0.0 && vein_relief > 0.0) {
		// Raised veins: normal from the slope of the mask, and a smoother surface on top of them.
		vec2 e = 3.0 / vec2(textureSize(vein_texture, 0));
		float gx = texture(vein_texture, uv + vec2(e.x, 0.0)).r - texture(vein_texture, uv - vec2(e.x, 0.0)).r;
		float gy = texture(vein_texture, uv + vec2(0.0, e.y)).r - texture(vein_texture, uv - vec2(0.0, e.y)).r;
		n = normalize(vec3(n.xy - vec2(gx, gy) * vein_relief * vein_strength * 0.8, n.z));
		rough *= 1.0 - vein_smoothing * clamp(vein.r * vein_strength, 0.0, 1.0);
	}
	ROUGHNESS = rough;
	NORMAL_MAP = n * 0.5 + 0.5;
	NORMAL_MAP_DEPTH = normal_strength;

	if (oil_strength > 0.0) {
		float oily = clamp((0.55 - rough_sample) / 0.3, 0.0, 1.0);
		CLEARCOAT = oil_strength * oily * (1.0 - oil_pore_breakup * pore_depth);
		CLEARCOAT_ROUGHNESS = oil_roughness;
	}

#ifdef SKIN_SWEAT
	{
		vec4 sw = texture(sweat_map, UV2);
		float wet = sw.a * exp(-max(sweat_time - sw.b * sweat_time_window, 0.0) / sweat_dry_time);
		if (wet > 0.01) {
			vec2 nxy = (sw.rg * 2.0 - 1.0) * sweat_relief;
			float nz = sqrt(max(1.0 - dot(nxy, nxy), 0.05));
			// Tangent frame of UV2 from the derivatives (the map is in UV2, the mesh tangents belong to UV).
			vec3 dp1 = dFdx(VERTEX);
			vec3 dp2 = dFdy(VERTEX);
			vec2 duv1 = dFdx(UV2);
			vec2 duv2 = dFdy(UV2);
			vec3 dp2perp = cross(dp2, NORMAL);
			vec3 dp1perp = cross(NORMAL, dp1);
			vec3 tu = dp2perp * duv1.x + dp1perp * duv2.x;
			vec3 tv = dp2perp * duv1.y + dp1perp * duv2.y;
			float invmax = inversesqrt(max(max(dot(tu, tu), dot(tv, tv)), 1e-20));
			vec3 nv = normalize(tu * invmax * nxy.x - tv * invmax * nxy.y + NORMAL * nz);   // the map's G channel points to -v
			float body = smoothstep(0.75, 0.98, wet);
			float gloss = smoothstep(0.03, 0.3, wet);
			// How many map texels one pixel covers: beads smaller than a pixel must not darken the skin around them.
			float texels = length(vec2(duv1.x, duv2.x)) * float(textureSize(sweat_map, 0).x);
			float res_fade = 1.0 / max(texels, 1.0);
			float edge = smoothstep(0.12, 0.5, length(nxy));
			NORMAL = normalize(mix(NORMAL, nv, 0.6 * body));
			ALBEDO *= 1.0 - sweat_edge_darkening * edge * body * res_fade;
			ROUGHNESS = mix(mix(ROUGHNESS, max(ROUGHNESS * 0.5, sweat_roughness), gloss * sweat_trail_gloss), sweat_roughness, body);
			float coat = sweat_sheen * smoothstep(0.5, 0.95, wet);
			if (coat > 0.0) {
				CLEARCOAT = coat;
				CLEARCOAT_ROUGHNESS = 0.03;
			}
		}
	}
#endif

	float region_sss = texture(sss_mask, uv).r;
	SSS_STRENGTH = sss_strength * region_sss;
#if CURRENT_RENDERER == RENDERER_FORWARD_PLUS
	// Light that shines through thin parts. Only Forward+ has it (the Mobile shader does not compile with it).
	SSS_TRANSMITTANCE_COLOR = transmittance_color;
	SSS_TRANSMITTANCE_DEPTH = light_distance_cm * 0.0825 * (0.5 + 0.5 * region_sss); // The engine's depth is 8.25 times the distance in meters.
	SSS_TRANSMITTANCE_BOOST = transmittance_boost;
#endif

	// Peach fuzz: the fine hair on skin catches light at grazing angles.
	RIM = fuzz;
	RIM_TINT = 0.4;
	AO = ao;
	AO_LIGHT_AFFECT = 0.5;
}
)GDSHADER";

// The sweat layer is a second shader of the same class, so skin without sweat does not pay for it (no extra texture read, no UV2 needed).
static CharString skin_sweat_code;

void SkinMaterial::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_sweat_enabled", "enabled"), &SkinMaterial::set_sweat_enabled);
	ClassDB::bind_method(D_METHOD("is_sweat_enabled"), &SkinMaterial::is_sweat_enabled);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "sweat_enabled"), "set_sweat_enabled", "is_sweat_enabled");
}

void SkinMaterial::set_sweat_enabled(bool p_enabled) {
	if (sweat_enabled == p_enabled) {
		return;
	}
	sweat_enabled = p_enabled;
	if (sweat_enabled) {
		if (skin_sweat_code.length() == 0) {
			skin_sweat_code = (String("#define SKIN_SWEAT\n") + String::utf8(skin_shader_code)).utf8();
		}
		_use_shader(SNAME("SkinMaterialSweat"), skin_sweat_code.get_data());
	} else {
		_use_shader(SNAME("SkinMaterial"), skin_shader_code);
	}
	notify_property_list_changed();
}

bool SkinMaterial::is_sweat_enabled() const {
	return sweat_enabled;
}

SkinMaterial::SkinMaterial() {
	_use_shader(SNAME("SkinMaterial"), skin_shader_code);
}

static const char *translucent_shader_code = R"GDSHADER(
// Godot-Noa: shader of TranslucentMaterial (wax, leaves, marble, snow and other light-through materials).
shader_type spatial;
// Double sided: leaves and thin shells are single surfaces, and the shadow map needs the back face of them to measure thickness.
render_mode diffuse_burley, specular_schlick_ggx, cull_disabled;

group_uniforms surface;
uniform vec4 albedo : source_color = vec4(0.93, 0.84, 0.66, 1.0);
uniform sampler2D albedo_texture : source_color, filter_linear_mipmap, repeat_enable, hint_default_white;
uniform sampler2D normal_texture : hint_normal, filter_linear_mipmap, repeat_enable;
uniform float normal_strength : hint_range(0.0, 4.0, 0.01) = 1.0;
uniform float roughness : hint_range(0.0, 1.0, 0.01) = 0.45;
uniform float specular : hint_range(0.0, 1.0, 0.01) = 0.5;
uniform vec2 uv_scale = vec2(1.0, 1.0);

group_uniforms subsurface;
// Strength of the screen-space scattering. It also scales the light shining through (the engine multiplies both).
uniform float sss_strength : hint_range(0.0, 1.0, 0.01) = 0.7;
uniform sampler2D sss_mask : filter_linear_mipmap, repeat_enable, hint_default_white;
uniform vec4 transmittance_color : source_color = vec4(1.0, 0.62, 0.3, 1.0);
// Distance in cm at which light shining through falls to 37 percent. Needs a light with shadows.
uniform float light_distance_cm : hint_range(0.05, 50.0, 0.05) = 1.5;
uniform float transmittance_boost : hint_range(0.0, 1.0, 0.01) = 0.3;

group_uniforms backlight;
// Light that arrives from behind the surface, for parts of a fixed thickness such as leaves. It does not need the shadow map to
// measure a thickness, so it looks the same at any distance, and it works in Mobile and Compatibility too. Other objects still
// shade it. 0 = off.
uniform vec4 backlight_color : source_color = vec4(0.55, 0.9, 0.3, 1.0);
uniform float backlight_strength : hint_range(0.0, 1.0, 0.01) = 0.0;

void fragment() {
	vec2 uv = UV * uv_scale;
	ALBEDO = albedo.rgb * texture(albedo_texture, uv).rgb;
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	// Compatibility keeps colour uniforms in sRGB and converts only ALBEDO and EMISSION itself, so BACKLIGHT needs it done here.
	vec3 backlight_srgb = backlight_color.rgb;
	vec3 backlight_linear = mix(pow((backlight_srgb + 0.055) / 1.055, vec3(2.4)), backlight_srgb / 12.92, step(backlight_srgb, vec3(0.04045)));
	BACKLIGHT = backlight_linear * backlight_strength;
#else
	BACKLIGHT = backlight_color.rgb * backlight_strength;
#endif
	ROUGHNESS = roughness;
	SPECULAR = specular;
	NORMAL_MAP = texture(normal_texture, uv).rgb;
	NORMAL_MAP_DEPTH = normal_strength;
	SSS_STRENGTH = sss_strength * texture(sss_mask, uv).r;
#if CURRENT_RENDERER == RENDERER_FORWARD_PLUS
	SSS_TRANSMITTANCE_COLOR = transmittance_color;
	SSS_TRANSMITTANCE_DEPTH = light_distance_cm * 0.0825; // The engine's depth is 8.25 times the distance in meters.
	SSS_TRANSMITTANCE_BOOST = transmittance_boost;
#endif
}
)GDSHADER";

TranslucentMaterial::TranslucentMaterial() {
	_use_shader(SNAME("TranslucentMaterial"), translucent_shader_code);
	set_preset(PRESET_WAX);
	preset = PRESET_CUSTOM; // The values are wax, but the inspector should not claim a preset the user may have changed.
}

void TranslucentMaterial::set_preset(Preset p_preset) {
	ERR_FAIL_INDEX(int(p_preset), int(PRESET_MAX));
	preset = p_preset;
	// Light distance in cm is the e-fold distance of the transmitted light. Skin and marble follow the diffusion lengths of
	// Jensen et al. 2001 (about 0.4 cm and 0.85 cm for red), wax, leaf and snow are artistic estimates.
	struct PresetValues {
		Color albedo;
		float roughness;
		float sss_strength;
		Color transmittance_color;
		float light_distance_cm;
		float boost;
		float backlight;
	};
	static const PresetValues values[PRESET_MAX] = {
		{ Color(), 0, 0, Color(), 0, 0, 0 }, // custom: nothing is changed
		{ Color(0.93, 0.84, 0.66), 0.45f, 0.7f, Color(1.0, 0.62, 0.3), 1.5f, 0.3f, 0.0f }, // wax
		// Leaf: a fixed thickness, so no scattering or shadow-map thickness (those need a sharp map and fade out with distance);
		// the light from behind is the backlight, which is the same at any distance and also works in Mobile and Compatibility.
		{ Color(0.22, 0.5, 0.1), 0.55f, 0.0f, Color(0.6, 1.0, 0.25), 1.0f, 0.3f, 0.6f }, // leaf
		{ Color(0.92, 0.9, 0.86), 0.15f, 0.6f, Color(0.95, 0.92, 0.85), 0.85f, 0.2f, 0.0f }, // marble
		{ Color(0.95, 0.97, 1.0), 0.6f, 0.7f, Color(0.65, 0.85, 1.0), 4.0f, 0.3f, 0.0f }, // snow
	};
	if (p_preset != PRESET_CUSTOM) {
		const PresetValues &v = values[p_preset];
		set_shader_parameter("albedo", v.albedo);
		set_shader_parameter("roughness", v.roughness);
		set_shader_parameter("sss_strength", v.sss_strength);
		set_shader_parameter("transmittance_color", v.transmittance_color);
		set_shader_parameter("light_distance_cm", v.light_distance_cm);
		set_shader_parameter("transmittance_boost", v.boost);
		set_shader_parameter("backlight_strength", v.backlight);
	}
	notify_property_list_changed();
}

TranslucentMaterial::Preset TranslucentMaterial::get_preset() const {
	return preset;
}

void TranslucentMaterial::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_preset", "preset"), &TranslucentMaterial::set_preset);
	ClassDB::bind_method(D_METHOD("get_preset"), &TranslucentMaterial::get_preset);
	// Not stored: a preset only fills in the values below it, which are stored themselves.
	ADD_PROPERTY(PropertyInfo(Variant::INT, "preset", PROPERTY_HINT_ENUM, "Custom,Wax,Leaf,Marble,Snow", PROPERTY_USAGE_EDITOR), "set_preset", "get_preset");

	BIND_ENUM_CONSTANT(PRESET_CUSTOM);
	BIND_ENUM_CONSTANT(PRESET_WAX);
	BIND_ENUM_CONSTANT(PRESET_LEAF);
	BIND_ENUM_CONSTANT(PRESET_MARBLE);
	BIND_ENUM_CONSTANT(PRESET_SNOW);
}

static const char *hair_shader_code = R"GDSHADER(
// Godot-Noa: shader of HairMaterial (hair and fur cards).
shader_type spatial;
render_mode cull_disabled, diffuse_lambert, specular_schlick_ggx;

group_uniforms colour;
uniform vec4 root_color : source_color = vec4(0.09, 0.055, 0.035, 1.0);
uniform vec4 tip_color : source_color = vec4(0.32, 0.2, 0.1, 1.0);
uniform bool tip_at_v_one = true;
uniform float gradient_start : hint_range(0.0, 1.0, 0.01) = 0.1;
uniform float gradient_end : hint_range(0.0, 1.0, 0.01) = 0.9;
uniform float color_variation : hint_range(0.0, 1.0, 0.01) = 0.15;

group_uniforms strands;
uniform sampler2D strand_texture : source_color, filter_linear_mipmap, repeat_enable, hint_default_white;
uniform sampler2D flow_texture : hint_anisotropy, filter_linear_mipmap, repeat_enable;
uniform float alpha_cutoff : hint_range(0.0, 1.0, 0.01) = 0.5;
uniform vec2 uv_scale = vec2(1.0, 1.0);

group_uniforms light;
uniform float roughness : hint_range(0.0, 1.0, 0.01) = 0.4;
uniform float anisotropy : hint_range(0.0, 1.0, 0.01) = 0.85;
uniform float specular : hint_range(0.0, 1.0, 0.01) = 0.6;
uniform float translucency : hint_range(0.0, 1.0, 0.01) = 0.25;
uniform float sheen : hint_range(0.0, 1.0, 0.01) = 0.2;

void fragment() {
	vec2 uv = UV * uv_scale;
	vec4 strand = texture(strand_texture, uv);
	ALPHA = strand.a;
	ALPHA_SCISSOR_THRESHOLD = alpha_cutoff;

	float t = tip_at_v_one ? UV.y : 1.0 - UV.y;
	t = smoothstep(gradient_start, gradient_end, t);
	// A little brightness variation per strand (the strand texture's colour).
	vec3 variation = mix(vec3(1.0), strand.rgb * 1.6, color_variation);
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	// The strand texture is sRGB here and the factor acts like factor^2.2: do the brightness variation in linear light and encode it.
	variation = pow(mix(vec3(1.0), pow(strand.rgb, vec3(2.2)) * 1.6, color_variation), vec3(1.0 / 2.2));
#endif
	vec3 base = mix(root_color.rgb, tip_color.rgb, t) * variation;
	ALBEDO = base;
	ROUGHNESS = roughness;
	SPECULAR = specular;
	ANISOTROPY = anisotropy;
	ANISOTROPY_FLOW = texture(flow_texture, uv).rg;
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	BACKLIGHT = pow(base, vec3(2.2)) * translucency;   // BACKLIGHT is linear in all renderers, base is sRGB here
#else
	BACKLIGHT = base * translucency;
#endif
	RIM = sheen;
	RIM_TINT = 0.5;
}
)GDSHADER";

HairMaterial::HairMaterial() {
	_use_shader(SNAME("HairMaterial"), hair_shader_code);
}

static const char *strand_hair_shader_code = R"GDSHADER(
// Godot-Noa: shader of StrandHairMaterial (hair and fur as thin ribbons or cards, strand based lighting).
shader_type spatial;
render_mode cull_disabled, diffuse_lambert, specular_disabled, blend_mix, depth_draw_never, rt_strand_hair;

group_uniforms colour;
uniform vec4 hair_color : source_color = vec4(0.45, 0.30, 0.18, 1.0);
uniform bool use_vertex_color = true;
uniform vec4 root_color : source_color = vec4(1.0, 1.0, 1.0, 1.0);
uniform float root_length : hint_range(0.0, 1.0, 0.01) = 0.35;
uniform float root_darkening : hint_range(0.0, 1.0, 0.01) = 0.35;

group_uniforms strand_lighting;
uniform float primary_roughness : hint_range(0.05, 1.0, 0.01) = 0.3;
uniform float cuticle_tilt_degrees : hint_range(0.0, 10.0, 0.1) = 3.0;
uniform float primary_strength : hint_range(0.0, 4.0, 0.01) = 1.0;
uniform float transmission_strength : hint_range(0.0, 4.0, 0.01) = 1.0;
uniform float secondary_strength : hint_range(0.0, 4.0, 0.01) = 1.0;
uniform float diffuse_strength : hint_range(0.0, 2.0, 0.01) = 1.0;
uniform float scatter : hint_range(0.0, 1.0, 0.01) = 0.5;
// How much the soft body follows the ribbon's normal. 0: a strand gets the same diffuse light from every side, like a free cylinder (the old
// look). 1: like a flat surface, light that comes from behind the ribbon (the side that faces away from the light) does not reach it. In a
// hair mass the strands on the far side of the light are buried in the hair and in the head, which the direction-free occlusion cannot know.
uniform float diffuse_facing : hint_range(0.0, 1.0, 0.01) = 0.0;
uniform float shadow_leak : hint_range(0.0, 1.0, 0.01) = 0.0;

group_uniforms strand_variation;
// Every strand gets its own brightness and highlight position (from UV.x, which the mesh keeps constant per strand), so that
// neighboring strands do not all shine alike.
uniform float strand_variation : hint_range(0.0, 1.0, 0.01) = 0.0;
// Occlusion baked into COLOR.a (1 = open, 0 = buried in the hair), for example from the strand density around each vertex.
// It darkens all strand lighting and the ambient light; real strand shadows are far too fine for a shadow map.
uniform float occlusion_strength : hint_range(0.0, 1.0, 0.01) = 0.0;
uniform float occlusion_power : hint_range(0.5, 4.0, 0.05) = 1.5;
// Light hair is a see-through medium: the light that the strands in front take away from the direct light is scattered on to the strands
// behind them (forward scattering and bounces between neighbors, the "multiple scattering" of dual scattering hair models). 0 darkens
// the buried strands by the same factor for every hair colour (the old look); 1 lets the occlusion fade with the hair's scattering
// albedo: white hair hardly darkens, dark hair darkens as before, and no strand ever gets more light than an unoccluded one.
uniform float multiple_scattering : hint_range(0.0, 1.0, 0.01) = 0.0;

group_uniforms strand_shape;
uniform float strand_width = 0.00028;
uniform float tip_width_scale : hint_range(0.0, 1.0, 0.01) = 0.1;
uniform float min_width_pixels : hint_range(0.0, 4.0, 0.05) = 0.0;
uniform bool tip_at_v_one = true;

varying vec3 strand_tangent_view;
varying float strand_t;
varying float strand_coverage;
varying float strand_id;
varying float strand_occlusion;
varying vec3 strand_transmit;

void vertex() {
	float t = tip_at_v_one ? UV.y : 1.0 - UV.y;
	strand_t = t;
	strand_coverage = 1.0;
	strand_id = UV.x;
	strand_occlusion = 1.0;
	if (occlusion_strength > 0.0) {
		strand_occlusion = pow(clamp(mix(1.0, COLOR.a, occlusion_strength), 0.0, 1.0), occlusion_power);
	}
	if (min_width_pixels > 0.0) {
		// Ribbons thinner than min_width_pixels are widened to it and made see-through by the same ratio, so that the strand keeps
		// its coverage (its mean brightness) but no longer breaks up into single pixels. Needs TANGENT = strand direction (model space) and UV2.x = +1 on the ribbon side that lies in the direction of cross(TANGENT, NORMAL), -1 on the other.
		float depth = PROJECTION_MATRIX[2][3] != 0.0 ? max(-(MODELVIEW_MATRIX * vec4(VERTEX, 1.0)).z, 0.0001) : 1.0;
		float world_per_pixel = 2.0 * depth / (abs(PROJECTION_MATRIX[1][1]) * VIEWPORT_SIZE.y);
		if (PROJECTION_MATRIX[2][3] == 0.0) {
			world_per_pixel = 2.0 / (abs(PROJECTION_MATRIX[1][1]) * VIEWPORT_SIZE.y);
		}
		float model_scale = length(MODEL_MATRIX[0].xyz);
		float want_half = 0.5 * min_width_pixels * world_per_pixel / model_scale;
		float have_half = 0.5 * strand_width * mix(1.0, tip_width_scale, t);
		if (have_half < want_half) {
			vec3 w = normalize(cross(normalize(TANGENT), NORMAL));
			VERTEX += w * UV2.x * (want_half - have_half);
			strand_coverage = have_half / want_half;
		}
	}
}

void fragment() {
	// Strand direction in view space: the ribbons' V runs along the strand, so the direction is across the iso lines of V inside the ribbon plane.
	vec3 dpdx = dFdx(VERTEX);
	vec3 dpdy = dFdy(VERTEX);
	float dvdx = dFdx(UV.y);
	float dvdy = dFdy(UV.y);
	vec3 across = dpdx * dvdy - dpdy * dvdx;
	vec3 face = cross(dpdx, dpdy);
	vec3 tangent = cross(face, across);
	if (dot(tangent, dpdx * dvdx + dpdy * dvdy) < 0.0) {
		tangent = -tangent;
	}
	if (!tip_at_v_one) {
		tangent = -tangent;
	}
	float tl = length(tangent);
	strand_tangent_view = tl > 1e-20 ? tangent / tl : normalize(cross(NORMAL, vec3(0.0, 1.0, 0.0)) + vec3(1e-4));

	vec3 base = hair_color.rgb;
	if (use_vertex_color) {
		base *= COLOR.rgb;
	}
	float root = 1.0 - smoothstep(0.0, max(root_length, 0.001), strand_t);
	base *= mix(vec3(1.0), root_color.rgb, root * root_darkening);
	if (strand_variation > 0.0) {
		float strand_brightness = mix(1.0, 0.35 + 1.3 * fract(strand_id * 91.7 + 0.31), strand_variation);
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
		// Compatibility reads ALBEDO as sRGB: a factor on it acts as factor^2.2 in linear light. Take the factor to 1/2.2 so that the
		// strand brightness varies by the same amount as in Forward+ and Mobile.
		strand_brightness = pow(strand_brightness, 1.0 / 2.2);
#endif
		base *= strand_brightness;
	}
	ALBEDO = base;
	// Light that reaches a buried strand: the occlusion lifted by the hair's scattering albedo. occlusion^(1 - ms * w(albedo)) is the occlusion
	// itself for dark hair (w = 0 below an albedo of 0.05), and one for light hair at multiple_scattering = 1 (w = 1 from an albedo of 0.6).
	// It never exceeds one, so a strand never gets more light than an unoccluded one: the term cannot add energy.
	strand_transmit = vec3(strand_occlusion);
	if (multiple_scattering > 0.0 && strand_occlusion < 1.0) {
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
		// Compatibility works with the sRGB value of the albedo; one exponent from its luminance is enough there.
		float albedo_lin = dot(pow(clamp(base, vec3(0.0), vec3(1.0)), vec3(2.2)), vec3(0.2126, 0.7152, 0.0722));
		strand_transmit = vec3(pow(max(strand_occlusion, 1e-4), 1.0 - multiple_scattering * smoothstep(0.05, 0.6, albedo_lin)));
#else
		vec3 albedo_lin = clamp(base, vec3(0.0), vec3(1.0));
		strand_transmit = pow(vec3(max(strand_occlusion, 1e-4)), vec3(1.0) - multiple_scattering * smoothstep(vec3(0.05), vec3(0.6), albedo_lin));
#endif
	}
	AO = dot(strand_transmit, vec3(1.0 / 3.0));
	AO_LIGHT_AFFECT = 0.0;
	ROUGHNESS = 1.0;
	SPECULAR = 0.0;
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	// Compatibility blends in sRGB (its output is sRGB), where a coverage of 0.2 would give about 0.03 in linear light. A power of 1/1.6 on
	// the alpha brings it back close to the linear coverage: 1/2.2 would be exact for one layer, but strands overlap, and 1/1.6 keeps the
	// mean within about 15 % for sparse and dense hair alike.
	ALPHA = pow(strand_coverage, 1.0 / 1.6);
#else
	ALPHA = strand_coverage;
#endif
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
	vec3 T = normalize(strand_tangent_view);
	vec3 L = normalize(LIGHT);
	vec3 V = normalize(VIEW);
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

	float atten = shadow_leak > 0.0 ? mix(ATTENUATION, 1.0, shadow_leak) : ATTENUATION;
	// Area lights call light() only because of the LIGHT_AREA_* built-ins used here. The lobes are evaluated towards the light's center, like
	// for a point light, with the light's radiance times its solid angle as the intensity. The longitudinal lobes are widened by the light's
	// angular size (a light spanning delta radians moves theta_h by about delta / 8), which is what averaging the lobes over the light gives.
	float light_scale = LIGHT_IS_AREA ? LIGHT_AREA_SOLID_ANGLE : 1.0;
	float area_sigma = LIGHT_IS_AREA ? 0.25 * sqrt(LIGHT_AREA_SOLID_ANGLE / PI) : 0.0;
	float cos_i = sqrt(max(1.0 - sin_i * sin_i, 0.0)); // light across the strand

	// Longitudinal widths and shifts: R is the shifted primary highlight, TT passes through the strand, TRT is the tinted secondary highlight.
	float beta = mix(0.035, 0.35, primary_roughness);
	float alpha = radians(cuticle_tilt_degrees);
	if (strand_variation > 0.0) {
		// Each strand tilts its cuticle a little differently, which moves its highlight along the strand.
		alpha *= 1.0 + 1.2 * strand_variation * (fract(strand_id * 53.3 + 0.77) - 0.5);
	}
	float sigma2 = area_sigma * area_sigma;
	float m_r = gaussian(sqrt(beta * beta + sigma2), theta_h + 2.0 * alpha);
	float m_tt = gaussian(sqrt(0.25 * beta * beta + sigma2), theta_h - alpha);
	float m_trt = gaussian(sqrt(4.0 * beta * beta + sigma2), theta_h - 4.0 * alpha);

	// Azimuth: closed form fits of the Marschner terms (Karis 2016).
	float n_r = 0.25 * cos_half_phi;
	float n_tt = exp(-3.65 * cos_phi - 3.98);
	float n_trt = exp(17.0 * cos_phi - 16.78);

	float f_r = schlick(0.0465, cos_d * cos_half_phi);
	vec3 trans = pow(max(ALBEDO, vec3(0.002)), vec3(0.8 / max(cos_d, 0.2)));
	float f_in = schlick(0.0465, cos_d * 0.5);
	vec3 a_tt = trans * (1.0 - f_r) * (1.0 - f_r);
	vec3 a_trt = trans * trans * (1.0 - f_r) * (1.0 - f_r) * f_in;

	float inv_cos2 = 1.0 / max(cos_d * cos_d, 0.05);
	vec3 spec = vec3(f_r * m_r * n_r * primary_strength * 4.0);
	spec += a_tt * m_tt * n_tt * transmission_strength;
	spec += a_trt * m_trt * n_trt * secondary_strength;
	spec *= inv_cos2 * cos_i;
	// The light that reaches a buried strand is the open light times strand_transmit (the plain occlusion unless multiple_scattering lifts it);
	// all lobes and the soft body see the same light.
	SPECULAR_LIGHT += spec * LIGHT_COLOR * atten * strand_transmit * light_scale / PI;

	// Soft body of the hair (multiple scattering between strands): Kajiya-Kay term lifted towards 1 by `scatter`, wrapped a little around the strand.
	float kk = mix(cos_i, 1.0, scatter);
	float facing = 1.0;
	if (diffuse_facing > 0.0) {
		// A ribbon has two sides: the normal that counts is the one that faces the viewer, whichever way the mesh's winding turns NORMAL.
		vec3 n = normalize(NORMAL);
		n = dot(n, V) < 0.0 ? -n : n;
		facing = mix(1.0, clamp((dot(n, L) + 0.25) / 1.25, 0.0, 1.0), diffuse_facing);
	}
	DIFFUSE_LIGHT += diffuse_strength * kk * facing * LIGHT_COLOR * atten * strand_transmit * light_scale / PI;
}
)GDSHADER";

StrandHairMaterial::StrandHairMaterial() {
	_use_shader(SNAME("StrandHairMaterial"), strand_hair_shader_code);
}

static const char *eye_shader_code = R"GDSHADER(
// Godot-Noa: shader of EyeMaterial (iris below a glossy cornea, pupil, sclera).
shader_type spatial;
render_mode diffuse_burley, specular_schlick_ggx;

group_uniforms layout;
uniform vec2 iris_center = vec2(0.5, 0.5);
uniform float iris_radius : hint_range(0.01, 0.5, 0.001) = 0.18;

group_uniforms iris;
uniform vec4 iris_color_inner : source_color = vec4(0.35, 0.22, 0.08, 1.0);
uniform vec4 iris_color_outer : source_color = vec4(0.12, 0.3, 0.2, 1.0);
uniform sampler2D iris_texture : source_color, filter_linear_mipmap, repeat_disable, hint_default_white;
uniform float iris_texture_amount : hint_range(0.0, 1.0, 0.01) = 0.0;
uniform float pupil_size : hint_range(0.0, 1.0, 0.01) = 0.35;
uniform float limbal_ring : hint_range(0.0, 1.0, 0.01) = 0.6;
uniform float iris_depth : hint_range(0.0, 0.2, 0.001) = 0.045;
// 1 = the simple parallax shift below. Above 1 the view ray is bent at the cornea with Snell's law (the cornea is about 1.34), which
// makes the iris move less when the eye is seen from the side, as a real iris does.
uniform float cornea_refraction_index : hint_range(1.0, 1.5, 0.001) = 1.0;

group_uniforms sclera;
uniform vec4 sclera_color : source_color = vec4(0.9, 0.88, 0.86, 1.0);
uniform sampler2D sclera_texture : source_color, filter_linear_mipmap, repeat_enable, hint_default_white;
uniform float redness : hint_range(0.0, 1.0, 0.01) = 0.0;
// Optional shading of the sclera that was painted or baked: multipliers (1 = no change, values below 1 darken) for the shadow under
// the upper lid, the darker corners and the vessels. Plain data, not a colour; sampled with the mesh UV as it is, without tiling.
uniform sampler2D sclera_shade_texture : filter_linear_mipmap, repeat_disable, hint_default_white;
uniform float sclera_shade_strength : hint_range(0.0, 1.0, 0.01) = 1.0;

group_uniforms surface;
uniform float cornea_roughness : hint_range(0.0, 0.5, 0.005) = 0.04;
uniform float sclera_roughness : hint_range(0.0, 1.0, 0.01) = 0.3;
uniform float sss_strength : hint_range(0.0, 1.0, 0.01) = 0.0;

group_uniforms eyelids;
// The lids shade the eyeball next to them: the upper lid keeps light from above off the top of the eye, and the corners are darker
// and pinker. The lids are described in the frame of the head, in degrees of elevation as seen from the middle of the eyeball, so
// the shading stays at the lids when the eye turns (set gaze_degrees from the eye's rotation) and a blink is an animated
// lid_upper_degrees. All three effects are off at 0.
uniform vec3 eye_center = vec3(0.0, 0.0, 0.0);   // middle of the eyeball in model space
uniform vec3 eye_forward = vec3(0.0, 0.0, 1.0);   // direction the eye looks in model space when it looks straight ahead
uniform vec2 gaze_degrees = vec2(0.0, 0.0);   // how far the eye is turned inside the head: yaw towards +X of the eye frame, pitch up
uniform float lid_upper_degrees : hint_range(0.0, 80.0, 0.5) = 32.0;
uniform float lid_lower_degrees : hint_range(0.0, 80.0, 0.5) = 24.0;   // below the horizontal
uniform float lid_softness_degrees : hint_range(1.0, 40.0, 0.5) = 14.0;
uniform float lid_shadow_strength : hint_range(0.0, 1.0, 0.01) = 0.0;
uniform float lid_light_affect : hint_range(0.0, 1.0, 0.01) = 0.8;   // how much of the lid shade also takes away direct light
uniform float corner_tint_amount : hint_range(0.0, 1.0, 0.01) = 0.0;
uniform vec4 corner_tint : source_color = vec4(0.95, 0.62, 0.55, 1.0);
uniform float wet_edge : hint_range(0.0, 1.0, 0.01) = 0.0;   // glossy tear film where the sclera meets the lids

varying vec3 eye_dir;

void vertex() {
	eye_dir = VERTEX - eye_center;
}

float hash21(vec2 p) {
	p = fract(p * vec2(123.34, 456.21));
	p += dot(p, p + 45.32);
	return fract(p.x * p.y);
}

float value_noise(vec2 p) {
	vec2 i = floor(p);
	vec2 f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(hash21(i), hash21(i + vec2(1.0, 0.0)), f.x), mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), f.x), f.y);
}

void fragment() {
	// Tangent frame from the screen-space derivatives, so the mesh needs no tangents.
	vec3 dp1 = dFdx(VERTEX);
	vec3 dp2 = dFdy(VERTEX);
	vec2 duv1 = dFdx(UV);
	vec2 duv2 = dFdy(UV);
	vec3 dp2perp = cross(dp2, NORMAL);
	vec3 dp1perp = cross(NORMAL, dp1);
	vec3 tangent = dp2perp * duv1.x + dp1perp * duv2.x;
	vec3 bitangent = dp2perp * duv1.y + dp1perp * duv2.y;
	float inv_max = inversesqrt(max(dot(tangent, tangent), dot(bitangent, bitangent)) + 1e-12);
	tangent *= inv_max;
	bitangent *= inv_max;
	vec3 view = normalize(VIEW);
	vec3 view_t = vec3(dot(view, tangent), dot(view, bitangent), dot(view, NORMAL));

	vec2 uvc = UV - iris_center;
	// Where the cornea ends (seen straight from the front) the surface turns into sclera.
	float iris_mask = 1.0 - smoothstep(iris_radius * 0.96, iris_radius * 1.04, length(uvc));

	// The iris lies below the cornea: shift what is seen there against the view direction.
	vec2 ruv = uvc + view_t.xy / max(view_t.z, 0.25) * iris_depth;
	if (cornea_refraction_index > 1.001) {
		float sin_i = min(length(view_t.xy), 0.999);
		float sin_r = sin_i / cornea_refraction_index;
		ruv = uvc + view_t.xy / max(sin_i, 1e-4) * (sin_r * inversesqrt(1.0 - sin_r * sin_r)) * iris_depth;
	}
	float r = length(ruv) / iris_radius;
	float ang = atan(ruv.y, ruv.x);

	// Iris: colour from the pupil edge to the outer edge, radial streaks, a lighter ring around the pupil.
	float streaks = value_noise(vec2(ang * 9.0, r * 3.0)) * 0.6 + value_noise(vec2(ang * 23.0, r * 6.0)) * 0.4;
	vec3 iris = mix(iris_color_inner.rgb, iris_color_outer.rgb, smoothstep(0.25, 0.95, r));
	// Factors on the colour: in Compatibility (sRGB) a factor f acts like f^2.2, so they are brought into linear terms there.
	float streak_factor = 0.65 + 0.7 * streaks;
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	streak_factor = pow(streak_factor, 1.0 / 2.2);
#endif
	iris *= streak_factor;
	iris = mix(iris, texture(iris_texture, ruv / iris_radius * 0.5 + 0.5).rgb, iris_texture_amount);
	float limbal_factor = 1.0 - limbal_ring * smoothstep(0.7, 1.0, r);
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	limbal_factor = pow(limbal_factor, 1.0 / 2.2);
#endif
	iris *= limbal_factor;
	float pupil_r = mix(0.15, 0.6, pupil_size);
	float pupil = smoothstep(pupil_r + 0.04, pupil_r - 0.04, r);
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	iris *= pow(1.0 - pupil, 1.0 / 2.2);
#else
	iris *= 1.0 - pupil;
#endif

	vec3 sclera = sclera_color.rgb * texture(sclera_texture, UV * 4.0).rgb;
	float veins = value_noise(UV * 60.0) * value_noise(UV * 25.0 + 7.0);
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	// The vessel colour is a linear literal; in Compatibility it has to be encoded like the colors it is mixed with.
	sclera = mix(sclera, pow(vec3(0.75, 0.25, 0.22), vec3(1.0 / 2.2)), redness * smoothstep(0.15, 0.6, veins));
#else
	sclera = mix(sclera, vec3(0.75, 0.25, 0.22), redness * smoothstep(0.15, 0.6, veins));
#endif
	{
		// The shade is a multiplier of the light the sclera returns. Compatibility multiplies the colour as sRGB, where a factor f
		// would act as f^2.2, so it is brought into the same space as the colour first.
		vec3 shade = mix(vec3(1.0), texture(sclera_shade_texture, UV).rgb, sclera_shade_strength);
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
		shade = pow(shade, vec3(1.0 / 2.2));
#endif
		sclera *= shade;
	}

	float lid_ao = 1.0;
	float wet_band = 0.0;
	if (lid_shadow_strength > 0.0 || corner_tint_amount > 0.0 || wet_edge > 0.0) {
		// Direction from the middle of the eyeball, in the frame of the eye, then turned back by the gaze into the frame of the head.
		vec3 d = normalize(eye_dir);
		vec3 f = normalize(eye_forward);
		vec3 up = normalize(vec3(0.0, 1.0, 0.0) - f * f.y + vec3(1e-5, 0.0, 0.0));
		vec3 right = cross(up, f);
		vec3 e = vec3(dot(d, right), dot(d, up), dot(d, f));
		float yaw = radians(gaze_degrees.x);
		float pitch = radians(gaze_degrees.y);
		e = vec3(e.x * cos(yaw) + e.z * sin(yaw), e.y, e.z * cos(yaw) - e.x * sin(yaw));
		e = vec3(e.x, e.y * cos(pitch) + e.z * sin(pitch), e.z * cos(pitch) - e.y * sin(pitch));
		float elev = degrees(asin(clamp(e.y, -1.0, 1.0)));
		float azim = abs(degrees(atan(e.x, max(e.z, 1e-4))));
		float soft = lid_softness_degrees;
		float occ_up = smoothstep(lid_upper_degrees - soft, lid_upper_degrees, elev);
		float occ_low = smoothstep(-lid_lower_degrees + soft, -lid_lower_degrees, elev) * 0.6;
		float occ_corner = smoothstep(35.0, 60.0, azim) * 0.7;
		lid_ao = 1.0 - lid_shadow_strength * max(max(occ_up, occ_low), occ_corner);
		float edge = max(1.0 - abs(elev - lid_upper_degrees) / (0.5 * soft), 1.0 - abs(elev + lid_lower_degrees) / (0.5 * soft));
		wet_band = clamp(edge, 0.0, 1.0) * wet_edge;
		sclera *= mix(vec3(1.0), corner_tint.rgb, corner_tint_amount * smoothstep(30.0, 60.0, azim));
	}

	ALBEDO = mix(sclera, iris, iris_mask);
	ROUGHNESS = mix(sclera_roughness, cornea_roughness, iris_mask);
	ROUGHNESS = mix(ROUGHNESS, cornea_roughness, wet_band * (1.0 - iris_mask));
	AO = lid_ao;
	AO_LIGHT_AFFECT = lid_light_affect;
	// The cornea is a wet, clear dome over the iris and the sclera is wet as well.
	SPECULAR = 0.55;
	SSS_STRENGTH = sss_strength * (1.0 - iris_mask);
}
)GDSHADER";

EyeMaterial::EyeMaterial() {
	_use_shader(SNAME("EyeMaterial"), eye_shader_code);
}
