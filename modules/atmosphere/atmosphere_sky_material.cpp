/**************************************************************************/
/*  atmosphere_sky_material.cpp                                           */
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

#include "atmosphere_sky_material.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "servers/rendering/rendering_server.h"

static const int TRANSMITTANCE_WIDTH = 128;
static const int TRANSMITTANCE_HEIGHT = 32;
static const int MULTI_SCATTERING_SIZE = 32;

Mutex AtmosphereSkyMaterial::shader_mutex;
RID AtmosphereSkyMaterial::shader_cache;

void AtmosphereSkyMaterial::_update_shader() {
	MutexLock shader_lock(shader_mutex);
	if (shader_cache.is_valid()) {
		return;
	}
	shader_cache = RS::get_singleton()->shader_create();

	// The code is plain sky shader code, so it can also be copied into a ShaderMaterial and changed there.
	// The Compatibility renderer treats the colour of a sky shader as sRGB and converts it to linear afterwards,
	// the other renderers expect linear values. Encode it there so that all renderers show the same sky.
	String fixup;
	String night_fixup;
	if (OS::get_singleton()->get_current_rendering_method() == "gl_compatibility") {
		fixup = "COLOR = max(vec3(1.055) * pow(max(COLOR, vec3(0.0)), vec3(0.416666667)) - vec3(0.055), vec3(0.0));";
		// The night sky texture is read as an sRGB value there, the radiance is worked out in linear light.
		night_fixup = "night = mix(pow((night + vec3(0.055)) / 1.055, vec3(2.4)), night / 12.92, lessThan(night, vec3(0.04045)));";
	}

	String code = R"(
// Godot-Noa: shader of AtmosphereSkyMaterial (physically based atmosphere with multiple scattering).
// Lengths are in kilometers. The lookup tables come from the material.

shader_type sky;
render_mode use_debanding;

uniform sampler2D transmittance_lut : filter_linear, repeat_disable, hint_default_white;
uniform sampler2D multi_scattering_lut : filter_linear, repeat_disable, hint_default_black;
uniform sampler2D night_sky : filter_linear, source_color, hint_default_black;

uniform vec4 planet = vec4(6360.0, 6460.0, 6360.01, 0.0); // planet radius, top radius, observer radius.
uniform vec3 rayleigh_scattering = vec3(0.005802, 0.013558, 0.0331);
uniform vec4 medium_params = vec4(8.0, 0.003996, 0.000444, 1.2); // Rayleigh height, Mie scattering, Mie absorption, Mie height.
uniform vec3 ozone_absorption = vec3(0.00065, 0.001881, 0.000085);
uniform vec3 ground_albedo = vec3(0.3);
uniform vec4 sun_params = vec4(1.0, 1.0, 30.0, 0.8); // intensity, disk scale, disk energy, Mie anisotropy.
uniform vec4 render_params = vec4(1.0, 1.0, 0.0, 0.0); // multiple scattering, energy multiplier.
uniform vec4 sun_color_override = vec4(1.0, 1.0, 1.0, 0.0); // colour, and 1 to use it instead of the colour and energy of the light.
uniform vec4 lut_sizes = vec4(128.0, 32.0, 32.0, 32.0); // transmittance table, multiple scattering table.
uniform float view_samples = 24.0;

vec2 transmittance_uv(float r, float mu) {
	float rg = planet.x;
	float rt = planet.y;
	float h = sqrt(max(0.0, rt * rt - rg * rg));
	float rho = sqrt(max(0.0, r * r - rg * rg));
	float d = max(0.0, -r * mu + sqrt(max(0.0, r * r * (mu * mu - 1.0) + rt * rt)));
	float d_min = rt - r;
	float d_max = rho + h;
	vec2 x = vec2(clamp((d - d_min) / max(d_max - d_min, 1e-5), 0.0, 1.0), clamp(rho / h, 0.0, 1.0));
	return (x * (lut_sizes.xy - 1.0) + 0.5) / lut_sizes.xy;
}

vec3 sun_transmittance(float r, float mu_sun) {
	// The sun is hidden when the horizon of the planet is above it.
	float sin_horizon = planet.x / max(r, planet.x);
	float cos_horizon = -sqrt(max(0.0, 1.0 - sin_horizon * sin_horizon));
	if (mu_sun < cos_horizon) {
		return vec3(0.0);
	}
	return texture(transmittance_lut, transmittance_uv(r, mu_sun)).rgb;
}

vec3 multi_scattering(float r, float mu_sun) {
	vec2 x = vec2(mu_sun * 0.5 + 0.5, clamp((r - planet.x) / (planet.y - planet.x), 0.0, 1.0));
	return texture(multi_scattering_lut, (x * (lut_sizes.zw - 1.0) + 0.5) / lut_sizes.zw).rgb;
}

float rayleigh_phase(float cos_theta) {
	return 3.0 / (16.0 * PI) * (1.0 + cos_theta * cos_theta);
}

// Cornette-Shanks phase function for Mie scattering.
float mie_phase(float cos_theta, float g) {
	float k = 3.0 / (8.0 * PI) * (1.0 - g * g) / (2.0 + g * g);
	return k * (1.0 + cos_theta * cos_theta) / pow(max(1.0 + g * g - 2.0 * g * cos_theta, 1e-4), 1.5);
}

void sky() {
	vec3 dir = normalize(EYEDIR);
	vec3 night = texture(night_sky, SKY_COORDS).rgb;
	// NIGHT_FIXUP

	if (!LIGHT0_ENABLED) {
		// There is no sun: only the night sky.
		COLOR = night * render_params.y;
	} else {
		float night_fade = 1.0;
		vec3 sun_dir = normalize(LIGHT0_DIRECTION);
		// A light of energy 1 lights a white diffuse surface to 1, which is an illuminance of PI.
		vec3 sun_color = mix(LIGHT0_COLOR * LIGHT0_ENERGY, sun_color_override.rgb, sun_color_override.a);
		vec3 sun_illuminance = sun_color * sun_params.x * PI;
		night_fade = smoothstep(0.05, -0.2, sun_dir.y);

		float rg = planet.x;
		float rt = planet.y;
		float r0 = planet.z;
		vec3 origin = vec3(0.0, r0, 0.0);
		float mu = dir.y;

		float t_top = max(0.0, -r0 * mu + sqrt(max(0.0, r0 * r0 * (mu * mu - 1.0) + rt * rt)));
		float t_ground = -1.0;
		if (mu < 0.0) {
			float discriminant = r0 * r0 * (mu * mu - 1.0) + rg * rg;
			if (discriminant >= 0.0) {
				t_ground = -r0 * mu - sqrt(discriminant);
			}
		}
		bool hits_ground = t_ground > 0.0;
		float t_max = hits_ground ? t_ground : t_top;

		int samples = int(clamp(view_samples, 1.0, 64.0));
		float ds = t_max / float(samples);

		float cos_theta = dot(dir, sun_dir);
		float phase_r = rayleigh_phase(cos_theta);
		float phase_m = mie_phase(cos_theta, sun_params.w);

		vec3 radiance = vec3(0.0);
		vec3 throughput = vec3(1.0);

		for (int i = 0; i < 64; i++) {
			if (i >= samples) {
				break;
			}
			float t = (float(i) + 0.5) * ds;
			vec3 pos = origin + dir * t;
			float r = length(pos);
			float h = max(r - rg, 0.0);

			float density_r = exp(-h / medium_params.x);
			float density_m = exp(-h / medium_params.w);
			float density_o = max(0.0, 1.0 - abs(h - 25.0) / 15.0);

			vec3 scattering_r = rayleigh_scattering * density_r;
			float scattering_m = medium_params.y * density_m;
			vec3 scattering = scattering_r + scattering_m;
			vec3 extinction = scattering + medium_params.z * density_m + ozone_absorption * density_o;
			vec3 step_transmittance = exp(-extinction * ds);

			float mu_sun = dot(pos, sun_dir) / r;
			vec3 in_scattered = sun_transmittance(r, mu_sun) * (scattering_r * phase_r + scattering_m * phase_m);
			in_scattered += multi_scattering(r, mu_sun) * render_params.x * scattering;
			in_scattered *= sun_illuminance;

			// Light scattered towards the eye within this step, with the light lost on the way in it.
			radiance += throughput * (in_scattered - in_scattered * step_transmittance) / max(extinction, vec3(1e-7));
			throughput *= step_transmittance;
		}

		if (hits_ground) {
			vec3 ground_pos = origin + dir * t_ground;
			vec3 normal = normalize(ground_pos);
			float n_dot_l = dot(normal, sun_dir);
			if (n_dot_l > 0.0) {
				radiance += throughput * sun_illuminance * sun_transmittance(rg, n_dot_l) * n_dot_l * ground_albedo / PI;
			}
		} else {
			// LIGHT0_SIZE is the angular diameter of the light in radians. It is 0 by default, so the disk never gets
			// smaller than the real sun (0.53 degrees).
			float disk_radius = 0.5 * max(LIGHT0_SIZE, 0.00925) * sun_params.y;
			float disk = smoothstep(cos(disk_radius), cos(disk_radius * 0.8), cos_theta);
			radiance += throughput * sun_color * sun_params.z * disk;
			radiance += night * throughput * night_fade;
		}

		COLOR = radiance * render_params.y;
	}

	// RENDERER_FIXUP
}
)";
	RS::get_singleton()->shader_set_code(shader_cache, code.replace("// RENDERER_FIXUP", fixup).replace("// NIGHT_FIXUP", night_fixup));
}

void AtmosphereSkyMaterial::cleanup_shader() {
	if (shader_cache.is_valid()) {
		RS::get_singleton()->free_rid(shader_cache);
		shader_cache = RID();
	}
}

void AtmosphereSkyMaterial::_update_model() {
	model.planet_radius = planet_radius;
	model.top_radius = planet_radius + atmosphere_height;
	model.rayleigh_scattering = Vector3(rayleigh_color.r, rayleigh_color.g, rayleigh_color.b) * rayleigh_density;
	model.rayleigh_scale_height = rayleigh_scale_height;
	model.mie_scattering = mie_scattering;
	model.mie_absorption = mie_absorption;
	model.mie_scale_height = mie_scale_height;
	model.ozone_absorption = Vector3(0.000650f, 0.001881f, 0.000085f) * ozone_amount;
	model.ground_albedo = Vector3(ground_albedo.r, ground_albedo.g, ground_albedo.b);
}

void AtmosphereSkyMaterial::_set_param(const StringName &p_name, const Variant &p_value) {
	RS::get_singleton()->material_set_param(_get_material(), p_name, p_value);
}

void AtmosphereSkyMaterial::_push_uniforms() {
	_update_model();
	_set_param("planet", Vector4(model.planet_radius, model.top_radius, model.planet_radius + observer_altitude * 0.001f, 0.0f));
	_set_param("rayleigh_scattering", model.rayleigh_scattering);
	_set_param("medium_params", Vector4(rayleigh_scale_height, mie_scattering, mie_absorption, mie_scale_height));
	_set_param("ozone_absorption", model.ozone_absorption);
	_set_param("ground_albedo", model.ground_albedo);
	_set_param("sun_params", Vector4(sun_intensity, sun_disk_scale, sun_disk_energy, mie_anisotropy));
	_set_param("render_params", Vector4(multi_scattering, energy_multiplier, 0.0f, 0.0f));
	_set_param("sun_color_override", Vector4(sun_color.r, sun_color.g, sun_color.b, use_light_color ? 0.0f : 1.0f));
	_set_param("lut_sizes", Vector4(TRANSMITTANCE_WIDTH, TRANSMITTANCE_HEIGHT, MULTI_SCATTERING_SIZE, MULTI_SCATTERING_SIZE));
	_set_param("view_samples", float(view_samples));
}

static Ref<Image> _lut_to_image(const AtmosphereModel::LUT &p_lut) {
	Ref<Image> image = Image::create_empty(p_lut.width, p_lut.height, false, Image::FORMAT_RGBAH);
	for (int y = 0; y < p_lut.height; y++) {
		for (int x = 0; x < p_lut.width; x++) {
			const Vector3 v = p_lut.get(x, y);
			image->set_pixel(x, y, Color(v.x, v.y, v.z, 1.0f));
		}
	}
	return image;
}

void AtmosphereSkyMaterial::_update_luts() {
	luts_update_queued = false;
	if (!luts_dirty && transmittance_texture.is_valid()) {
		return;
	}
	luts_dirty = false;
	_update_model();
	model.build_transmittance_lut(transmittance_lut, TRANSMITTANCE_WIDTH, TRANSMITTANCE_HEIGHT);
	model.build_multi_scattering_lut(multi_scattering_lut, transmittance_lut, MULTI_SCATTERING_SIZE, MULTI_SCATTERING_SIZE);

	Ref<Image> transmittance_image = _lut_to_image(transmittance_lut);
	Ref<Image> multi_scattering_image = _lut_to_image(multi_scattering_lut);
	if (transmittance_texture.is_null()) {
		transmittance_texture = ImageTexture::create_from_image(transmittance_image);
		multi_scattering_texture = ImageTexture::create_from_image(multi_scattering_image);
		_set_param("transmittance_lut", transmittance_texture->get_rid());
		_set_param("multi_scattering_lut", multi_scattering_texture->get_rid());
	} else {
		transmittance_texture->update(transmittance_image);
		multi_scattering_texture->update(multi_scattering_image);
	}
}

void AtmosphereSkyMaterial::_queue_lut_update() {
	luts_dirty = true;
	if (luts_update_queued) {
		return;
	}
	luts_update_queued = true;
	// Several settings often change together (loading a scene, dragging a slider), so the tables are rebuilt once afterwards.
	callable_mp(this, &AtmosphereSkyMaterial::_update_luts).call_deferred();
}

#define ATMOSPHERE_SETTER_LUT(m_name, m_type, m_member) \
	void AtmosphereSkyMaterial::set_##m_name(m_type p_value) { \
		m_member = p_value; \
		_push_uniforms(); \
		_queue_lut_update(); \
	}

#define ATMOSPHERE_SETTER(m_name, m_type, m_member) \
	void AtmosphereSkyMaterial::set_##m_name(m_type p_value) { \
		m_member = p_value; \
		_push_uniforms(); \
	}

ATMOSPHERE_SETTER_LUT(planet_radius, float, planet_radius)
ATMOSPHERE_SETTER_LUT(atmosphere_height, float, atmosphere_height)
ATMOSPHERE_SETTER(observer_altitude, float, observer_altitude)
ATMOSPHERE_SETTER_LUT(ground_albedo, const Color &, ground_albedo)
ATMOSPHERE_SETTER_LUT(rayleigh_color, const Color &, rayleigh_color)
ATMOSPHERE_SETTER_LUT(rayleigh_density, float, rayleigh_density)
ATMOSPHERE_SETTER_LUT(rayleigh_scale_height, float, rayleigh_scale_height)
ATMOSPHERE_SETTER_LUT(mie_scattering, float, mie_scattering)
ATMOSPHERE_SETTER_LUT(mie_absorption, float, mie_absorption)
ATMOSPHERE_SETTER(mie_anisotropy, float, mie_anisotropy)
ATMOSPHERE_SETTER_LUT(mie_scale_height, float, mie_scale_height)
ATMOSPHERE_SETTER_LUT(ozone_amount, float, ozone_amount)
ATMOSPHERE_SETTER(sun_intensity, float, sun_intensity)
ATMOSPHERE_SETTER(sun_disk_scale, float, sun_disk_scale)
ATMOSPHERE_SETTER(sun_disk_energy, float, sun_disk_energy)
ATMOSPHERE_SETTER(use_light_color, bool, use_light_color)
ATMOSPHERE_SETTER(sun_color, const Color &, sun_color)
ATMOSPHERE_SETTER(multi_scattering, float, multi_scattering)
ATMOSPHERE_SETTER(energy_multiplier, float, energy_multiplier)

void AtmosphereSkyMaterial::set_view_samples(int p_samples) {
	view_samples = CLAMP(p_samples, 1, 128);
	_push_uniforms();
}

void AtmosphereSkyMaterial::set_night_sky(const Ref<Texture2D> &p_texture) {
	night_sky = p_texture;
	_set_param("night_sky", p_texture.is_valid() ? Variant(p_texture->get_rid()) : Variant());
}

Color AtmosphereSkyMaterial::get_sun_transmittance(const Vector3 &p_sun_direction) {
	_update_luts();
	const Vector3 sun = p_sun_direction.normalized();
	const float r = planet_radius + observer_altitude * 0.001f;
	const Vector3 t = model.sun_transmittance(transmittance_lut, r, sun.y);
	return Color(t.x, t.y, t.z);
}

Color AtmosphereSkyMaterial::get_sky_color(const Vector3 &p_direction, const Vector3 &p_sun_direction) {
	// Same march as the shader, without the sun disk and the night sky.
	_update_luts();
	const Vector3 dir = p_direction.normalized();
	const Vector3 sun_dir = p_sun_direction.normalized();
	const float rg = model.planet_radius;
	const float r0 = rg + observer_altitude * 0.001f;
	const Vector3 origin(0, r0, 0);
	const Vector3 sun_rgb = use_light_color ? Vector3(1, 1, 1) : Vector3(sun_color.r, sun_color.g, sun_color.b);

	const float t_top = model.distance_to_top(r0, dir.y);
	const float t_ground = model.distance_to_ground(r0, dir.y);
	const bool hits_ground = t_ground > 0.0f;
	const float t_max = hits_ground ? t_ground : t_top;
	const int samples = MAX(view_samples, 1);
	const float ds = t_max / float(samples);

	const float cos_theta = dir.dot(sun_dir);
	const float phase_r = 3.0f / (16.0f * Math::PI) * (1.0f + cos_theta * cos_theta);
	const float g = mie_anisotropy;
	const float k = 3.0f / (8.0f * Math::PI) * (1.0f - g * g) / (2.0f + g * g);
	const float phase_m = k * (1.0f + cos_theta * cos_theta) / Math::pow(MAX(1.0f + g * g - 2.0f * g * cos_theta, 1e-4f), 1.5f);

	Vector3 radiance;
	Vector3 throughput(1, 1, 1);
	for (int i = 0; i < samples; i++) {
		const Vector3 pos = origin + dir * ((float(i) + 0.5f) * ds);
		const float r = pos.length();
		const AtmosphereModel::Medium m = model.sample_medium(r - rg);
		const Vector3 step_t(Math::exp(-m.extinction.x * ds), Math::exp(-m.extinction.y * ds), Math::exp(-m.extinction.z * ds));
		const float mu_sun = pos.dot(sun_dir) / r;

		Vector3 in_scattered = model.sun_transmittance(transmittance_lut, r, mu_sun) * (m.scattering_rayleigh * phase_r + Vector3(1, 1, 1) * (m.scattering_mie * phase_m));

		const float ms_u = mu_sun * 0.5f + 0.5f;
		const float ms_v = CLAMP((r - rg) / (model.top_radius - rg), 0.0f, 1.0f);
		const float half = 0.5f / float(MULTI_SCATTERING_SIZE);
		in_scattered += multi_scattering_lut.sample(half + ms_u * (1.0f - 2.0f * half), half + ms_v * (1.0f - 2.0f * half)) * multi_scattering * m.scattering;
		in_scattered *= sun_rgb * (sun_intensity * Math::PI);

		const Vector3 ext = m.extinction;
		const Vector3 s_int(
				ext.x > 1e-7f ? (in_scattered.x - in_scattered.x * step_t.x) / ext.x : in_scattered.x * ds,
				ext.y > 1e-7f ? (in_scattered.y - in_scattered.y * step_t.y) / ext.y : in_scattered.y * ds,
				ext.z > 1e-7f ? (in_scattered.z - in_scattered.z * step_t.z) / ext.z : in_scattered.z * ds);
		radiance += throughput * s_int;
		throughput *= step_t;
	}
	if (hits_ground) {
		const Vector3 normal = (origin + dir * t_ground).normalized();
		const float n_dot_l = normal.dot(sun_dir);
		if (n_dot_l > 0.0f) {
			radiance += throughput * model.sun_transmittance(transmittance_lut, rg, n_dot_l) * n_dot_l * model.ground_albedo * sun_rgb * sun_intensity;
		}
	}
	radiance *= energy_multiplier;
	return Color(radiance.x, radiance.y, radiance.z);
}

void AtmosphereSkyMaterial::apply_to_light(DirectionalLight3D *p_light, float p_base_energy) {
	ERR_FAIL_NULL(p_light);
	const Transform3D xform = p_light->is_inside_tree() ? p_light->get_global_transform() : p_light->get_transform();
	const Color t = get_sun_transmittance(xform.basis.get_column(2)); // The local +Z axis of a light points at the sun.
	const float peak = MAX(t.r, MAX(t.g, t.b));
	if (peak < 0.0001f) {
		p_light->set_param(Light3D::PARAM_ENERGY, 0.0f);
		return;
	}
	p_light->set_color(Color(t.r / peak, t.g / peak, t.b / peak));
	p_light->set_param(Light3D::PARAM_ENERGY, p_base_energy * peak);
}

Shader::Mode AtmosphereSkyMaterial::get_shader_mode() const {
	return Shader::MODE_SKY;
}

RID AtmosphereSkyMaterial::get_shader_rid() const {
	_update_shader();
	return shader_cache;
}

RID AtmosphereSkyMaterial::get_rid() const {
	_update_shader();
	if (!shader_set) {
		RS::get_singleton()->material_set_shader(_get_material(), shader_cache);
		shader_set = true;
	}
	if (luts_dirty || transmittance_texture.is_null()) {
		// The first draw must not wait for the deferred update.
		const_cast<AtmosphereSkyMaterial *>(this)->_update_luts();
	}
	return _get_material();
}

void AtmosphereSkyMaterial::_bind_methods() {
#define BIND_ATMOSPHERE(m_name) \
	ClassDB::bind_method(D_METHOD("set_" #m_name, #m_name), &AtmosphereSkyMaterial::set_##m_name); \
	ClassDB::bind_method(D_METHOD("get_" #m_name), &AtmosphereSkyMaterial::get_##m_name);

	BIND_ATMOSPHERE(planet_radius)
	BIND_ATMOSPHERE(atmosphere_height)
	BIND_ATMOSPHERE(observer_altitude)
	BIND_ATMOSPHERE(ground_albedo)
	BIND_ATMOSPHERE(rayleigh_color)
	BIND_ATMOSPHERE(rayleigh_density)
	BIND_ATMOSPHERE(rayleigh_scale_height)
	BIND_ATMOSPHERE(mie_scattering)
	BIND_ATMOSPHERE(mie_absorption)
	BIND_ATMOSPHERE(mie_anisotropy)
	BIND_ATMOSPHERE(mie_scale_height)
	BIND_ATMOSPHERE(ozone_amount)
	BIND_ATMOSPHERE(sun_intensity)
	BIND_ATMOSPHERE(sun_disk_scale)
	BIND_ATMOSPHERE(sun_disk_energy)
	BIND_ATMOSPHERE(use_light_color)
	BIND_ATMOSPHERE(sun_color)
	BIND_ATMOSPHERE(multi_scattering)
	BIND_ATMOSPHERE(energy_multiplier)
	BIND_ATMOSPHERE(view_samples)

	ClassDB::bind_method(D_METHOD("set_night_sky", "night_sky"), &AtmosphereSkyMaterial::set_night_sky);
	ClassDB::bind_method(D_METHOD("get_night_sky"), &AtmosphereSkyMaterial::get_night_sky);

	ClassDB::bind_method(D_METHOD("get_sun_transmittance", "sun_direction"), &AtmosphereSkyMaterial::get_sun_transmittance);
	ClassDB::bind_method(D_METHOD("get_sky_color", "direction", "sun_direction"), &AtmosphereSkyMaterial::get_sky_color);
	ClassDB::bind_method(D_METHOD("apply_to_light", "light", "base_energy"), &AtmosphereSkyMaterial::apply_to_light, DEFVAL(1.0f));

	ADD_GROUP("Planet", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "planet_radius", PROPERTY_HINT_RANGE, "100,20000,1,suffix:km"), "set_planet_radius", "get_planet_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "atmosphere_height", PROPERTY_HINT_RANGE, "5,400,0.1,suffix:km"), "set_atmosphere_height", "get_atmosphere_height");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "observer_altitude", PROPERTY_HINT_RANGE, "0,100000,1,or_greater,suffix:m"), "set_observer_altitude", "get_observer_altitude");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "ground_albedo", PROPERTY_HINT_COLOR_NO_ALPHA), "set_ground_albedo", "get_ground_albedo");

	ADD_GROUP("Rayleigh", "rayleigh_");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "rayleigh_color", PROPERTY_HINT_COLOR_NO_ALPHA), "set_rayleigh_color", "get_rayleigh_color");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "rayleigh_density", PROPERTY_HINT_RANGE, "0,0.2,0.0001,or_greater"), "set_rayleigh_density", "get_rayleigh_density");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "rayleigh_scale_height", PROPERTY_HINT_RANGE, "0.1,50,0.1,suffix:km"), "set_rayleigh_scale_height", "get_rayleigh_scale_height");

	ADD_GROUP("Mie", "mie_");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "mie_scattering", PROPERTY_HINT_RANGE, "0,0.2,0.0001,or_greater"), "set_mie_scattering", "get_mie_scattering");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "mie_absorption", PROPERTY_HINT_RANGE, "0,0.2,0.0001,or_greater"), "set_mie_absorption", "get_mie_absorption");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "mie_anisotropy", PROPERTY_HINT_RANGE, "-0.99,0.99,0.01"), "set_mie_anisotropy", "get_mie_anisotropy");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "mie_scale_height", PROPERTY_HINT_RANGE, "0.1,20,0.1,suffix:km"), "set_mie_scale_height", "get_mie_scale_height");

	ADD_GROUP("Ozone", "ozone_");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "ozone_amount", PROPERTY_HINT_RANGE, "0,8,0.01,or_greater"), "set_ozone_amount", "get_ozone_amount");

	ADD_GROUP("Sun", "sun_");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "sun_intensity", PROPERTY_HINT_RANGE, "0,32,0.01,or_greater"), "set_sun_intensity", "get_sun_intensity");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "sun_disk_scale", PROPERTY_HINT_RANGE, "0,10,0.01,or_greater"), "set_sun_disk_scale", "get_sun_disk_scale");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_light_color"), "set_use_light_color", "get_use_light_color");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "sun_color", PROPERTY_HINT_COLOR_NO_ALPHA), "set_sun_color", "get_sun_color");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "sun_disk_energy", PROPERTY_HINT_RANGE, "0,1000,0.1,or_greater"), "set_sun_disk_energy", "get_sun_disk_energy");

	ADD_GROUP("Rendering", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "multi_scattering", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_multi_scattering", "get_multi_scattering");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "energy_multiplier", PROPERTY_HINT_RANGE, "0,128,0.01,or_greater"), "set_energy_multiplier", "get_energy_multiplier");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "view_samples", PROPERTY_HINT_RANGE, "4,64,1"), "set_view_samples", "get_view_samples");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "night_sky", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_class_static()), "set_night_sky", "get_night_sky");
}

AtmosphereSkyMaterial::AtmosphereSkyMaterial() {
	_set_material(RS::get_singleton()->material_create());
	_push_uniforms();
}

AtmosphereSkyMaterial::~AtmosphereSkyMaterial() {
}
