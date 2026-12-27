/**************************************************************************/
/*  net_interpolator.cpp                                                  */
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

#include "net_interpolator.h"

#include "net_clock.h"
#include "net_world.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "scene/main/multiplayer_api.h"
#include "scene/main/scene_tree.h"

void NetInterpolator::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_target_path", "path"), &NetInterpolator::set_target_path);
	ClassDB::bind_method(D_METHOD("get_target_path"), &NetInterpolator::get_target_path);
	ClassDB::bind_method(D_METHOD("set_properties", "properties"), &NetInterpolator::set_properties);
	ClassDB::bind_method(D_METHOD("get_properties"), &NetInterpolator::get_properties);
	ClassDB::bind_method(D_METHOD("set_angle_properties", "properties"), &NetInterpolator::set_angle_properties);
	ClassDB::bind_method(D_METHOD("get_angle_properties"), &NetInterpolator::get_angle_properties);
	ClassDB::bind_method(D_METHOD("set_synchronizer_path", "path"), &NetInterpolator::set_synchronizer_path);
	ClassDB::bind_method(D_METHOD("get_synchronizer_path"), &NetInterpolator::get_synchronizer_path);
	ClassDB::bind_method(D_METHOD("set_interpolation_delay", "seconds"), &NetInterpolator::set_interpolation_delay);
	ClassDB::bind_method(D_METHOD("get_interpolation_delay"), &NetInterpolator::get_interpolation_delay);
	ClassDB::bind_method(D_METHOD("set_max_extrapolation", "seconds"), &NetInterpolator::set_max_extrapolation);
	ClassDB::bind_method(D_METHOD("get_max_extrapolation"), &NetInterpolator::get_max_extrapolation);
	ClassDB::bind_method(D_METHOD("set_teleport_distance", "distance"), &NetInterpolator::set_teleport_distance);
	ClassDB::bind_method(D_METHOD("get_teleport_distance"), &NetInterpolator::get_teleport_distance);
	ClassDB::bind_method(D_METHOD("set_enabled", "enabled"), &NetInterpolator::set_enabled);
	ClassDB::bind_method(D_METHOD("is_enabled"), &NetInterpolator::is_enabled);
	ClassDB::bind_method(D_METHOD("set_skip_authority", "skip"), &NetInterpolator::set_skip_authority);
	ClassDB::bind_method(D_METHOD("is_skip_authority"), &NetInterpolator::is_skip_authority);

	ClassDB::bind_method(D_METHOD("push_values", "values", "server_time"), &NetInterpolator::push_values, DEFVAL(-1.0));
	ClassDB::bind_method(D_METHOD("capture_target", "server_time"), &NetInterpolator::capture_target, DEFVAL(-1.0));
	ClassDB::bind_method(D_METHOD("get_buffer"), &NetInterpolator::get_buffer);
	ClassDB::bind_method(D_METHOD("get_render_time"), &NetInterpolator::get_render_time);
	ClassDB::bind_method(D_METHOD("get_starved_frames"), &NetInterpolator::get_starved_frames);
	ClassDB::bind_method(D_METHOD("apply_at", "time"), &NetInterpolator::apply_at);

	ClassDB::bind_method(D_METHOD("_on_synchronized"), &NetInterpolator::_on_synchronized);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "target_path", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Node"), "set_target_path", "get_target_path");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "properties"), "set_properties", "get_properties");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "angle_properties"), "set_angle_properties", "get_angle_properties");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "synchronizer_path", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "MultiplayerSynchronizer"), "set_synchronizer_path", "get_synchronizer_path");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "interpolation_delay", PROPERTY_HINT_RANGE, "0,1,0.001,or_greater,suffix:s"), "set_interpolation_delay", "get_interpolation_delay");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_extrapolation", PROPERTY_HINT_RANGE, "0,2,0.001,suffix:s"), "set_max_extrapolation", "get_max_extrapolation");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "teleport_distance", PROPERTY_HINT_RANGE, "0,100000,0.01,or_greater,suffix:m"), "set_teleport_distance", "get_teleport_distance");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "skip_authority"), "set_skip_authority", "is_skip_authority");
}

NetInterpolator::NetInterpolator() {
	buffer.instantiate();
	properties.push_back("position");
}

void NetInterpolator::_validate_property(PropertyInfo &p_property) const {
	(void)p_property;
}

Vector<Vector<StringName>> NetInterpolator::_property_paths() const {
	Vector<Vector<StringName>> paths;
	for (const String &s : properties) {
		// "position:x" is the property position and its sub property x.
		paths.push_back(NodePath(String(":") + s).get_as_property_path().get_subnames());
	}
	return paths;
}

Node *NetInterpolator::_get_target() const {
	if (!is_inside_tree()) {
		return nullptr;
	}
	return get_node_or_null(target_path);
}

double NetInterpolator::_now() const {
	NetClock *clock = NetClock::get_active();
	if (clock && clock->is_synchronized()) {
		return clock->get_server_time();
	}
	return double(OS::get_singleton()->get_ticks_usec()) / 1000000.0;
}

bool NetInterpolator::_is_local_owner() const {
	Node *target = _get_target();
	if (!skip_authority || !target) {
		return false;
	}
	Ref<MultiplayerAPI> api = get_multiplayer();
	// Without a connection nothing is remote.
	return api.is_valid() && api->has_multiplayer_peer() && target->is_multiplayer_authority();
}

void NetInterpolator::_refresh_buffer_settings() {
	buffer->set_max_extrapolation(max_extrapolation);
	buffer->set_teleport_distance(teleport_distance);
	PackedInt32Array indices;
	for (int i = 0; i < properties.size(); i++) {
		if (angle_properties.has(properties[i])) {
			indices.push_back(i);
		}
	}
	buffer->set_angle_indices(indices);
}

void NetInterpolator::set_target_path(const NodePath &p_path) {
	target_path = p_path;
}

void NetInterpolator::set_properties(const PackedStringArray &p_properties) {
	properties = p_properties;
	buffer->clear();
	last_applied.clear();
	authoritative.clear();
	has_applied = false;
	_refresh_buffer_settings();
}

void NetInterpolator::set_angle_properties(const PackedStringArray &p_properties) {
	angle_properties = p_properties;
	_refresh_buffer_settings();
}

void NetInterpolator::set_synchronizer_path(const NodePath &p_path) {
	synchronizer_path = p_path;
	if (is_inside_tree()) {
		_disconnect_synchronizer();
		_connect_synchronizer();
	}
}

void NetInterpolator::set_interpolation_delay(double p_seconds) {
	interpolation_delay = MAX(0.0, p_seconds);
}

void NetInterpolator::set_max_extrapolation(double p_seconds) {
	max_extrapolation = MAX(0.0, p_seconds);
	_refresh_buffer_settings();
}

void NetInterpolator::set_teleport_distance(double p_distance) {
	teleport_distance = MAX(0.0, p_distance);
	_refresh_buffer_settings();
}

void NetInterpolator::set_enabled(bool p_enabled) {
	enabled = p_enabled;
}

void NetInterpolator::set_skip_authority(bool p_skip) {
	skip_authority = p_skip;
}

void NetInterpolator::_connect_synchronizer() {
	if (synchronizer_path.is_empty() || !is_inside_tree()) {
		return;
	}
	Node *sync = get_node_or_null(synchronizer_path);
	ERR_FAIL_NULL_MSG(sync, vformat("NetInterpolator: synchronizer node '%s' not found.", synchronizer_path));
	const Callable callable = callable_mp(this, &NetInterpolator::_on_synchronized);
	if (!sync->is_connected(SNAME("synchronized"), callable)) {
		sync->connect(SNAME("synchronized"), callable);
	}
	if (sync->has_signal(SNAME("delta_synchronized")) && !sync->is_connected(SNAME("delta_synchronized"), callable)) {
		sync->connect(SNAME("delta_synchronized"), callable);
	}
	synchronizer_id = sync->get_instance_id();
}

void NetInterpolator::_disconnect_synchronizer() {
	Node *sync = Object::cast_to<Node>(ObjectDB::get_instance(synchronizer_id));
	if (sync) {
		const Callable callable = callable_mp(this, &NetInterpolator::_on_synchronized);
		if (sync->is_connected(SNAME("synchronized"), callable)) {
			sync->disconnect(SNAME("synchronized"), callable);
		}
		if (sync->has_signal(SNAME("delta_synchronized")) && sync->is_connected(SNAME("delta_synchronized"), callable)) {
			sync->disconnect(SNAME("delta_synchronized"), callable);
		}
	}
	synchronizer_id = ObjectID();
}

void NetInterpolator::_on_synchronized() {
	capture_target();
}

void NetInterpolator::push_values(const Array &p_values, double p_server_time) {
	ERR_FAIL_COND_MSG(p_values.size() != properties.size(), "NetInterpolator: the number of values must match the number of properties.");
	double t = p_server_time;
	if (t < 0.0) {
		// Stamp with the time the server sent it: now minus the way here.
		NetClock *clock = NetClock::get_active();
		t = _now() - (clock && clock->is_synchronized() ? clock->get_rtt() * 0.5 : 0.0);
	}
	authoritative = p_values.duplicate();
	buffer->push(t, p_values);
}

void NetInterpolator::capture_target(double p_server_time) {
	Node *target = _get_target();
	ERR_FAIL_NULL(target);
	const Vector<Vector<StringName>> paths = _property_paths();
	Array values;
	values.resize(paths.size());
	for (int i = 0; i < paths.size(); i++) {
		bool valid = false;
		Variant current = target->get_indexed(paths[i], &valid);
		ERR_CONTINUE_MSG(!valid, vformat("NetInterpolator: property '%s' not found on the target.", properties[i]));
		// We overwrite the properties every frame. A property that still holds what we wrote was not changed by the
		// network (a delta update leaves it alone), so it keeps its last real value.
		if (has_applied && i < last_applied.size() && i < authoritative.size() && current == last_applied[i]) {
			values[i] = authoritative[i];
		} else {
			values[i] = current;
		}
	}
	push_values(values, p_server_time);
}

double NetInterpolator::get_render_time() const {
	return _now() - interpolation_delay;
}

void NetInterpolator::apply_at(double p_time) {
	Node *target = _get_target();
	ERR_FAIL_NULL(target);
	if (buffer->get_size() == 0) {
		return;
	}
	if (!took_interpolation && SceneTree::is_fti_enabled() && target->get_physics_interpolation_mode() == Node::PHYSICS_INTERPOLATION_MODE_INHERIT) {
		// This object is moved every rendered frame from the snapshot buffer, which is its own smoothing. The
		// physics interpolation would only see the changes once per tick and make it step, so it stays out.
		target->set_physics_interpolation_mode(Node::PHYSICS_INTERPOLATION_MODE_OFF);
		took_interpolation = true;
		took_interpolation_target = target->get_instance_id();
	}
	const Array values = buffer->sample(p_time);
	const Vector<Vector<StringName>> paths = _property_paths();
	for (int i = 0; i < paths.size() && i < values.size(); i++) {
		if (NetWorld::is_world_position(values[i])) {
			// An exact world position for a Vector3 property: show it where this computer's origin sees it.
			target->set_indexed(paths[i], NetWorld::value_for_property(target, target->get_indexed(paths[i]), values[i]));
		} else {
			target->set_indexed(paths[i], values[i]);
		}
	}
	last_applied = values.duplicate();
	has_applied = true;
	if (p_time > buffer->get_newest_time() + buffer->get_max_extrapolation()) {
		starved_frames++;
	}
}

void NetInterpolator::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			_refresh_buffer_settings();
		} break;
		case NOTIFICATION_ENTER_TREE: {
			if (Engine::get_singleton()->is_editor_hint()) {
				return;
			}
			_connect_synchronizer();
			set_process_internal(true);
		} break;
		case NOTIFICATION_EXIT_TREE: {
			if (took_interpolation) {
				Node *taken = Object::cast_to<Node>(ObjectDB::get_instance(took_interpolation_target));
				if (taken && taken->get_physics_interpolation_mode() == Node::PHYSICS_INTERPOLATION_MODE_OFF) {
					taken->set_physics_interpolation_mode(Node::PHYSICS_INTERPOLATION_MODE_INHERIT);
				}
				took_interpolation = false;
			}
			_disconnect_synchronizer();
			set_process_internal(false);
		} break;
		case NOTIFICATION_INTERNAL_PROCESS: {
			if (!enabled || _is_local_owner()) {
				return;
			}
			const double t = get_render_time();
			apply_at(t);
			buffer->trim_before(t - 1.0);
		} break;
	}
}
