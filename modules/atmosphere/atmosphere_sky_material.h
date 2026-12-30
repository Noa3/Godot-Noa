/**************************************************************************/
/*  atmosphere_sky_material.h                                             */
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

#pragma once

#include "atmosphere_model.h"
#include "cloud_layer.h"

#include "core/os/mutex.h"
#include "scene/3d/light_3d.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/material.h"

// A sky material that draws a physically based atmosphere with multiple scattering.
//
// The sky shader marches a few steps through the air and reads two small lookup tables (how much light
// reaches a point from the sun, and how much light multiple scattering adds). The tables are computed on the
// CPU when a setting changes. The shader is a normal sky shader, so it works in Forward+, Mobile and
// Compatibility, and the result lands in the sky's radiance map like any other sky.
class AtmosphereSkyMaterial : public Material {
	GDCLASS(AtmosphereSkyMaterial, Material);

	static Mutex shader_mutex;
	// 0: no clouds, 1: clouds at full resolution, 2: clouds in a half resolution buffer.
	static RID shader_cache[3];

	static int _variant_for(bool p_clouds, bool p_half_resolution);
	static RID _get_shader(int p_variant);
	int _current_variant() const;

	float planet_radius = 6360.0f; // km.
	float atmosphere_height = 100.0f; // km.
	float observer_altitude = 10.0f; // m.
	Color ground_albedo = Color(0.3, 0.3, 0.3);

	Color rayleigh_color = Color(0.1753f, 0.4096f, 1.0f);
	float rayleigh_density = 0.0331f; // 1/km at sea level for the strongest colour channel.
	float rayleigh_scale_height = 8.0f; // km.

	float mie_scattering = 0.003996f;
	float mie_absorption = 0.000444f;
	float mie_anisotropy = 0.8f;
	float mie_scale_height = 1.2f; // km.

	float ozone_amount = 1.0f;

	float sun_intensity = 1.0f;
	float sun_disk_scale = 1.0f;
	float sun_disk_energy = 30.0f;
	bool use_light_color = true;
	Color sun_color = Color(1, 1, 1);
	float multi_scattering = 1.0f;
	float energy_multiplier = 1.0f;
	int view_samples = 24;
	Ref<Texture2D> night_sky;
	Ref<CloudLayer> clouds;

	// Lookup tables.
	Ref<ImageTexture> transmittance_texture;
	Ref<ImageTexture> multi_scattering_texture;
	AtmosphereModel::LUT transmittance_lut;
	AtmosphereModel::LUT multi_scattering_lut;
	AtmosphereModel model;
	bool luts_dirty = true;
	bool luts_update_queued = false;

	int shader_variant = -1;

	void _push_uniforms();
	void _queue_lut_update();
	void _update_luts();
	void _update_model();
	void _set_param(const StringName &p_name, const Variant &p_value);
	void _push_cloud_uniforms();
	void _clouds_changed();
	void _clouds_moved();

protected:
	static void _bind_methods();

public:
	void set_planet_radius(float p_km);
	float get_planet_radius() const { return planet_radius; }
	void set_atmosphere_height(float p_km);
	float get_atmosphere_height() const { return atmosphere_height; }
	void set_observer_altitude(float p_meters);
	float get_observer_altitude() const { return observer_altitude; }
	void set_ground_albedo(const Color &p_color);
	Color get_ground_albedo() const { return ground_albedo; }

	void set_rayleigh_color(const Color &p_color);
	Color get_rayleigh_color() const { return rayleigh_color; }
	void set_rayleigh_density(float p_density);
	float get_rayleigh_density() const { return rayleigh_density; }
	void set_rayleigh_scale_height(float p_km);
	float get_rayleigh_scale_height() const { return rayleigh_scale_height; }

	void set_mie_scattering(float p_value);
	float get_mie_scattering() const { return mie_scattering; }
	void set_mie_absorption(float p_value);
	float get_mie_absorption() const { return mie_absorption; }
	void set_mie_anisotropy(float p_value);
	float get_mie_anisotropy() const { return mie_anisotropy; }
	void set_mie_scale_height(float p_km);
	float get_mie_scale_height() const { return mie_scale_height; }

	void set_ozone_amount(float p_amount);
	float get_ozone_amount() const { return ozone_amount; }

	void set_sun_intensity(float p_value);
	float get_sun_intensity() const { return sun_intensity; }
	void set_sun_disk_scale(float p_value);
	float get_sun_disk_scale() const { return sun_disk_scale; }
	void set_sun_disk_energy(float p_value);
	float get_sun_disk_energy() const { return sun_disk_energy; }
	void set_use_light_color(bool p_enabled);
	bool get_use_light_color() const { return use_light_color; }
	void set_sun_color(const Color &p_color);
	Color get_sun_color() const { return sun_color; }
	void set_multi_scattering(float p_value);
	float get_multi_scattering() const { return multi_scattering; }
	void set_energy_multiplier(float p_value);
	float get_energy_multiplier() const { return energy_multiplier; }
	void set_view_samples(int p_samples);
	int get_view_samples() const { return view_samples; }
	void set_night_sky(const Ref<Texture2D> &p_texture);
	Ref<Texture2D> get_night_sky() const { return night_sky; }
	// Clouds over the sky. Without a layer there are none, and the sky costs what it always did.
	void set_clouds(const Ref<CloudLayer> &p_clouds);
	Ref<CloudLayer> get_clouds() const { return clouds; }

	// For scripts: the colour of direct sunlight after the air has taken its share, and the sky colour in a direction.
	Color get_sun_transmittance(const Vector3 &p_sun_direction);
	Color get_sky_color(const Vector3 &p_direction, const Vector3 &p_sun_direction);
	// Sets the colour and energy of a sun light to what is left of the sunlight at the ground.
	void apply_to_light(DirectionalLight3D *p_light, float p_base_energy = 1.0f);

	virtual Shader::Mode get_shader_mode() const override;
	virtual RID get_shader_rid() const override;
	virtual RID get_rid() const override;

	static void cleanup_shader();

	AtmosphereSkyMaterial();
	~AtmosphereSkyMaterial();
};
