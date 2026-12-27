/**************************************************************************/
/*  cloud_layer.h                                                         */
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

#include "core/math/vector3.h"
#include "core/math/vector4.h"
#include "core/templates/local_vector.h"
#include "scene/resources/image_texture.h"

// A layer of clouds for AtmosphereSkyMaterial: where it is, how thick it is, how much of the sky it covers, how fast
// the wind moves it and how much work the sky shader may spend on it.
//
// The layer only holds the settings and the wind. The sky shader draws the clouds. The same cloud shape can also be
// asked for on the CPU (density, how much light gets through), which cloud shadows and scripts use.
class CloudLayer : public Resource {
	GDCLASS(CloudLayer, Resource);

public:
	enum Quality {
		QUALITY_LOW, // Quarter of the sky pixels, few steps, no detail.
		QUALITY_MEDIUM, // Half resolution, with detail.
		QUALITY_HIGH, // Half resolution, more steps.
		QUALITY_ULTRA, // Full resolution, most steps.
	};

private:
	float coverage = 0.5f;
	float density = 1.0f;
	float base_altitude = 1.5f; // km.
	float thickness = 2.5f; // km.
	float scale = 6.0f; // km. Size of one cloud puff.
	float coverage_scale = 40.0f; // km. Size of the pattern of clear and cloudy areas.
	float detail = 0.5f;
	Vector2 wind_direction = Vector2(1, 0);
	float wind_speed = 8.0f; // m/s.
	float ambient = 1.0f;
	float silver = 0.6f;
	Quality quality = QUALITY_MEDIUM;
	float weather_boost = 0.0f;
	float time_offset = 0.0f; // s.
	float update_interval = 0.1f; // s. 0 stops the wind and the camera from moving the clouds.
	float max_distance = 60.0f; // km.
	bool follow_camera = true;

	// What the layer knows of the sky it is used in (the sky material sets it).
	float planet_radius = 6360.0f; // km.
	float observer_altitude = 10.0f; // m.

	// Runtime state, not saved.
	int users = 0;
	double wind_distance = 0.0; // km moved by the wind so far.
	uint64_t last_tick = 0;
	uint64_t last_push = 0;
	Vector3 tracked_camera; // m, in steps of CAMERA_STEP.
	bool camera_valid = false;

	static LocalVector<CloudLayer *> layers;
	static void _flush();

	void _tick(uint64_t p_now);
	Vector3 _noise_offset() const;
	float _density_at_frame(const Vector3 &p_frame, bool p_detail) const;
	bool _shell_range(const Vector3 &p_origin, const Vector3 &p_dir, float &r_from, float &r_to) const;

protected:
	static void _bind_methods();

public:
	static constexpr float CAMERA_STEP = 20.0f; // m the camera has to move before the clouds follow.
	static constexpr float EXTINCTION = 20.0f; // 1/km for density 1.
	static constexpr int MAX_MARCH_STEPS = 4096;

	void set_coverage(float p_coverage);
	float get_coverage() const { return coverage; }
	void set_density(float p_density);
	float get_density() const { return density; }
	void set_base_altitude(float p_km);
	float get_base_altitude() const { return base_altitude; }
	void set_thickness(float p_km);
	float get_thickness() const { return thickness; }
	void set_scale(float p_km);
	float get_scale() const { return scale; }
	void set_coverage_scale(float p_km);
	float get_coverage_scale() const { return coverage_scale; }
	void set_detail(float p_detail);
	float get_detail() const { return detail; }
	void set_wind_direction(const Vector2 &p_direction);
	Vector2 get_wind_direction() const { return wind_direction; }
	void set_wind_speed(float p_speed);
	float get_wind_speed() const { return wind_speed; }
	void set_ambient(float p_ambient);
	float get_ambient() const { return ambient; }
	void set_silver(float p_silver);
	float get_silver() const { return silver; }
	void set_quality(Quality p_quality);
	Quality get_quality() const { return quality; }
	void set_weather_boost(float p_boost);
	float get_weather_boost() const { return weather_boost; }
	void set_time_offset(float p_seconds);
	float get_time_offset() const { return time_offset; }
	void set_update_interval(float p_seconds);
	float get_update_interval() const { return update_interval; }
	void set_max_distance(float p_km);
	float get_max_distance() const { return max_distance; }
	void set_follow_camera(bool p_follow);
	bool get_follow_camera() const { return follow_camera; }

	// The sky material tells the layer how big the planet is, and counts the materials that draw it (only those
	// layers move with the wind).
	void set_planet(float p_radius_km, float p_observer_altitude_m);
	void add_user();
	void remove_user();

	// Values for the sky shader.
	Vector4 get_shader_a() const; // coverage, density, base altitude, thickness.
	Vector4 get_shader_b() const; // scale, coverage scale, detail, ambient.
	Vector4 get_shader_c() const; // silver, max distance, view steps, light steps.
	Vector4 get_shader_offset() const; // noise offset in km.
	bool uses_half_resolution() const { return quality != QUALITY_ULTRA; }

	// Moves the clouds to the wind and the camera as of now (done every frame for layers in use; for scripts and tests).
	void advance(float p_seconds);

	// On the CPU, positions in meters of the world (the ground is at y = 0).
	float get_density_at(const Vector3 &p_position) const;
	// Optical depth of the clouds on the way from a point along a direction; the light that gets through is exp(-depth).
	float get_optical_depth(const Vector3 &p_from, const Vector3 &p_direction, int p_steps = 12) const;
	// Share of the sunlight (0..1) that reaches a point on the ground, 1 means the sun is not covered.
	float get_light_transmittance(const Vector3 &p_position, const Vector3 &p_direction_to_light, int p_steps = 10) const;
	// Share of the sky (0..1) the clouds cover as seen from the camera in a direction.
	float get_cover_in_direction(const Vector3 &p_direction, int p_steps = 24) const;

	// Where the clouds are right now, in meters of the world (x and z of the point that sits above the camera).
	Vector3 get_tracked_camera() const { return tracked_camera; }
	uint32_t get_revision() const { return revision; }

	static void install_updates();

	CloudLayer();
	~CloudLayer();

private:
	uint32_t revision = 0;
};

VARIANT_ENUM_CAST(CloudLayer::Quality);
