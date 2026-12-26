/**************************************************************************/
/*  audio_occlusion_3d.cpp                                                */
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

#include "audio_occlusion_3d.h"

#include "audio_occlusion_budget.h"

#include "core/config/engine.h"
#include "core/object/class_db.h"
#include "core/os/time.h"
#include "scene/3d/audio_stream_player_3d.h"
#include "scene/main/viewport.h"
#include "scene/resources/3d/world_3d.h"
#include "servers/physics_3d/physics_server_3d.h"

float AudioOcclusion3D::_count_walls(const Vector3 &p_from, const Vector3 &p_to, int &r_queries) const {
	AudioStreamPlayer3D *source_player = get_player();
	if (!source_player) {
		return 0.0f;
	}
	Ref<World3D> world = source_player->get_world_3d();
	if (world.is_null()) {
		return 0.0f;
	}
	PhysicsDirectSpaceState3D *space_state = PhysicsServer3D::get_singleton()->space_get_direct_state(world->get_space());
	if (!space_state) {
		return 0.0f;
	}

	Vector3 start = p_from;
	int walls = 0;
	for (int i = 0; i < max_walls; i++) {
		PS3DT::RayParameters params;
		params.from = start;
		params.to = p_to;
		params.collision_mask = collision_mask;
		params.collide_with_bodies = true;
		params.collide_with_areas = false;
		PS3DT::RayResult result;
		r_queries++;
		if (!space_state->intersect_ray(params, result)) {
			break;
		}
		if (result.position.distance_to(p_to) < source_clearance) {
			break; // The surface the sound sits on does not count.
		}
		walls++;
		// Continue just behind the wall.
		const Vector3 direction = (p_to - p_from).normalized();
		start = result.position + direction * 0.02f;
		if (start.distance_squared_to(p_to) < 1e-4f) {
			break;
		}
	}
	return walls;
}

void AudioOcclusion3D::modify(uint64_t p_listener_id, const Vector3 &p_listener_origin, const Vector3 &p_source_position, Adjustment &r_adjustment) {
	if (!enabled) {
		return;
	}
	AudioStreamPlayer3D *source_player = get_player();
	if (!source_player) {
		return;
	}
	// Out of range: nothing to hear, no rays.
	const float max_distance = source_player->get_max_distance();
	if (max_distance > 0.0f && p_listener_origin.distance_to(p_source_position) > max_distance) {
		return;
	}

	if (listener_states.size() > 8 && !listener_states.has(p_listener_id)) {
		listener_states.clear();
	}
	ListenerState &state = listener_states[p_listener_id];
	const uint64_t now_frame = Engine::get_singleton()->get_physics_frames();
	const uint64_t now = Time::get_singleton()->get_ticks_usec();

	if (!state.valid || now_frame >= state.next_update_frame) {
		const int rays = MAX(1, ray_count);
		const int queries_estimate = rays * 2;
		if (AudioOcclusionBudget::try_use(queries_estimate, state.valid)) {
			const Vector3 axis = (p_source_position - p_listener_origin);
			const Vector3 direction = axis.length_squared() > CMP_EPSILON ? axis.normalized() : Vector3(0, 0, -1);
			// Two directions across the ray to place the extra rays around the sound.
			Vector3 side = direction.cross(Vector3(0, 1, 0));
			if (side.length_squared() < 1e-4f) {
				side = Vector3(1, 0, 0);
			}
			side.normalize();
			const Vector3 up = side.cross(direction).normalized();

			float sum = 0.0f;
			int queries = 0;
			for (int i = 0; i < rays; i++) {
				Vector3 target = p_source_position;
				if (rays > 1) {
					// The first ray goes to the point itself, the others to a ring around it.
					if (i > 0) {
						const float angle = Math::TAU * (i - 1) / (rays - 1);
						target += (side * Math::cos(angle) + up * Math::sin(angle)) * ray_spread;
					}
				}
				sum += _count_walls(p_listener_origin, target, queries);
			}
			state.target = sum / rays;
			state.next_update_frame = now_frame + AudioOcclusionBudget::get_update_interval(queries_estimate);
			if (!state.valid) {
				state.current = state.target;
			}
			state.valid = true;
		} else if (!state.valid) {
			return; // Nothing known yet and no budget: not occluded for now.
		}
	}

	const float dt = state.last_usec ? (now - state.last_usec) / 1000000.0f : 0.0f;
	state.last_usec = now;
	if (smoothing <= 0.0f || dt > 0.5f) {
		state.current = state.target;
	} else {
		state.current += (state.target - state.current) * (1.0f - Math::exp(-dt / smoothing));
	}

	r_adjustment.volume_db += state.current * volume_per_wall_db;
	r_adjustment.filter_db += state.current * filter_per_wall_db;
}

float AudioOcclusion3D::get_wall_count() const {
	for (const KeyValue<uint64_t, ListenerState> &kv : listener_states) {
		return kv.value.current;
	}
	return 0.0f;
}

void AudioOcclusion3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			AudioOcclusionBudget::register_node();
		} break;
		case NOTIFICATION_EXIT_TREE: {
			AudioOcclusionBudget::unregister_node();
			listener_states.clear();
		} break;
	}
}

void AudioOcclusion3D::set_enabled(bool p_enabled) {
	enabled = p_enabled;
	if (!enabled) {
		listener_states.clear();
	}
}

bool AudioOcclusion3D::is_enabled() const {
	return enabled;
}

void AudioOcclusion3D::set_collision_mask(uint32_t p_mask) {
	collision_mask = p_mask;
}

uint32_t AudioOcclusion3D::get_collision_mask() const {
	return collision_mask;
}

void AudioOcclusion3D::set_volume_per_wall_db(float p_db) {
	volume_per_wall_db = MIN(p_db, 0.0f);
}

float AudioOcclusion3D::get_volume_per_wall_db() const {
	return volume_per_wall_db;
}

void AudioOcclusion3D::set_filter_per_wall_db(float p_db) {
	filter_per_wall_db = MIN(p_db, 0.0f);
}

float AudioOcclusion3D::get_filter_per_wall_db() const {
	return filter_per_wall_db;
}

void AudioOcclusion3D::set_max_walls(int p_walls) {
	max_walls = CLAMP(p_walls, 1, 8);
}

int AudioOcclusion3D::get_max_walls() const {
	return max_walls;
}

void AudioOcclusion3D::set_ray_count(int p_count) {
	ray_count = CLAMP(p_count, 1, 9);
}

int AudioOcclusion3D::get_ray_count() const {
	return ray_count;
}

void AudioOcclusion3D::set_ray_spread(float p_meters) {
	ray_spread = MAX(p_meters, 0.0f);
}

float AudioOcclusion3D::get_ray_spread() const {
	return ray_spread;
}

void AudioOcclusion3D::set_source_clearance(float p_meters) {
	source_clearance = MAX(p_meters, 0.0f);
}

float AudioOcclusion3D::get_source_clearance() const {
	return source_clearance;
}

void AudioOcclusion3D::set_smoothing(float p_seconds) {
	smoothing = MAX(p_seconds, 0.0f);
}

float AudioOcclusion3D::get_smoothing() const {
	return smoothing;
}

void AudioOcclusion3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_enabled", "enabled"), &AudioOcclusion3D::set_enabled);
	ClassDB::bind_method(D_METHOD("is_enabled"), &AudioOcclusion3D::is_enabled);
	ClassDB::bind_method(D_METHOD("set_collision_mask", "mask"), &AudioOcclusion3D::set_collision_mask);
	ClassDB::bind_method(D_METHOD("get_collision_mask"), &AudioOcclusion3D::get_collision_mask);
	ClassDB::bind_method(D_METHOD("set_volume_per_wall_db", "db"), &AudioOcclusion3D::set_volume_per_wall_db);
	ClassDB::bind_method(D_METHOD("get_volume_per_wall_db"), &AudioOcclusion3D::get_volume_per_wall_db);
	ClassDB::bind_method(D_METHOD("set_filter_per_wall_db", "db"), &AudioOcclusion3D::set_filter_per_wall_db);
	ClassDB::bind_method(D_METHOD("get_filter_per_wall_db"), &AudioOcclusion3D::get_filter_per_wall_db);
	ClassDB::bind_method(D_METHOD("set_max_walls", "walls"), &AudioOcclusion3D::set_max_walls);
	ClassDB::bind_method(D_METHOD("get_max_walls"), &AudioOcclusion3D::get_max_walls);
	ClassDB::bind_method(D_METHOD("set_ray_count", "count"), &AudioOcclusion3D::set_ray_count);
	ClassDB::bind_method(D_METHOD("get_ray_count"), &AudioOcclusion3D::get_ray_count);
	ClassDB::bind_method(D_METHOD("set_ray_spread", "meters"), &AudioOcclusion3D::set_ray_spread);
	ClassDB::bind_method(D_METHOD("get_ray_spread"), &AudioOcclusion3D::get_ray_spread);
	ClassDB::bind_method(D_METHOD("set_source_clearance", "meters"), &AudioOcclusion3D::set_source_clearance);
	ClassDB::bind_method(D_METHOD("get_source_clearance"), &AudioOcclusion3D::get_source_clearance);
	ClassDB::bind_method(D_METHOD("set_smoothing", "seconds"), &AudioOcclusion3D::set_smoothing);
	ClassDB::bind_method(D_METHOD("get_smoothing"), &AudioOcclusion3D::get_smoothing);
	ClassDB::bind_method(D_METHOD("get_wall_count"), &AudioOcclusion3D::get_wall_count);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_mask", PROPERTY_HINT_LAYERS_3D_PHYSICS), "set_collision_mask", "get_collision_mask");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "volume_per_wall_db", PROPERTY_HINT_RANGE, "-80,0,0.1,suffix:dB"), "set_volume_per_wall_db", "get_volume_per_wall_db");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "filter_per_wall_db", PROPERTY_HINT_RANGE, "-80,0,0.1,suffix:dB"), "set_filter_per_wall_db", "get_filter_per_wall_db");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_walls", PROPERTY_HINT_RANGE, "1,8,1"), "set_max_walls", "get_max_walls");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "ray_count", PROPERTY_HINT_RANGE, "1,9,1"), "set_ray_count", "get_ray_count");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "ray_spread", PROPERTY_HINT_RANGE, "0,10,0.01,or_greater,suffix:m"), "set_ray_spread", "get_ray_spread");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "source_clearance", PROPERTY_HINT_RANGE, "0,5,0.01,or_greater,suffix:m"), "set_source_clearance", "get_source_clearance");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "smoothing", PROPERTY_HINT_RANGE, "0,2,0.01,or_greater,suffix:s"), "set_smoothing", "get_smoothing");
}

AudioOcclusion3D::AudioOcclusion3D() {
}
