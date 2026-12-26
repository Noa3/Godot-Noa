/**************************************************************************/
/*  net_predictor.cpp                                                     */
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

#include "net_predictor.h"

#include "net_clock.h"
#include "net_simulated_peer.h"
#include "net_world.h"

#include "core/config/engine.h"
#include "core/object/class_db.h"
#include "scene/main/multiplayer_api.h"
#include "scene/main/multiplayer_peer.h"
#include "scene/main/scene_tree.h"

namespace {
constexpr int INITIAL_LEAD_ADJUST = 3;
}

void NetPredictor::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_target_path", "path"), &NetPredictor::set_target_path);
	ClassDB::bind_method(D_METHOD("get_target_path"), &NetPredictor::get_target_path);
	ClassDB::bind_method(D_METHOD("set_visual_path", "path"), &NetPredictor::set_visual_path);
	ClassDB::bind_method(D_METHOD("get_visual_path"), &NetPredictor::get_visual_path);
	ClassDB::bind_method(D_METHOD("set_owner_peer", "peer"), &NetPredictor::set_owner_peer);
	ClassDB::bind_method(D_METHOD("get_owner_peer"), &NetPredictor::get_owner_peer);
	ClassDB::bind_method(D_METHOD("set_state_properties", "properties"), &NetPredictor::set_state_properties);
	ClassDB::bind_method(D_METHOD("get_state_properties"), &NetPredictor::get_state_properties);
	ClassDB::bind_method(D_METHOD("set_state_schema", "schema"), &NetPredictor::set_state_schema);
	ClassDB::bind_method(D_METHOD("get_state_schema"), &NetPredictor::get_state_schema);
	ClassDB::bind_method(D_METHOD("set_input_schema", "schema"), &NetPredictor::set_input_schema);
	ClassDB::bind_method(D_METHOD("get_input_schema"), &NetPredictor::get_input_schema);
	ClassDB::bind_method(D_METHOD("set_value_range", "range"), &NetPredictor::set_value_range);
	ClassDB::bind_method(D_METHOD("get_value_range"), &NetPredictor::get_value_range);
	ClassDB::bind_method(D_METHOD("set_input_range", "range"), &NetPredictor::set_input_range);
	ClassDB::bind_method(D_METHOD("get_input_range"), &NetPredictor::get_input_range);
	ClassDB::bind_method(D_METHOD("set_state_send_interval", "ticks"), &NetPredictor::set_state_send_interval);
	ClassDB::bind_method(D_METHOD("get_state_send_interval"), &NetPredictor::get_state_send_interval);
	ClassDB::bind_method(D_METHOD("set_correction_smoothing", "seconds"), &NetPredictor::set_correction_smoothing);
	ClassDB::bind_method(D_METHOD("get_correction_smoothing"), &NetPredictor::get_correction_smoothing);
	ClassDB::bind_method(D_METHOD("set_snap_distance", "distance"), &NetPredictor::set_snap_distance);
	ClassDB::bind_method(D_METHOD("get_snap_distance"), &NetPredictor::get_snap_distance);
	ClassDB::bind_method(D_METHOD("get_simulating_tick"), &NetPredictor::get_simulating_tick);
	ClassDB::bind_method(D_METHOD("set_tolerance", "tolerance"), &NetPredictor::set_tolerance);
	ClassDB::bind_method(D_METHOD("get_tolerance"), &NetPredictor::get_tolerance);
	ClassDB::bind_method(D_METHOD("set_use_world_position", "enabled"), &NetPredictor::set_use_world_position);
	ClassDB::bind_method(D_METHOD("is_using_world_position"), &NetPredictor::is_using_world_position);
	ClassDB::bind_method(D_METHOD("set_simulate_in_cell_frame", "enabled"), &NetPredictor::set_simulate_in_cell_frame);
	ClassDB::bind_method(D_METHOD("is_simulating_in_cell_frame"), &NetPredictor::is_simulating_in_cell_frame);
	ClassDB::bind_method(D_METHOD("get_world_position"), &NetPredictor::get_world_position);
	ClassDB::bind_method(D_METHOD("set_world_position", "position"), &NetPredictor::set_world_position);
	ClassDB::bind_method(D_METHOD("set_position_property", "property"), &NetPredictor::set_position_property);
	ClassDB::bind_method(D_METHOD("get_position_property"), &NetPredictor::get_position_property);
	ClassDB::bind_method(D_METHOD("get_statistics"), &NetPredictor::get_statistics);
	ClassDB::bind_method(D_METHOD("reset_statistics"), &NetPredictor::reset_statistics);

	ClassDB::bind_method(D_METHOD("_net_input", "packet"), &NetPredictor::_net_input);
	ClassDB::bind_method(D_METHOD("_net_state", "tick", "bytes", "ahead", "missed", "late"), &NetPredictor::_net_state);

	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "target_path", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Node"), "set_target_path", "get_target_path");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "visual_path", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Node2D,Node3D"), "set_visual_path", "get_visual_path");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "owner_peer"), "set_owner_peer", "get_owner_peer");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "state_properties"), "set_state_properties", "get_state_properties");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "state_schema", PROPERTY_HINT_RESOURCE_TYPE, "NetStateSchema"), "set_state_schema", "get_state_schema");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "input_schema", PROPERTY_HINT_RESOURCE_TYPE, "NetStateSchema"), "set_input_schema", "get_input_schema");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "value_range", PROPERTY_HINT_RANGE, "1,1000000,1,or_greater,suffix:m"), "set_value_range", "get_value_range");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "input_range", PROPERTY_HINT_RANGE, "0.001,1000,0.001,or_greater"), "set_input_range", "get_input_range");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "state_send_interval", PROPERTY_HINT_RANGE, "1,30,1,suffix:ticks"), "set_state_send_interval", "get_state_send_interval");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "correction_smoothing", PROPERTY_HINT_RANGE, "0,1,0.01,suffix:s"), "set_correction_smoothing", "get_correction_smoothing");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "tolerance", PROPERTY_HINT_RANGE, "0,1,0.0001,or_greater"), "set_tolerance", "get_tolerance");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "snap_distance", PROPERTY_HINT_RANGE, "0,1000,0.01,or_greater,suffix:m"), "set_snap_distance", "get_snap_distance");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "position_property"), "set_position_property", "get_position_property");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_world_position"), "set_use_world_position", "is_using_world_position");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "simulate_in_cell_frame"), "set_simulate_in_cell_frame", "is_simulating_in_cell_frame");

	ADD_SIGNAL(MethodInfo("corrected", PropertyInfo(Variant::FLOAT, "error")));
}

NetPredictor::NetPredictor() {
	// Inputs go from the owner to the server, the state comes back. Both are repeated often enough that a lost packet
	// does not matter.
	Dictionary input_config;
	input_config["rpc_mode"] = MultiplayerAPI::RPC_MODE_ANY_PEER;
	input_config["transfer_mode"] = MultiplayerPeer::TRANSFER_MODE_UNRELIABLE;
	input_config["call_local"] = false;
	input_config["channel"] = 0;
	rpc_config(SNAME("_net_input"), input_config);
	Dictionary state_config = input_config.duplicate();
	state_config["rpc_mode"] = MultiplayerAPI::RPC_MODE_AUTHORITY;
	rpc_config(SNAME("_net_state"), state_config);
	set_physics_process_priority(-800);
}

void NetPredictor::set_visual_path(const NodePath &p_path) {
	visual_path = p_path;
	visual_base_known = false;
}

void NetPredictor::set_state_properties(const PackedStringArray &p_properties) {
	state_properties = p_properties;
	schemas_ready = false;
}

void NetPredictor::set_state_schema(const Ref<NetStateSchema> &p_schema) {
	state_schema = p_schema;
	schemas_ready = false;
}

void NetPredictor::set_input_schema(const Ref<NetStateSchema> &p_schema) {
	input_schema = p_schema;
	input_schema_auto = false;
	schemas_ready = false;
}

Node *NetPredictor::_get_target() const {
	return is_inside_tree() ? get_node_or_null(target_path) : nullptr;
}

int NetPredictor::_get_owner() const {
	if (owner_peer > 0) {
		return owner_peer;
	}
	Node *target = _get_target();
	return target ? target->get_multiplayer_authority() : MultiplayerPeer::TARGET_PEER_SERVER;
}

// The state property that holds the position of the character: position_property, or else "global_position" or "position".
String NetPredictor::_position_name() const {
	if (state_properties.has(position_property)) {
		return position_property;
	}
	if (state_properties.has("global_position")) {
		return "global_position";
	}
	if (state_properties.has("position")) {
		return "position";
	}
	return position_property;
}

Node *NetPredictor::_get_origin() {
	Node *o = origin_id.is_valid() ? Object::cast_to<Node>(ObjectDB::get_instance(origin_id)) : nullptr;
	if (o && o->is_inside_tree()) {
		return o;
	}
	o = NetWorld::find_origin(this);
	origin_id = o ? o->get_instance_id() : ObjectID();
	return o;
}

bool NetPredictor::_read_position(Node *p_target, Vector3 &r_local) const {
	bool valid = false;
	const Variant v = p_target->get_indexed(NodePath(String(":") + _position_name()).get_as_property_path().get_subnames(), &valid);
	if (!valid || v.get_type() != Variant::VECTOR3) {
		return false;
	}
	r_local = v;
	return true;
}

void NetPredictor::_write_position(Node *p_target, const Vector3 &p_local) const {
	p_target->set_indexed(NodePath(String(":") + _position_name()).get_as_property_path().get_subnames(), p_local);
}

// Makes sure that the exact position fits the node. If the game moved the node itself (a teleport), the node wins.
void NetPredictor::_world_sync(Node *p_target) {
	if (in_simulation) {
		return;
	}
	if (wp_unplaced && NetWorld::is_world_position(exact_wp)) {
		// The game chose the place before the node was in the tree: the exact position wins over where the node is.
		wp_unplaced = false;
		_world_place(p_target);
		return;
	}
	Vector3 current;
	if (!_read_position(p_target, current)) {
		return;
	}
	Node *origin = _get_origin();
	bool need = !NetWorld::is_world_position(exact_wp);
	if (!need) {
		Vector3 expected;
		if (!NetWorld::to_local(origin, exact_wp, expected)) {
			need = true;
		} else {
			// The node was put there from the exact position, so it can only differ by the rounding of 32-bit numbers.
			const double tolerance = 0.05 + 2e-6 * MAX(double(expected.length()), double(current.length()));
			need = double((current - expected).length()) > tolerance;
		}
	}
	if (need) {
		exact_wp = NetWorld::to_world(origin, current);
	}
}

// Puts the node where the exact position is, as seen from this computer's origin.
void NetPredictor::_world_place(Node *p_target) {
	Vector3 local;
	if (NetWorld::to_local(_get_origin(), exact_wp, local)) {
		_write_position(p_target, local);
	}
}

Variant NetPredictor::get_world_position() {
	Node *target = _get_target();
	if (!use_world_position || !target) {
		return Variant();
	}
	_world_sync(target);
	return NetWorld::duplicate(exact_wp);
}

void NetPredictor::set_world_position(const Variant &p_position) {
	ERR_FAIL_COND_MSG(!NetWorld::is_world_position(p_position), "NetPredictor.set_world_position: the position must be a WorldPosition.");
	exact_wp = NetWorld::duplicate(p_position);
	Node *target = _get_target();
	if (target) {
		_world_place(target);
		wp_unplaced = false;
	} else {
		wp_unplaced = true;
	}
}

void NetPredictor::_build_state_schema(Node *p_target) {
	Ref<NetStateSchema> schema;
	schema.instantiate();
	const String position_name = _position_name();
	// Decided by the build and the settings only (not by whether an origin exists on this computer), so that the server
	// and every client choose the same format. A server without any FloatingOrigin works with it as well.
	const bool world = use_world_position && ClassDB::class_exists(SNAME("WorldPosition"));
	for (const String &name : state_properties) {
		bool valid = false;
		const Variant v = p_target->get_indexed(NodePath(String(":") + name).get_as_property_path().get_subnames(), &valid);
		ERR_FAIL_COND_MSG(!valid, vformat("NetPredictor: property '%s' not found on '%s'.", name, p_target->get_name()));
		switch (v.get_type()) {
			case Variant::BOOL:
				schema->add_bool(name);
				break;
			case Variant::INT:
				schema->add_int(name, -2147483648LL, 2147483647LL);
				break;
			case Variant::FLOAT:
				schema->add_float(name, -value_range, value_range, 24);
				break;
			case Variant::VECTOR2:
				schema->add_vector2(name, -value_range, value_range, 24);
				break;
			case Variant::VECTOR3:
				if (world && name == position_name) {
					// A large world: the position travels as an exact WorldPosition (cell and offset), so that every
					// computer, each with its own origin, agrees on where the character is.
					schema->add_world_position(name, 24);
				} else {
					schema->add_vector3(name, -value_range, value_range, 24);
				}
				break;
			case Variant::QUATERNION:
				schema->add_quaternion(name, 14);
				break;
			default:
				ERR_FAIL_MSG(vformat("NetPredictor: the type of '%s' cannot be predicted (use bool, int, float, Vector2, Vector3 or Quaternion, or set a state_schema).", name));
		}
	}
	state_schema = schema;
}

bool NetPredictor::_ensure_schemas(const Dictionary &p_sample_input) {
	if (schemas_ready) {
		return true;
	}
	Node *target = _get_target();
	ERR_FAIL_NULL_V(target, false);
	ERR_FAIL_COND_V_MSG(state_properties.is_empty(), false, "NetPredictor: set state_properties (the properties that _net_simulate changes, for example position and velocity).");
	if (state_schema.is_null()) {
		_build_state_schema(target);
		ERR_FAIL_COND_V(state_schema.is_null(), false);
	}
	ERR_FAIL_COND_V_MSG(state_schema->get_field_count() != state_properties.size(), false, "NetPredictor: state_schema must have one field per entry of state_properties.");
	world_index = -1;
	if (use_world_position) {
		const int index = state_properties.find(_position_name());
		if (index >= 0 && state_schema->get_field_type(index) == NetStateSchema::FIELD_WORLD_POSITION) {
			world_index = index;
		}
	}
	if (input_schema.is_null() || input_schema_auto) {
		// Built from the first input: the names and types of its entries.
		ERR_FAIL_COND_V_MSG(p_sample_input.is_empty(), false, "NetPredictor: _net_gather_input() must return a Dictionary with at least one entry.");
		Ref<NetStateSchema> schema;
		schema.instantiate();
		for (const Variant &key : p_sample_input.keys()) {
			const String name = key;
			const Variant &v = p_sample_input[key];
			switch (v.get_type()) {
				case Variant::BOOL:
					schema->add_bool(name);
					break;
				case Variant::INT:
					schema->add_int(name, -32768, 32767);
					break;
				case Variant::FLOAT:
					schema->add_float(name, -input_range, input_range, 12);
					break;
				case Variant::VECTOR2:
					schema->add_vector2(name, -input_range, input_range, 12);
					break;
				case Variant::VECTOR3:
					schema->add_vector3(name, -input_range, input_range, 12);
					break;
				case Variant::QUATERNION:
					schema->add_quaternion(name, 10);
					break;
				default:
					schema->add_variant(name);
					break;
			}
		}
		input_schema = schema;
		input_schema_auto = true;
	}
	schemas_ready = true;
	return true;
}

Array NetPredictor::_capture_state(Node *p_target) {
	if (world_index >= 0) {
		_world_sync(p_target);
	}
	Array out;
	for (int i = 0; i < state_properties.size(); i++) {
		if (i == world_index && NetWorld::is_world_position(exact_wp)) {
			out.push_back(exact_wp); // Never changed after it was made, so the history can keep it.
		} else {
			out.push_back(p_target->get_indexed(NodePath(String(":") + state_properties[i]).get_as_property_path().get_subnames()));
		}
	}
	return out;
}

bool NetPredictor::_values_close(const Variant &p_a, const Variant &p_b, double p_tolerance) {
	if (p_a.get_type() != p_b.get_type()) {
		return p_a == p_b;
	}
	switch (p_a.get_type()) {
		case Variant::FLOAT:
			return Math::abs(double(p_a) - double(p_b)) <= p_tolerance;
		case Variant::VECTOR2:
			return (Vector2(p_a) - Vector2(p_b)).length() <= p_tolerance;
		case Variant::VECTOR3:
			return (Vector3(p_a) - Vector3(p_b)).length() <= p_tolerance;
		case Variant::QUATERNION:
			return Quaternion(p_a).angle_to(Quaternion(p_b)) <= p_tolerance;
		case Variant::OBJECT: {
			Vector3 delta;
			if (NetWorld::relative_to(p_a, p_b, delta)) {
				return delta.length() <= p_tolerance;
			}
			return p_a == p_b;
		}
		default:
			return p_a == p_b;
	}
}

void NetPredictor::_apply_state(Node *p_target, const Array &p_state) {
	for (int i = 0; i < state_properties.size() && i < p_state.size(); i++) {
		if (i == world_index && NetWorld::is_world_position(p_state[i])) {
			exact_wp = NetWorld::duplicate(p_state[i]);
			_world_place(p_target);
			continue;
		}
		p_target->set_indexed(NodePath(String(":") + state_properties[i]).get_as_property_path().get_subnames(), p_state[i]);
	}
}

Array NetPredictor::_gather_input(Node *p_target) {
	ERR_FAIL_COND_V_MSG(!p_target->has_method(SNAME("_net_gather_input")), Array(), "NetPredictor: the target needs a function _net_gather_input() that returns a Dictionary.");
	const Variant v = p_target->call(SNAME("_net_gather_input"));
	ERR_FAIL_COND_V_MSG(v.get_type() != Variant::DICTIONARY, Array(), "NetPredictor: _net_gather_input() must return a Dictionary.");
	const Dictionary d = v;
	if (!_ensure_schemas(d)) {
		return Array();
	}
	Array out;
	for (int i = 0; i < input_schema->get_field_count(); i++) {
		out.push_back(d.get(input_schema->get_field_name(i), Variant()));
	}
	return out;
}

// One tick of the character's script. In a large world the character is simulated in a frame around the middle of its own
// cell, where numbers are small and exact on every computer, and then put back where this computer's origin sees it.
void NetPredictor::_simulate(Node *p_target, const Array &p_input, double p_delta) {
	if (world_index < 0) {
		_call_simulate(p_target, p_input, p_delta);
		return;
	}
	_world_sync(p_target);
	Variant center;
	if (simulate_in_cell_frame && NetWorld::is_world_position(exact_wp)) {
		center = NetWorld::cell_center(exact_wp);
		Vector3 in_frame;
		if (NetWorld::relative_to(exact_wp, center, in_frame)) {
			_write_position(p_target, in_frame);
		} else {
			center = Variant();
		}
	}
	in_simulation = true;
	_call_simulate(p_target, p_input, p_delta);
	in_simulation = false;
	Vector3 after;
	if (_read_position(p_target, after)) {
		const Variant moved = center.get_type() == Variant::NIL ? NetWorld::to_world(_get_origin(), after) : NetWorld::moved_by(center, after);
		if (NetWorld::is_world_position(moved)) {
			exact_wp = moved;
		}
	}
	_world_place(p_target);
}

void NetPredictor::_call_simulate(Node *p_target, const Array &p_input, double p_delta) {
	ERR_FAIL_COND_MSG(!p_target->has_method(SNAME("_net_simulate")), "NetPredictor: the target needs a function _net_simulate(input, delta).");
	Dictionary d;
	for (int i = 0; i < input_schema->get_field_count() && i < p_input.size(); i++) {
		d[input_schema->get_field_name(i)] = p_input[i];
	}
	p_target->call(SNAME("_net_simulate"), d, p_delta);
}

void NetPredictor::_send_inputs(int64_t p_tick) {
	Ref<NetBitWriter> w;
	w.instantiate();
	const int count = MIN(int(history.size()), INPUTS_PER_PACKET);
	w->write_varint(uint64_t(p_tick));
	w->write_varint(uint64_t(count));
	// The newest inputs first would be natural; they are written oldest first so that tick - count + 1 + k is the tick.
	for (int k = history.size() - count; k < int(history.size()); k++) {
		input_schema->encode_into(w.ptr(), history[k].input);
	}
	rpc_id(MultiplayerPeer::TARGET_PEER_SERVER, SNAME("_net_input"), w->get_bytes());
}

void NetPredictor::_client_tick(int64_t p_tick, double p_delta) {
	Node *target = _get_target();
	if (!target) {
		return;
	}
	simulating_tick = p_tick;
	Array input = _gather_input(target);
	simulating_tick = -1;
	if (input.is_empty() || !schemas_ready) {
		return;
	}
	// Simulate with the input as the server will see it (after it went through the compact format), or the guess drifts.
	input = input_schema->quantize(input);
	simulating_tick = p_tick;
	_simulate(target, input, p_delta);
	simulating_tick = -1;
	Frame f;
	f.tick = p_tick;
	f.input = input;
	f.state_after = _capture_state(target);
	history.push_back(f);
	while (history.size() > uint32_t(MAX_HISTORY)) {
		history.remove_at(0);
	}
	_send_inputs(p_tick);
}

void NetPredictor::_server_tick(int64_t p_tick, double p_delta) {
	Node *target = _get_target();
	if (!target) {
		return;
	}
	Ref<MultiplayerAPI> api = get_multiplayer();
	const int owner = _get_owner();
	const bool local_owner = api.is_null() || !api->has_multiplayer_peer() || owner == api->get_unique_id();
	Array input;
	if (local_owner) {
		// The host (or a single player game) plays on the server itself: no network between input and simulation.
		simulating_tick = p_tick;
		input = _gather_input(target);
		simulating_tick = -1;
		if (input.is_empty() || !schemas_ready) {
			return;
		}
	} else {
		if (!schemas_ready) {
			// The schemas are built from the owner's inputs; before the first input arrives there is nothing to do.
			return;
		}
		if (!api->get_peer_ids().has(owner) || !NetSimulatedPeer::can_send_to(api->get_multiplayer_peer(), owner)) {
			// The owner has left (or is not here yet): there is nobody to simulate, and nothing is "missed".
			input_buffer.clear();
			last_input.clear();
			return;
		}
		window_ticks++;
		Array *found = input_buffer.getptr(p_tick);
		if (found) {
			input = *found;
			last_input = input;
		} else {
			// No input in time: the player keeps doing what they did.
			input = last_input;
			window_missed++;
			stat_missed_inputs++;
			if (input.is_empty()) {
				return;
			}
		}
		// Inputs that are already used are never needed again.
		LocalVector<int64_t> old;
		for (const KeyValue<int64_t, Array> &E : input_buffer) {
			if (E.key <= p_tick) {
				old.push_back(E.key);
			}
		}
		for (int64_t k : old) {
			input_buffer.erase(k);
		}
	}
	simulating_tick = p_tick;
	_simulate(target, input, p_delta);
	simulating_tick = -1;
	last_processed_tick = p_tick;
	if (!local_owner && (p_tick % state_send_interval) == 0) {
		int64_t newest = p_tick;
		for (const KeyValue<int64_t, Array> &E : input_buffer) {
			newest = MAX(newest, E.key);
		}
		const int ahead = int(CLAMP(newest - p_tick, int64_t(0), int64_t(255)));
		const int missed = int(CLAMP(window_missed, int64_t(0), int64_t(255)));
		// A tick that had to be repeated is at least one tick too late; an input that arrived late says how many.
		const int late = int(CLAMP(MAX(window_late, window_missed > 0 ? int64_t(1) : int64_t(0)), int64_t(0), int64_t(255)));
		window_missed = 0;
		window_late = 0;
		const Array state = _capture_state(target);
		Ref<NetBitWriter> w;
		w.instantiate();
		state_schema->encode_into(w.ptr(), state);
		rpc_id(owner, SNAME("_net_state"), p_tick, w->get_bytes(), ahead, missed, late);
	}
}

void NetPredictor::_net_input(const PackedByteArray &p_packet) {
	Ref<MultiplayerAPI> api = get_multiplayer();
	ERR_FAIL_COND(api.is_null());
	// Only the owner may send the inputs of this character, and only to the server.
	if (api->get_remote_sender_id() != _get_owner() || !NetClock::get_active() || !NetClock::get_active()->is_server_clock()) {
		stat_rejected_inputs++;
		return;
	}
	if (!schemas_ready) {
		// The server learns the shape of the inputs from the target's own _net_gather_input() on first use; ask it.
		Node *target = _get_target();
		if (!target || !target->has_method(SNAME("_net_gather_input"))) {
			return;
		}
		const Variant v = target->call(SNAME("_net_gather_input"));
		if (v.get_type() != Variant::DICTIONARY || !_ensure_schemas(v)) {
			return;
		}
	}
	Ref<NetBitReader> r;
	r.instantiate();
	r->set_bytes(p_packet);
	const uint64_t newest = r->read_varint();
	const uint64_t count = r->read_varint();
	if (!r->is_valid() || count == 0 || count > uint64_t(INPUTS_PER_PACKET) || newest > uint64_t(INT64_MAX >> 4)) {
		stat_rejected_inputs++;
		return;
	}
	const int64_t server_tick = NetClock::get_active()->get_tick();
	for (uint64_t k = 0; k < count; k++) {
		const int64_t tick = int64_t(newest) - int64_t(count - 1 - k);
		const Array input = input_schema->decode_from(r.ptr());
		if (!r->is_valid()) {
			stat_rejected_inputs++;
			return;
		}
		if (input.is_empty()) {
			continue;
		}
		if (tick <= last_processed_tick) {
			if (k == count - 1) {
				stat_late_inputs++; // The newest input of the packet came too late: the lead of the client must grow.
				window_late = MAX(window_late, last_processed_tick - tick + 1);
			}
			continue;
		}
		if (tick > server_tick + MAX_AHEAD_TICKS) {
			stat_rejected_inputs++; // Too far in the future: not an honest client.
			continue;
		}
		if (!input_buffer.has(tick)) {
			input_buffer[tick] = input;
		}
	}
	// Keep the buffer small even if a client sends a lot.
	while (input_buffer.size() > MAX_AHEAD_TICKS + 8) {
		int64_t oldest = INT64_MAX;
		for (const KeyValue<int64_t, Array> &E : input_buffer) {
			oldest = MIN(oldest, E.key);
		}
		input_buffer.erase(oldest);
	}
}

void NetPredictor::_net_state(int64_t p_tick, const PackedByteArray &p_bytes, int p_ahead, int p_missed, int p_late) {
	Node *target = _get_target();
	NetClock *clock = NetClock::get_active();
	if (!target || !clock || clock->is_server_clock() || !schemas_ready) {
		return;
	}
	if (p_tick <= last_ack_tick) {
		return; // An old packet that arrived late.
	}
	Ref<NetBitReader> r;
	r.instantiate();
	r->set_bytes(p_bytes);
	const Array server_state = state_schema->decode_from(r.ptr());
	if (!r->is_valid() || server_state.size() != state_properties.size()) {
		ERR_PRINT_ONCE("NetPredictor: the state from the server could not be read. The server and the client must be the same build and use the same state_properties, state_schema and use_world_position.");
		return;
	}
	last_ack_tick = p_tick;

	// The server tells how early its inputs arrive: adjust how far this client runs ahead.
	if (p_late > 0 || p_missed > 0) {
		// Run ahead by as many ticks as the inputs were late (at once, not one tick per report: at the start of a
		// connection that would take a second during which the server repeats inputs and the character jumps).
		clock->set_lead_adjust(clock->get_lead_adjust() + CLAMP(p_late, 1, 10));
		early_reports = 0;
	} else if (p_ahead > 6) {
		if (++early_reports >= 10) {
			clock->set_lead_adjust(clock->get_lead_adjust() - 1);
			early_reports = 0;
		}
	} else {
		early_reports = 0;
	}

	// Find our guess for that tick, and forget everything before it.
	int index = -1;
	for (int i = 0; i < int(history.size()); i++) {
		if (history[i].tick == p_tick) {
			index = i;
			break;
		}
	}
	if (index < 0) {
		return; // No guess for that tick (older than what we kept, or we have just started).
	}
	stat_checked++;
	// A replay can end a hair away from the server's number; only a real difference is a wrong guess.
	bool same = true;
	const Array mine = history[index].state_after;
	for (int i = 0; i < server_state.size() && i < mine.size() && same; i++) {
		same = _values_close(mine[i], server_state[i], tolerance);
	}
	// Remove the frames up to and including the checked one.
	LocalVector<Frame> rest;
	for (int i = index + 1; i < int(history.size()); i++) {
		rest.push_back(history[i]);
	}
	if (same) {
		history = rest;
		return;
	}

	// Our guess was wrong: go back to the server's state and play the inputs since then again.
	const Variant before = target->get(position_property);
	_apply_state(target, server_state);
	const double dt = clock->get_tick_duration();
	for (Frame &f : rest) {
		simulating_tick = f.tick;
		_simulate(target, f.input, dt);
		simulating_tick = -1;
		f.state_after = _capture_state(target);
		stat_replayed_ticks++;
	}
	history = rest;
	stat_corrections++;
	const Variant after = target->get(position_property);
	Vector3 error;
	double error_length = 0.0;
	if (before.get_type() == Variant::VECTOR3 && after.get_type() == Variant::VECTOR3) {
		error = Vector3(before) - Vector3(after);
		visual_offset_is_2d = false;
	} else if (before.get_type() == Variant::VECTOR2 && after.get_type() == Variant::VECTOR2) {
		const Vector2 e = Vector2(before) - Vector2(after);
		error = Vector3(e.x, e.y, 0);
		visual_offset_is_2d = true;
	}
	error_length = error.length();
	stat_last_error = error_length;
	stat_max_error = MAX(stat_max_error, error_length);
	if (correction_smoothing > 0.0 && error_length <= snap_distance && !visual_path.is_empty()) {
		_set_visual_offset(visual_offset + error);
	} else {
		_set_visual_offset(Vector3());
	}
	emit_signal(SNAME("corrected"), error_length);
}

void NetPredictor::_set_visual_offset(const Vector3 &p_offset) {
	visual_offset = p_offset;
	Node *visual = visual_path.is_empty() || !is_inside_tree() ? nullptr : get_node_or_null(visual_path);
	if (!visual) {
		return;
	}
	// The picture hangs below the character. It is moved back to where the character was drawn before the
	// correction and then glides to its place.
	const Variant pos = visual->get(SNAME("position"));
	if (!visual_base_known) {
		if (pos.get_type() == Variant::VECTOR2) {
			visual_base = Vector3(Vector2(pos).x, Vector2(pos).y, 0);
		} else if (pos.get_type() == Variant::VECTOR3) {
			visual_base = pos;
		} else {
			return;
		}
		visual_base_known = true;
	}
	if (pos.get_type() == Variant::VECTOR2) {
		visual->set(SNAME("position"), Vector2(visual_base.x + p_offset.x, visual_base.y + p_offset.y));
	} else if (pos.get_type() == Variant::VECTOR3) {
		visual->set(SNAME("position"), visual_base + p_offset);
	}
}

void NetPredictor::_apply_visual_offset(double p_delta) {
	if (visual_path.is_empty()) {
		return;
	}
	if (visual_offset.length_squared() < 1e-8) {
		if (visual_offset != Vector3()) {
			_set_visual_offset(Vector3());
		}
		return;
	}
	const double k = correction_smoothing > 0.0 ? Math::exp(-p_delta / correction_smoothing) : 0.0;
	_set_visual_offset(visual_offset * real_t(k));
}

Dictionary NetPredictor::get_statistics() const {
	Dictionary d;
	d["checked"] = stat_checked;
	d["corrections"] = stat_corrections;
	d["replayed_ticks"] = stat_replayed_ticks;
	d["last_error"] = stat_last_error;
	d["max_error"] = stat_max_error;
	d["missed_inputs"] = stat_missed_inputs;
	d["late_inputs"] = stat_late_inputs;
	d["rejected_inputs"] = stat_rejected_inputs;
	return d;
}

void NetPredictor::reset_statistics() {
	stat_corrections = stat_checked = stat_replayed_ticks = stat_missed_inputs = stat_late_inputs = stat_rejected_inputs = 0;
	stat_last_error = stat_max_error = 0.0;
}

void NetPredictor::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			if (!Engine::get_singleton()->is_editor_hint()) {
				set_physics_process_internal(true);
				set_process_internal(true);
			}
		} break;
		case NOTIFICATION_EXIT_TREE: {
			set_physics_process_internal(false);
			set_process_internal(false);
		} break;
		case NOTIFICATION_INTERNAL_PROCESS: {
			// With physics interpolation the picture is moved in the physics frame instead (see below), so that
			// the interpolation can smooth it like the character; moved here it would only change once per tick.
			if (!SceneTree::is_fti_enabled()) {
				_apply_visual_offset(get_process_delta_time());
			}
		} break;
		case NOTIFICATION_INTERNAL_PHYSICS_PROCESS: {
			if (SceneTree::is_fti_enabled()) {
				_apply_visual_offset(get_physics_process_delta_time());
			}
			NetClock *clock = NetClock::get_active();
			if (!clock || !clock->is_synchronized()) {
				return;
			}
			const int64_t tick = clock->get_tick();
			if (last_tick < 0 || tick - last_tick > 8) {
				last_tick = tick - 1; // First time, or after a stall: do not run a long catch-up.
				history.clear();
				last_ack_tick = -1;
				if (!clock->is_server_clock() && clock->get_lead_adjust() < INITIAL_LEAD_ADJUST) {
					// Until the server has said how early its inputs come, run a little further ahead than the
					// measured delay suggests; it is better to be early (the server takes it down again) than late
					// (the server repeats inputs and the character jumps).
					clock->set_lead_adjust(INITIAL_LEAD_ADJUST);
				}
			}
			Ref<MultiplayerAPI> api = get_multiplayer();
			const bool connected = api.is_valid() && api->has_multiplayer_peer();
			while (last_tick < tick) {
				last_tick++;
				const double dt = clock->get_tick_duration();
				if (clock->is_server_clock()) {
					_server_tick(last_tick, dt);
				} else if (connected && _get_owner() == api->get_unique_id()) {
					_client_tick(last_tick, dt);
				}
			}
		} break;
	}
}
