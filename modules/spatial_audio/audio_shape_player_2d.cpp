/**************************************************************************/
/*  audio_shape_player_2d.cpp                                             */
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

#include "audio_shape_player_2d.h"

#include "core/config/engine.h"
#include "core/object/class_db.h"
#include "core/os/time.h"
#include "scene/2d/path_2d.h"
#include "scene/resources/curve.h"

Path2D *AudioShapePlayer2D::_get_path_node() const {
	if (path.is_empty() || !is_inside_tree()) {
		return nullptr;
	}
	return Object::cast_to<Path2D>(get_node_or_null(path));
}

float AudioShapePlayer2D::_get_auto_spread_radius() const {
	switch (source_shape) {
		case SHAPE_PATH:
			return 128.0f;
		case SHAPE_RECT:
			return MAX(1.0f, MIN(size.x, size.y) * 0.5f);
		case SHAPE_CIRCLE:
		case SHAPE_CAPSULE:
			return MAX(1.0f, radius);
	}
	return 128.0f;
}

bool AudioShapePlayer2D::get_nearest_point(const Vector2 &p_global_point, Vector2 &r_point, bool &r_inside) const {
	r_inside = false;
	switch (source_shape) {
		case SHAPE_PATH: {
			Path2D *path_node = _get_path_node();
			if (!path_node) {
				return false;
			}
			Ref<Curve2D> curve = path_node->get_curve();
			if (curve.is_null() || curve->get_point_count() < 2) {
				return false;
			}
			const Transform2D xform = path_node->get_global_transform();
			r_point = xform.xform(curve->get_closest_point(xform.affine_inverse().xform(p_global_point)));
			return true;
		}
		case SHAPE_RECT: {
			const Transform2D xform = get_global_transform();
			const Vector2 local = xform.affine_inverse().xform(p_global_point);
			const Vector2 half = size.abs() * 0.5f;
			const Vector2 clamped = local.clamp(-half, half);
			r_inside = clamped.is_equal_approx(local);
			r_point = xform.xform(clamped);
			return true;
		}
		case SHAPE_CIRCLE: {
			const Transform2D xform = get_global_transform();
			const Vector2 local = xform.affine_inverse().xform(p_global_point);
			const float r = MAX(radius, 0.0f);
			const float length = local.length();
			r_inside = length <= r;
			r_point = xform.xform(r_inside ? local : local * (r / length));
			return true;
		}
		case SHAPE_CAPSULE: {
			const Transform2D xform = get_global_transform();
			const Vector2 local = xform.affine_inverse().xform(p_global_point);
			const float r = MAX(radius, 0.0f);
			const float half_segment = MAX(height * 0.5f - r, 0.0f);
			const Vector2 on_axis(0, CLAMP(local.y, -half_segment, half_segment));
			const Vector2 offset = local - on_axis;
			const float length = offset.length();
			r_inside = length <= r;
			r_point = xform.xform(r_inside ? local : on_axis + offset * (r / length));
			return true;
		}
	}
	return false;
}

Vector2 AudioShapePlayer2D::_get_nearest_point_bind(const Vector2 &p_global_point) const {
	Vector2 point;
	bool inside = false;
	if (!get_nearest_point(p_global_point, point, inside)) {
		return get_global_position();
	}
	return point;
}

bool AudioShapePlayer2D::_get_emitter_for_listener(uint64_t p_listener_id, const Vector2 &p_listener_position, ListenerEmitter &r_emitter) {
	Vector2 nearest;
	bool inside = false;
	if (!get_nearest_point(p_listener_position, nearest, inside)) {
		return false;
	}

	const Vector2 relative = nearest - p_listener_position;
	float distance = inside ? 0.0f : relative.length();
	Vector2 direction = distance > CMP_EPSILON ? relative / distance : Vector2();

	if (listener_states.size() > 8 && !listener_states.has(p_listener_id)) {
		listener_states.clear();
	}
	ListenerState &state = listener_states[p_listener_id];
	const uint64_t now = Time::get_singleton()->get_ticks_usec();
	const float dt = state.valid ? (now - state.last_usec) / 1000000.0f : 0.0f;
	state.last_usec = now;

	if (!state.valid || follow_smoothing <= 0.0f || dt > 0.5f) {
		state.valid = true;
		state.distance = distance;
		if (direction != Vector2()) {
			state.direction = direction;
		}
	} else {
		// Smoothed relative to the listener, see AudioShapePlayer3D.
		const float k = 1.0f - Math::exp(-dt / follow_smoothing);
		state.distance += (distance - state.distance) * k;
		if (direction != Vector2()) {
			// Along the shortest arc. Opposite directions (the nearest point jumps to the other side) sweep around the listener.
			float angle = state.direction.angle_to(direction);
			if (Math::abs(angle) > Math::PI - 1e-3f) {
				angle = (float)Math::PI;
			}
			state.direction = state.direction.rotated(angle * k).normalized();
		}
	}

	const float radius_for_spread = spread_radius > 0.0f ? spread_radius : _get_auto_spread_radius();
	float spread = Math::atan2(radius_for_spread, MAX(state.distance, 0.0f)) / (float)Math::PI * 2.0f;
	if (inside) {
		spread = 1.0f;
	}

	r_emitter.position = p_listener_position + state.direction * state.distance;
	r_emitter.spread = CLAMP(spread, 0.0f, 1.0f);
	return true;
}

void AudioShapePlayer2D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_DRAW: {
			if (!Engine::get_singleton()->is_editor_hint()) {
				return;
			}
			// Outline of the shape in the editor. A path is drawn by its Path2D.
			const Color color(0.45f, 0.75f, 1.0f, 0.9f);
			switch (source_shape) {
				case SHAPE_RECT: {
					draw_rect(Rect2(-size * 0.5f, size), color, false, 2.0f);
				} break;
				case SHAPE_CIRCLE: {
					draw_arc(Vector2(), radius, 0, Math::TAU, 48, color, 2.0f);
				} break;
				case SHAPE_CAPSULE: {
					const float half_segment = MAX(height * 0.5f - radius, 0.0f);
					draw_arc(Vector2(0, -half_segment), radius, Math::PI, Math::TAU, 24, color, 2.0f);
					draw_arc(Vector2(0, half_segment), radius, 0, Math::PI, 24, color, 2.0f);
					draw_line(Vector2(-radius, -half_segment), Vector2(-radius, half_segment), color, 2.0f);
					draw_line(Vector2(radius, -half_segment), Vector2(radius, half_segment), color, 2.0f);
				} break;
				case SHAPE_PATH: {
				} break;
			}
		} break;
		case NOTIFICATION_EXIT_TREE: {
			listener_states.clear();
		} break;
	}
}

void AudioShapePlayer2D::set_source_shape(SourceShape p_shape) {
	if (source_shape == p_shape) {
		return;
	}
	source_shape = p_shape;
	listener_states.clear();
	notify_property_list_changed();
	queue_redraw();
}

AudioShapePlayer2D::SourceShape AudioShapePlayer2D::get_source_shape() const {
	return source_shape;
}

void AudioShapePlayer2D::set_path_node(const NodePath &p_path) {
	path = p_path;
	listener_states.clear();
}

NodePath AudioShapePlayer2D::get_path_node() const {
	return path;
}

void AudioShapePlayer2D::set_size(const Vector2 &p_size) {
	size = p_size.max(Vector2());
	queue_redraw();
}

Vector2 AudioShapePlayer2D::get_size() const {
	return size;
}

void AudioShapePlayer2D::set_radius(float p_radius) {
	radius = MAX(p_radius, 0.0f);
	queue_redraw();
}

float AudioShapePlayer2D::get_radius() const {
	return radius;
}

void AudioShapePlayer2D::set_height(float p_height) {
	height = MAX(p_height, 0.0f);
	queue_redraw();
}

float AudioShapePlayer2D::get_height() const {
	return height;
}

void AudioShapePlayer2D::set_spread_radius(float p_radius) {
	spread_radius = MAX(p_radius, 0.0f);
}

float AudioShapePlayer2D::get_spread_radius() const {
	return spread_radius;
}

void AudioShapePlayer2D::set_follow_smoothing(float p_seconds) {
	follow_smoothing = MAX(p_seconds, 0.0f);
}

float AudioShapePlayer2D::get_follow_smoothing() const {
	return follow_smoothing;
}

void AudioShapePlayer2D::_validate_property(PropertyInfo &p_property) const {
	if (p_property.name == "path_node" && source_shape != SHAPE_PATH) {
		p_property.usage = PROPERTY_USAGE_NONE;
	} else if (p_property.name == "size" && source_shape != SHAPE_RECT) {
		p_property.usage = PROPERTY_USAGE_NONE;
	} else if (p_property.name == "radius" && source_shape != SHAPE_CIRCLE && source_shape != SHAPE_CAPSULE) {
		p_property.usage = PROPERTY_USAGE_NONE;
	} else if (p_property.name == "height" && source_shape != SHAPE_CAPSULE) {
		p_property.usage = PROPERTY_USAGE_NONE;
	}
}

void AudioShapePlayer2D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_source_shape", "shape"), &AudioShapePlayer2D::set_source_shape);
	ClassDB::bind_method(D_METHOD("get_source_shape"), &AudioShapePlayer2D::get_source_shape);
	ClassDB::bind_method(D_METHOD("set_path_node", "path"), &AudioShapePlayer2D::set_path_node);
	ClassDB::bind_method(D_METHOD("get_path_node"), &AudioShapePlayer2D::get_path_node);
	ClassDB::bind_method(D_METHOD("set_size", "size"), &AudioShapePlayer2D::set_size);
	ClassDB::bind_method(D_METHOD("get_size"), &AudioShapePlayer2D::get_size);
	ClassDB::bind_method(D_METHOD("set_radius", "radius"), &AudioShapePlayer2D::set_radius);
	ClassDB::bind_method(D_METHOD("get_radius"), &AudioShapePlayer2D::get_radius);
	ClassDB::bind_method(D_METHOD("set_height", "height"), &AudioShapePlayer2D::set_height);
	ClassDB::bind_method(D_METHOD("get_height"), &AudioShapePlayer2D::get_height);
	ClassDB::bind_method(D_METHOD("set_spread_radius", "radius"), &AudioShapePlayer2D::set_spread_radius);
	ClassDB::bind_method(D_METHOD("get_spread_radius"), &AudioShapePlayer2D::get_spread_radius);
	ClassDB::bind_method(D_METHOD("set_follow_smoothing", "seconds"), &AudioShapePlayer2D::set_follow_smoothing);
	ClassDB::bind_method(D_METHOD("get_follow_smoothing"), &AudioShapePlayer2D::get_follow_smoothing);
	ClassDB::bind_method(D_METHOD("get_nearest_point", "global_point"), &AudioShapePlayer2D::_get_nearest_point_bind);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "source_shape", PROPERTY_HINT_ENUM, "Path,Rect,Circle,Capsule"), "set_source_shape", "get_source_shape");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "path_node", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Path2D"), "set_path_node", "get_path_node");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "size", PROPERTY_HINT_NONE, "suffix:px"), "set_size", "get_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "radius", PROPERTY_HINT_RANGE, "0,8192,0.1,or_greater,suffix:px"), "set_radius", "get_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "height", PROPERTY_HINT_RANGE, "0,8192,0.1,or_greater,suffix:px"), "set_height", "get_height");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "spread_radius", PROPERTY_HINT_RANGE, "0,8192,0.1,or_greater,suffix:px"), "set_spread_radius", "get_spread_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "follow_smoothing", PROPERTY_HINT_RANGE, "0,2,0.01,or_greater,suffix:s"), "set_follow_smoothing", "get_follow_smoothing");

	BIND_ENUM_CONSTANT(SHAPE_PATH);
	BIND_ENUM_CONSTANT(SHAPE_RECT);
	BIND_ENUM_CONSTANT(SHAPE_CIRCLE);
	BIND_ENUM_CONSTANT(SHAPE_CAPSULE);
}

AudioShapePlayer2D::AudioShapePlayer2D() {
}
