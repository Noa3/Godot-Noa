/**************************************************************************/
/*  audio_shape_player_3d.cpp                                             */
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

#include "audio_shape_player_3d.h"

#include "core/object/class_db.h"
#include "core/os/time.h"
#include "scene/3d/path_3d.h"
#include "scene/resources/curve.h"

#ifndef PHYSICS_3D_DISABLED
#include "scene/3d/physics/area_3d.h"
#include "servers/physics_3d/physics_server_3d.h"
#endif // PHYSICS_3D_DISABLED

Path3D *AudioShapePlayer3D::_get_path_node() const {
	if (path.is_empty() || !is_inside_tree()) {
		return nullptr;
	}
	return Object::cast_to<Path3D>(get_node_or_null(path));
}

#ifndef PHYSICS_3D_DISABLED
Area3D *AudioShapePlayer3D::_get_area_node() const {
	if (area.is_empty() || !is_inside_tree()) {
		return nullptr;
	}
	return Object::cast_to<Area3D>(get_node_or_null(area));
}
#endif // PHYSICS_3D_DISABLED

// Default for the size the source seems to have when the listener is next to it: the narrowest part of a volume,
// or a typical width for a line (a stream or a road).
float AudioShapePlayer3D::_get_auto_spread_radius() const {
	switch (source_shape) {
		case SHAPE_PATH:
			return 2.0f;
		case SHAPE_BOX:
			return MAX(0.01f, MIN(size.x, MIN(size.y, size.z)) * 0.5f);
		case SHAPE_SPHERE:
		case SHAPE_CAPSULE:
			return MAX(0.01f, radius);
		case SHAPE_AREA:
			return 3.0f;
	}
	return 2.0f;
}

bool AudioShapePlayer3D::get_nearest_point(const Vector3 &p_global_point, Vector3 &r_point, bool &r_inside) const {
	r_inside = false;
	switch (source_shape) {
		case SHAPE_PATH: {
			Path3D *path_node = _get_path_node();
			if (!path_node) {
				return false;
			}
			Ref<Curve3D> curve = path_node->get_curve();
			if (curve.is_null() || curve->get_point_count() < 2) {
				return false;
			}
			const Transform3D xform = path_node->get_global_transform();
			r_point = xform.xform(curve->get_closest_point(xform.affine_inverse().xform(p_global_point)));
			return true;
		}
		case SHAPE_BOX: {
			const Transform3D xform = get_global_transform();
			const Vector3 local = xform.affine_inverse().xform(p_global_point);
			const Vector3 half = size.abs() * 0.5f;
			const Vector3 clamped = local.clamp(-half, half);
			r_inside = clamped.is_equal_approx(local);
			r_point = xform.xform(clamped);
			return true;
		}
		case SHAPE_SPHERE: {
			const Transform3D xform = get_global_transform();
			const Vector3 local = xform.affine_inverse().xform(p_global_point);
			const float r = MAX(radius, 0.0f);
			const float length = local.length();
			r_inside = length <= r;
			r_point = xform.xform(r_inside ? local : local * (r / length));
			return true;
		}
		case SHAPE_CAPSULE: {
			const Transform3D xform = get_global_transform();
			const Vector3 local = xform.affine_inverse().xform(p_global_point);
			const float r = MAX(radius, 0.0f);
			const float half_segment = MAX(height * 0.5f - r, 0.0f);
			const Vector3 on_axis(0, CLAMP(local.y, -half_segment, half_segment), 0);
			const Vector3 offset = local - on_axis;
			const float length = offset.length();
			r_inside = length <= r;
			r_point = xform.xform(r_inside ? local : on_axis + offset * (r / length));
			return true;
		}
		case SHAPE_AREA: {
#ifndef PHYSICS_3D_DISABLED
			Area3D *area_node = _get_area_node();
			if (!area_node || !area_node->is_inside_tree()) {
				return false;
			}
			Ref<World3D> world_3d = get_world_3d();
			if (world_3d.is_null()) {
				return false;
			}
			PhysicsDirectSpaceState3D *space_state = PhysicsServer3D::get_singleton()->space_get_direct_state(world_3d->get_space());
			if (!space_state) {
				return false;
			}
			// Inside the area this is the point itself.
			r_point = space_state->get_closest_point_to_object_volume(area_node->get_rid(), p_global_point);
			r_inside = r_point.distance_squared_to(p_global_point) < 1e-8f;
			return true;
#else
			return false;
#endif // PHYSICS_3D_DISABLED
		}
	}
	return false;
}

Vector3 AudioShapePlayer3D::_get_nearest_point_bind(const Vector3 &p_global_point) const {
	Vector3 point;
	bool inside = false;
	if (!get_nearest_point(p_global_point, point, inside)) {
		return get_global_position();
	}
	return point;
}

// Turns a direction a part of the way towards another one, along the shortest arc. Two opposite directions (the nearest
// point jumps from the left arm to the right arm of a path) sweep through the front or the back, around the vertical axis.
static Vector3 _rotate_towards(const Vector3 &p_from, const Vector3 &p_to, float p_fraction) {
	const float cos_angle = CLAMP(p_from.dot(p_to), -1.0f, 1.0f);
	const float angle = Math::acos(cos_angle);
	if (angle < 1e-4f) {
		return p_to;
	}
	Vector3 axis = p_from.cross(p_to);
	if (axis.length_squared() < 1e-6f) {
		axis = Math::abs(p_from.y) < 0.99f ? Vector3(0, 1, 0) : Vector3(1, 0, 0);
	}
	return p_from.rotated(axis.normalized(), angle * p_fraction).normalized();
}

bool AudioShapePlayer3D::_get_emitter_for_listener(uint64_t p_listener_id, const Vector3 &p_listener_origin, ListenerEmitter &r_emitter) {
	Vector3 nearest;
	bool inside = false;
	if (!get_nearest_point(p_listener_origin, nearest, inside)) {
		// Nothing to follow (no path set, ...): behave like a normal player at the position of the node.
		return false;
	}

	const Vector3 relative = nearest - p_listener_origin;
	float distance = inside ? 0.0f : relative.length();
	Vector3 direction = distance > CMP_EPSILON ? relative / distance : Vector3();

	if (listener_states.size() > 8 && !listener_states.has(p_listener_id)) {
		listener_states.clear(); // Listeners that came and went. Never grows beyond a handful.
	}
	ListenerState &state = listener_states[p_listener_id];
	const uint64_t now = Time::get_singleton()->get_ticks_usec();
	const float dt = state.valid ? (now - state.last_usec) / 1000000.0f : 0.0f;
	state.last_usec = now;

	if (!state.valid || follow_smoothing <= 0.0f || dt > 0.5f) {
		// First update, smoothing off, or a long pause (a teleport counts as a jump, not as a slide).
		state.valid = true;
		state.distance = distance;
		if (direction != Vector3()) {
			state.direction = direction;
		}
	} else {
		// The distance and the direction are smoothed on their own, relative to the listener. This way the sound does not
		// lag behind when the listener walks along a stream or turns its head, but a jump of the nearest point (a bend,
		// two arms of a path) turns into a short sweep around the listener that does not click and does not get loud.
		const float k = 1.0f - Math::exp(-dt / follow_smoothing);
		state.distance += (distance - state.distance) * k;
		if (direction != Vector3()) {
			state.direction = _rotate_towards(state.direction, direction, k);
		}
	}

	const float radius_for_spread = spread_radius > 0.0f ? spread_radius : _get_auto_spread_radius();
	// How wide the source seems from here: the whole way around next to it or inside, narrower the farther away.
	float spread = Math::atan2(radius_for_spread, MAX(state.distance, 0.0f)) / (float)Math::PI * 2.0f;
	if (inside) {
		spread = 1.0f;
	}

	r_emitter.position = p_listener_origin + state.direction * state.distance;
	r_emitter.spread = CLAMP(spread, 0.0f, 1.0f);
	return true;
}

void AudioShapePlayer3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_EXIT_TREE: {
			listener_states.clear();
		} break;
	}
}

void AudioShapePlayer3D::set_source_shape(SourceShape p_shape) {
	if (source_shape == p_shape) {
		return;
	}
	source_shape = p_shape;
	listener_states.clear();
	notify_property_list_changed();
	update_gizmos();
}

AudioShapePlayer3D::SourceShape AudioShapePlayer3D::get_source_shape() const {
	return source_shape;
}

void AudioShapePlayer3D::set_path_node(const NodePath &p_path) {
	path = p_path;
	listener_states.clear();
}

NodePath AudioShapePlayer3D::get_path_node() const {
	return path;
}

void AudioShapePlayer3D::set_area_node(const NodePath &p_area) {
	area = p_area;
	listener_states.clear();
}

NodePath AudioShapePlayer3D::get_area_node() const {
	return area;
}

void AudioShapePlayer3D::set_size(const Vector3 &p_size) {
	size = p_size.max(Vector3());
	update_gizmos();
}

Vector3 AudioShapePlayer3D::get_size() const {
	return size;
}

void AudioShapePlayer3D::set_radius(float p_radius) {
	radius = MAX(p_radius, 0.0f);
	update_gizmos();
}

float AudioShapePlayer3D::get_radius() const {
	return radius;
}

void AudioShapePlayer3D::set_height(float p_height) {
	height = MAX(p_height, 0.0f);
	update_gizmos();
}

float AudioShapePlayer3D::get_height() const {
	return height;
}

void AudioShapePlayer3D::set_spread_radius(float p_radius) {
	spread_radius = MAX(p_radius, 0.0f);
}

float AudioShapePlayer3D::get_spread_radius() const {
	return spread_radius;
}

void AudioShapePlayer3D::set_follow_smoothing(float p_seconds) {
	follow_smoothing = MAX(p_seconds, 0.0f);
}

float AudioShapePlayer3D::get_follow_smoothing() const {
	return follow_smoothing;
}

void AudioShapePlayer3D::_validate_property(PropertyInfo &p_property) const {
	if (p_property.name == "path_node" && source_shape != SHAPE_PATH) {
		p_property.usage = PROPERTY_USAGE_NONE;
	} else if (p_property.name == "area_node" && source_shape != SHAPE_AREA) {
		p_property.usage = PROPERTY_USAGE_NONE;
	} else if (p_property.name == "size" && source_shape != SHAPE_BOX) {
		p_property.usage = PROPERTY_USAGE_NONE;
	} else if (p_property.name == "radius" && source_shape != SHAPE_SPHERE && source_shape != SHAPE_CAPSULE) {
		p_property.usage = PROPERTY_USAGE_NONE;
	} else if (p_property.name == "height" && source_shape != SHAPE_CAPSULE) {
		p_property.usage = PROPERTY_USAGE_NONE;
	} else if (p_property.name == "doppler_tracking" || p_property.name == "emission_angle_enabled" || p_property.name == "emission_angle_degrees" || p_property.name == "emission_angle_filter_attenuation_db") {
		// The sound has no single position or direction that moves or points anywhere.
		p_property.usage = PROPERTY_USAGE_NONE;
	}
}

void AudioShapePlayer3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_source_shape", "shape"), &AudioShapePlayer3D::set_source_shape);
	ClassDB::bind_method(D_METHOD("get_source_shape"), &AudioShapePlayer3D::get_source_shape);
	ClassDB::bind_method(D_METHOD("set_path_node", "path"), &AudioShapePlayer3D::set_path_node);
	ClassDB::bind_method(D_METHOD("get_path_node"), &AudioShapePlayer3D::get_path_node);
	ClassDB::bind_method(D_METHOD("set_area_node", "area"), &AudioShapePlayer3D::set_area_node);
	ClassDB::bind_method(D_METHOD("get_area_node"), &AudioShapePlayer3D::get_area_node);
	ClassDB::bind_method(D_METHOD("set_size", "size"), &AudioShapePlayer3D::set_size);
	ClassDB::bind_method(D_METHOD("get_size"), &AudioShapePlayer3D::get_size);
	ClassDB::bind_method(D_METHOD("set_radius", "radius"), &AudioShapePlayer3D::set_radius);
	ClassDB::bind_method(D_METHOD("get_radius"), &AudioShapePlayer3D::get_radius);
	ClassDB::bind_method(D_METHOD("set_height", "height"), &AudioShapePlayer3D::set_height);
	ClassDB::bind_method(D_METHOD("get_height"), &AudioShapePlayer3D::get_height);
	ClassDB::bind_method(D_METHOD("set_spread_radius", "radius"), &AudioShapePlayer3D::set_spread_radius);
	ClassDB::bind_method(D_METHOD("get_spread_radius"), &AudioShapePlayer3D::get_spread_radius);
	ClassDB::bind_method(D_METHOD("set_follow_smoothing", "seconds"), &AudioShapePlayer3D::set_follow_smoothing);
	ClassDB::bind_method(D_METHOD("get_follow_smoothing"), &AudioShapePlayer3D::get_follow_smoothing);
	ClassDB::bind_method(D_METHOD("get_nearest_point", "global_point"), &AudioShapePlayer3D::_get_nearest_point_bind);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "source_shape", PROPERTY_HINT_ENUM, "Path,Box,Sphere,Capsule,Area"), "set_source_shape", "get_source_shape");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "path_node", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Path3D"), "set_path_node", "get_path_node");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "area_node", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Area3D"), "set_area_node", "get_area_node");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "size", PROPERTY_HINT_NONE, "suffix:m"), "set_size", "get_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "radius", PROPERTY_HINT_RANGE, "0,100,0.01,or_greater,suffix:m"), "set_radius", "get_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "height", PROPERTY_HINT_RANGE, "0,100,0.01,or_greater,suffix:m"), "set_height", "get_height");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "spread_radius", PROPERTY_HINT_RANGE, "0,100,0.01,or_greater,suffix:m"), "set_spread_radius", "get_spread_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "follow_smoothing", PROPERTY_HINT_RANGE, "0,2,0.01,or_greater,suffix:s"), "set_follow_smoothing", "get_follow_smoothing");

	BIND_ENUM_CONSTANT(SHAPE_PATH);
	BIND_ENUM_CONSTANT(SHAPE_BOX);
	BIND_ENUM_CONSTANT(SHAPE_SPHERE);
	BIND_ENUM_CONSTANT(SHAPE_CAPSULE);
	BIND_ENUM_CONSTANT(SHAPE_AREA);
}

AudioShapePlayer3D::AudioShapePlayer3D() {
}
