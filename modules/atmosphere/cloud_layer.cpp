/**************************************************************************/
/*  cloud_layer.cpp                                                       */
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

#include "cloud_layer.h"

#include "cloud_noise.h"

#include "core/config/engine.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "scene/3d/camera_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"

LocalVector<CloudLayer *> CloudLayer::layers;

// The same constants are in the sky shader (see AtmosphereSkyMaterial), so that sky and cloud shadows agree.
static const float SHAPE_LOW = 0.45f;
static const float SHAPE_HIGH = 0.95f;

static float _smoothstep(float p_a, float p_b, float p_x) {
	const float t = CLAMP((p_x - p_a) / (p_b - p_a), 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

void CloudLayer::install_updates() {
	SceneTree::add_idle_callback(&CloudLayer::_flush);
}

void CloudLayer::_flush() {
	if (layers.is_empty() || Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	const uint64_t now = OS::get_singleton()->get_ticks_usec();
	for (CloudLayer *layer : layers) {
		if (layer->users > 0) {
			layer->_tick(now);
		}
	}
}

void CloudLayer::_tick(uint64_t p_now) {
	if (last_tick == 0) {
		last_tick = p_now;
		last_push = p_now;
	}
	if (update_interval <= 0.0f) {
		last_tick = p_now;
		return;
	}
	const double since_push = double(p_now - last_push) / 1000000.0;
	if (since_push < update_interval) {
		return;
	}

	bool changed = false;
	if (wind_speed != 0.0f) {
		wind_distance += since_push * wind_speed / 1000.0;
		changed = true;
	}
	if (follow_camera) {
		SceneTree *tree = SceneTree::get_singleton();
		Camera3D *camera = tree && tree->get_root() ? tree->get_root()->get_camera_3d() : nullptr;
		if (camera) {
			const Vector3 position = camera->get_global_position();
			const Vector2 moved = Vector2(position.x - tracked_camera.x, position.z - tracked_camera.z);
			if (!camera_valid || moved.length() > CAMERA_STEP) {
				tracked_camera = position;
				camera_valid = true;
				changed = true;
			}
		}
	}
	last_tick = p_now;
	last_push = p_now;
	if (changed) {
		revision++;
		emit_signal(SNAME("runtime_changed"));
	}
}

void CloudLayer::advance(float p_seconds) {
	wind_distance += double(p_seconds) * wind_speed / 1000.0;
	revision++;
	emit_signal(SNAME("runtime_changed"));
}

Vector3 CloudLayer::_noise_offset() const {
	const Vector2 dir = wind_direction.length_squared() > 1e-8f ? wind_direction.normalized() : Vector2(1, 0);
	const double distance = wind_distance + double(time_offset) * wind_speed / 1000.0;
	// The noise is read at (position + offset), so a cloud that moves along the wind means an offset against it.
	return Vector3(
			float(-dir.x * distance) + tracked_camera.x / 1000.0f,
			0.0f,
			float(-dir.y * distance) + tracked_camera.z / 1000.0f);
}

Vector4 CloudLayer::get_shader_a() const {
	return Vector4(Math::lerp(coverage, 1.0f, weather_boost * 0.85f), density * (1.0f + weather_boost * 0.7f), base_altitude, thickness);
}

Vector4 CloudLayer::get_shader_b() const {
	return Vector4(scale, coverage_scale, detail, ambient * (1.0f - weather_boost * 0.45f));
}

static const int VIEW_STEPS[] = { 16, 24, 40, 64 };
static const int LIGHT_STEPS[] = { 3, 4, 5, 6 };

Vector4 CloudLayer::get_shader_c() const {
	return Vector4(silver, max_distance, VIEW_STEPS[quality], LIGHT_STEPS[quality]);
}

Vector4 CloudLayer::get_shader_offset() const {
	const Vector3 o = _noise_offset();
	return Vector4(o.x, o.y, o.z, 0.0f);
}

float CloudLayer::_density_at_frame(const Vector3 &p_frame, bool p_detail) const {
	const float r = p_frame.length();
	const float height = r - planet_radius - base_altitude;
	const float hn = height / MAX(thickness, 0.001f);
	if (hn <= 0.0f || hn >= 1.0f) {
		return 0.0f;
	}
	const float profile = _smoothstep(0.0f, 0.12f, hn) * (1.0f - _smoothstep(0.55f, 1.0f, hn));

	const Vector3 offset = _noise_offset();
	const float x = p_frame.x + offset.x;
	const float z = p_frame.z + offset.z;

	const Vector4 a = get_shader_a();
	const float coverage_value = CloudNoise::sample_coverage(Vector2(x, z) / coverage_scale);
	const float threshold = 1.0f - a.x * 1.25f;
	const float mask = CLAMP((coverage_value - threshold) / 0.25f, 0.0f, 1.0f);
	if (mask <= 0.0f) {
		return 0.0f;
	}

	const Vector3 uvw(x / scale, (height + offset.y) / scale, z / scale);
	const Vector4 s = CloudNoise::sample_shape(uvw);
	const float fbm = s.y * 0.625f + s.z * 0.25f + s.w * 0.125f;
	const float shape = CLAMP((s.x * 0.6f + fbm * 0.4f - SHAPE_LOW) / (SHAPE_HIGH - SHAPE_LOW), 0.0f, 1.0f);
	float d = CLAMP(shape - (1.0f - mask), 0.0f, 1.0f) * profile;
	if (p_detail && detail > 0.0f) {
		const Vector4 h = CloudNoise::sample_shape(uvw * 3.7f + Vector3(0.31f, 0.17f, 0.53f));
		const float erosion = h.y * 0.5f + h.z * 0.3f + h.w * 0.2f;
		d = CLAMP(d - detail * 0.4f * (1.0f - erosion) * (1.0f - d), 0.0f, 1.0f);
	}
	return CLAMP(d * 2.0f, 0.0f, 1.0f);
}

bool CloudLayer::_shell_range(const Vector3 &p_origin, const Vector3 &p_dir, float &r_from, float &r_to) const {
	const float rb = planet_radius + base_altitude;
	const float rt = rb + thickness;
	const float r0 = p_origin.length();
	const float b = p_origin.dot(p_dir);
	// A ray that hits the ground never reaches the clouds in front of it.
	if (b < 0.0f && b * b - (r0 * r0 - planet_radius * planet_radius) >= 0.0f) {
		return false;
	}
	const float dt = b * b - (r0 * r0 - rt * rt);
	if (dt <= 0.0f || r0 >= rt) {
		return false;
	}
	const float db = b * b - (r0 * r0 - rb * rb);
	if (r0 < rb) {
		r_from = -b + Math::sqrt(db);
		r_to = -b + Math::sqrt(dt);
	} else {
		r_from = 0.0f;
		r_to = -b + Math::sqrt(dt);
		if (db > 0.0f && b < 0.0f) {
			r_to = -b - Math::sqrt(db);
		}
	}
	r_from = MAX(r_from, 0.0f);
	return r_to > r_from;
}

float CloudLayer::get_density_at(const Vector3 &p_position) const {
	const Vector3 frame((p_position.x - tracked_camera.x) / 1000.0f, planet_radius + p_position.y / 1000.0f, (p_position.z - tracked_camera.z) / 1000.0f);
	return _density_at_frame(frame, true);
}

float CloudLayer::get_optical_depth(const Vector3 &p_from, const Vector3 &p_direction, int p_steps) const {
	const Vector3 dir = p_direction.normalized();
	const Vector3 origin((p_from.x - tracked_camera.x) / 1000.0f, planet_radius + p_from.y / 1000.0f, (p_from.z - tracked_camera.z) / 1000.0f);
	float from = 0.0f;
	float to = 0.0f;
	if (!_shell_range(origin, dir, from, to)) {
		return 0.0f;
	}
	to = MIN(to, from + max_distance);
	const int steps = CLAMP(p_steps, 1, MAX_MARCH_STEPS); // Scripts can pass any value, keep the march bounded.
	const float ds = (to - from) / float(steps);
	float depth = 0.0f;
	for (int i = 0; i < steps; i++) {
		depth += _density_at_frame(origin + dir * (from + (float(i) + 0.5f) * ds), false);
	}
	return depth * ds * EXTINCTION * get_shader_a().y;
}

float CloudLayer::get_light_transmittance(const Vector3 &p_position, const Vector3 &p_direction_to_light, int p_steps) const {
	return Math::exp(-get_optical_depth(p_position, p_direction_to_light, p_steps));
}

float CloudLayer::get_cover_in_direction(const Vector3 &p_direction, int p_steps) const {
	const Vector3 dir = p_direction.normalized();
	const Vector3 origin(0.0f, planet_radius + observer_altitude * 0.001f, 0.0f);
	float from = 0.0f;
	float to = 0.0f;
	if (!_shell_range(origin, dir, from, to)) {
		return 0.0f;
	}
	to = MIN(to, from + max_distance);
	const int steps = CLAMP(p_steps, 1, MAX_MARCH_STEPS); // Scripts can pass any value, keep the march bounded.
	const float ds = (to - from) / float(steps);
	float depth = 0.0f;
	for (int i = 0; i < steps; i++) {
		depth += _density_at_frame(origin + dir * (from + (float(i) + 0.5f) * ds), false);
	}
	return 1.0f - Math::exp(-depth * ds * EXTINCTION * get_shader_a().y);
}

#define CLOUD_SETTER(m_name, m_type, m_member, m_expr) \
	void CloudLayer::set_##m_name(m_type p_value) { \
		m_member = m_expr; \
		revision++; \
		emit_changed(); \
	}

CLOUD_SETTER(coverage, float, coverage, CLAMP(p_value, 0.0f, 1.0f))
CLOUD_SETTER(density, float, density, MAX(p_value, 0.0f))
CLOUD_SETTER(base_altitude, float, base_altitude, MAX(p_value, 0.0f))
CLOUD_SETTER(thickness, float, thickness, MAX(p_value, 0.05f))
CLOUD_SETTER(scale, float, scale, MAX(p_value, 0.1f))
CLOUD_SETTER(coverage_scale, float, coverage_scale, MAX(p_value, 0.5f))
CLOUD_SETTER(detail, float, detail, CLAMP(p_value, 0.0f, 1.0f))
CLOUD_SETTER(wind_direction, const Vector2 &, wind_direction, p_value)
CLOUD_SETTER(wind_speed, float, wind_speed, p_value)
CLOUD_SETTER(ambient, float, ambient, MAX(p_value, 0.0f))
CLOUD_SETTER(silver, float, silver, CLAMP(p_value, 0.0f, 1.0f))
CLOUD_SETTER(quality, Quality, quality, CLAMP(p_value, QUALITY_LOW, QUALITY_ULTRA))
CLOUD_SETTER(weather_boost, float, weather_boost, CLAMP(p_value, 0.0f, 1.0f))
CLOUD_SETTER(time_offset, float, time_offset, p_value)
CLOUD_SETTER(update_interval, float, update_interval, MAX(p_value, 0.0f))
CLOUD_SETTER(max_distance, float, max_distance, MAX(p_value, 1.0f))
CLOUD_SETTER(follow_camera, bool, follow_camera, p_value)

void CloudLayer::set_planet(float p_radius_km, float p_observer_altitude_m) {
	planet_radius = p_radius_km;
	observer_altitude = p_observer_altitude_m;
}

void CloudLayer::add_user() {
	users++;
}

void CloudLayer::remove_user() {
	users = MAX(users - 1, 0);
}

void CloudLayer::_bind_methods() {
#define BIND_CLOUD(m_name) \
	ClassDB::bind_method(D_METHOD("set_" #m_name, #m_name), &CloudLayer::set_##m_name); \
	ClassDB::bind_method(D_METHOD("get_" #m_name), &CloudLayer::get_##m_name);

	BIND_CLOUD(coverage)
	BIND_CLOUD(density)
	BIND_CLOUD(base_altitude)
	BIND_CLOUD(thickness)
	BIND_CLOUD(scale)
	BIND_CLOUD(coverage_scale)
	BIND_CLOUD(detail)
	BIND_CLOUD(wind_direction)
	BIND_CLOUD(wind_speed)
	BIND_CLOUD(ambient)
	BIND_CLOUD(silver)
	BIND_CLOUD(quality)
	BIND_CLOUD(weather_boost)
	BIND_CLOUD(time_offset)
	BIND_CLOUD(update_interval)
	BIND_CLOUD(max_distance)
	BIND_CLOUD(follow_camera)

	ClassDB::bind_method(D_METHOD("advance", "seconds"), &CloudLayer::advance);
	ClassDB::bind_method(D_METHOD("get_density_at", "position"), &CloudLayer::get_density_at);
	ClassDB::bind_method(D_METHOD("get_optical_depth", "from", "direction", "steps"), &CloudLayer::get_optical_depth, DEFVAL(12));
	ClassDB::bind_method(D_METHOD("get_light_transmittance", "position", "direction_to_light", "steps"), &CloudLayer::get_light_transmittance, DEFVAL(10));
	ClassDB::bind_method(D_METHOD("get_cover_in_direction", "direction", "steps"), &CloudLayer::get_cover_in_direction, DEFVAL(24));

	ADD_SIGNAL(MethodInfo("runtime_changed"));

	ADD_GROUP("Shape", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "coverage", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_coverage", "get_coverage");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "density", PROPERTY_HINT_RANGE, "0,4,0.01,or_greater"), "set_density", "get_density");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "detail", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_detail", "get_detail");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "base_altitude", PROPERTY_HINT_RANGE, "0,20,0.01,or_greater,suffix:km"), "set_base_altitude", "get_base_altitude");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "thickness", PROPERTY_HINT_RANGE, "0.1,10,0.01,or_greater,suffix:km"), "set_thickness", "get_thickness");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "scale", PROPERTY_HINT_RANGE, "0.5,50,0.1,or_greater,suffix:km"), "set_scale", "get_scale");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "coverage_scale", PROPERTY_HINT_RANGE, "2,400,0.5,or_greater,suffix:km"), "set_coverage_scale", "get_coverage_scale");

	ADD_GROUP("Light", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "ambient", PROPERTY_HINT_RANGE, "0,4,0.01,or_greater"), "set_ambient", "get_ambient");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "silver", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_silver", "get_silver");

	ADD_GROUP("Wind", "");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "wind_direction"), "set_wind_direction", "get_wind_direction");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wind_speed", PROPERTY_HINT_RANGE, "-200,200,0.1,or_less,or_greater,suffix:m/s"), "set_wind_speed", "get_wind_speed");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "time_offset", PROPERTY_HINT_NONE, "suffix:s"), "set_time_offset", "get_time_offset");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "update_interval", PROPERTY_HINT_RANGE, "0,5,0.01,or_greater,suffix:s"), "set_update_interval", "get_update_interval");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "follow_camera"), "set_follow_camera", "get_follow_camera");

	ADD_GROUP("Rendering", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "quality", PROPERTY_HINT_ENUM, "Low,Medium,High,Ultra"), "set_quality", "get_quality");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_distance", PROPERTY_HINT_RANGE, "5,300,1,or_greater,suffix:km"), "set_max_distance", "get_max_distance");

	ADD_GROUP("Weather", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "weather_boost", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_weather_boost", "get_weather_boost");

	BIND_ENUM_CONSTANT(QUALITY_LOW);
	BIND_ENUM_CONSTANT(QUALITY_MEDIUM);
	BIND_ENUM_CONSTANT(QUALITY_HIGH);
	BIND_ENUM_CONSTANT(QUALITY_ULTRA);
}

CloudLayer::CloudLayer() {
	layers.push_back(this);
}

CloudLayer::~CloudLayer() {
	const int64_t index = layers.find(this);
	if (index >= 0) {
		layers.remove_at_unordered(index);
	}
}
