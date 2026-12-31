/**************************************************************************/
/*  net_replicator.cpp                                                    */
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

#include "net_replicator.h"

#include "net_clock.h"
#include "net_interpolator.h"
#include "net_simulated_peer.h"
#include "net_world.h"

#include "core/config/engine.h"
#include "core/object/class_db.h"
#include "scene/main/multiplayer_api.h"
#include "scene/main/multiplayer_peer.h"

void NetReplicator::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_schema", "schema"), &NetReplicator::set_schema);
	ClassDB::bind_method(D_METHOD("get_schema"), &NetReplicator::get_schema);
	ClassDB::bind_method(D_METHOD("set_properties", "properties"), &NetReplicator::set_properties);
	ClassDB::bind_method(D_METHOD("get_properties"), &NetReplicator::get_properties);
	ClassDB::bind_method(D_METHOD("set_send_rate", "rate"), &NetReplicator::set_send_rate);
	ClassDB::bind_method(D_METHOD("get_send_rate"), &NetReplicator::get_send_rate);
	ClassDB::bind_method(D_METHOD("set_interest_radius", "radius"), &NetReplicator::set_interest_radius);
	ClassDB::bind_method(D_METHOD("get_interest_radius"), &NetReplicator::get_interest_radius);
	ClassDB::bind_method(D_METHOD("set_position_property", "property"), &NetReplicator::set_position_property);
	ClassDB::bind_method(D_METHOD("get_position_property"), &NetReplicator::get_position_property);
	ClassDB::bind_method(D_METHOD("set_bandwidth_limit", "bytes_per_second"), &NetReplicator::set_bandwidth_limit);
	ClassDB::bind_method(D_METHOD("get_bandwidth_limit"), &NetReplicator::get_bandwidth_limit);
	ClassDB::bind_method(D_METHOD("set_max_packet_bytes", "bytes"), &NetReplicator::set_max_packet_bytes);
	ClassDB::bind_method(D_METHOD("get_max_packet_bytes"), &NetReplicator::get_max_packet_bytes);

	ClassDB::bind_method(D_METHOD("register_entity", "node", "id", "always_relevant"), &NetReplicator::register_entity, DEFVAL(-1), DEFVAL(false));
	ClassDB::bind_method(D_METHOD("unregister_entity", "node"), &NetReplicator::unregister_entity);
	ClassDB::bind_method(D_METHOD("get_entity_id", "node"), &NetReplicator::get_entity_id);
	ClassDB::bind_method(D_METHOD("set_peer_view_position", "peer", "position"), &NetReplicator::set_peer_view_position);
	ClassDB::bind_method(D_METHOD("set_peer_view_entity", "peer", "entity_id"), &NetReplicator::set_peer_view_entity);
	ClassDB::bind_method(D_METHOD("get_statistics"), &NetReplicator::get_statistics);
	ClassDB::bind_method(D_METHOD("reset_statistics"), &NetReplicator::reset_statistics);

	ClassDB::bind_method(D_METHOD("_net_state", "packet"), &NetReplicator::_net_state);
	ClassDB::bind_method(D_METHOD("_net_ack", "seq", "mask", "failed"), &NetReplicator::_net_ack);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "schema", PROPERTY_HINT_RESOURCE_TYPE, "NetStateSchema"), "set_schema", "get_schema");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "properties"), "set_properties", "get_properties");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "send_rate", PROPERTY_HINT_RANGE, "1,120,1,suffix:Hz"), "set_send_rate", "get_send_rate");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "interest_radius", PROPERTY_HINT_RANGE, "0,100000,0.1,or_greater,suffix:m"), "set_interest_radius", "get_interest_radius");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "position_property"), "set_position_property", "get_position_property");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "bandwidth_limit", PROPERTY_HINT_RANGE, "0,10000000,100,or_greater,suffix:B/s"), "set_bandwidth_limit", "get_bandwidth_limit");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_packet_bytes", PROPERTY_HINT_RANGE, "200,1400,1,suffix:B"), "set_max_packet_bytes", "get_max_packet_bytes");

	ADD_SIGNAL(MethodInfo("entity_updated", PropertyInfo(Variant::INT, "entity_id"), PropertyInfo(Variant::ARRAY, "values")));
	ADD_SIGNAL(MethodInfo("entity_left", PropertyInfo(Variant::INT, "entity_id")));
}

NetReplicator::NetReplicator() {
	Dictionary state_config;
	state_config["rpc_mode"] = MultiplayerAPI::RPC_MODE_AUTHORITY;
	state_config["transfer_mode"] = MultiplayerPeer::TRANSFER_MODE_UNRELIABLE;
	state_config["call_local"] = false;
	state_config["channel"] = 0;
	rpc_config(SNAME("_net_state"), state_config);
	Dictionary ack_config = state_config.duplicate();
	ack_config["rpc_mode"] = MultiplayerAPI::RPC_MODE_ANY_PEER;
	rpc_config(SNAME("_net_ack"), ack_config);
	set_physics_process_priority(-900); // After the clock counted the tick, before game code.
}

void NetReplicator::set_schema(const Ref<NetStateSchema> &p_schema) {
	schema = p_schema;
}

void NetReplicator::set_properties(const PackedStringArray &p_properties) {
	properties = p_properties;
}

void NetReplicator::set_send_rate(int p_rate) {
	send_rate = CLAMP(p_rate, 1, 120);
}

void NetReplicator::set_interest_radius(double p_radius) {
	interest_radius = MAX(0.0, p_radius);
}

void NetReplicator::set_position_property(const String &p_property) {
	position_property = p_property;
}

void NetReplicator::set_bandwidth_limit(int p_bytes_per_second) {
	bandwidth_limit = MAX(0, p_bytes_per_second);
}

void NetReplicator::set_max_packet_bytes(int p_bytes) {
	max_packet_bytes = CLAMP(p_bytes, 200, 1400);
}

Vector<Vector<StringName>> NetReplicator::_property_paths() const {
	Vector<Vector<StringName>> paths;
	for (const String &s : properties) {
		paths.push_back(NodePath(String(":") + s).get_as_property_path().get_subnames());
	}
	return paths;
}

Node *NetReplicator::_get_entity_node(uint32_t p_id) const {
	const Entity *e = entities.getptr(p_id);
	return e ? Object::cast_to<Node>(ObjectDB::get_instance(e->node)) : nullptr;
}

int NetReplicator::register_entity(Node *p_node, int p_id, bool p_always_relevant) {
	ERR_FAIL_NULL_V(p_node, -1);
	ERR_FAIL_COND_V_MSG(!is_inside_tree() || !p_node->is_inside_tree(), -1, "NetReplicator.register_entity: the replicator and the node must be in the scene tree.");
	ERR_FAIL_COND_V_MSG(schema.is_null(), -1, "NetReplicator: set a schema before registering entities.");
	ERR_FAIL_COND_V_MSG(properties.size() != schema->get_field_count(), -1, vformat("NetReplicator: the schema has %d fields but %d property names are set.", schema->get_field_count(), properties.size()));
	uint32_t id;
	if (p_id >= 0) {
		id = uint32_t(p_id);
	} else {
		// Both sides call register_entity() for the node at the same path, so the same number comes out.
		id = uint32_t(String(get_path_to(p_node)).hash() & 0x7FFFFFFF);
		if (id == 0) {
			id = 1;
		}
	}
	Entity *existing = entities.getptr(id);
	if (existing) {
		ERR_FAIL_COND_V_MSG(existing->node != p_node->get_instance_id() && ObjectDB::get_instance(existing->node), -1, vformat("NetReplicator: entity id %d is already used by another node (pass a different id).", id));
	}
	Entity e;
	e.node = p_node->get_instance_id();
	e.always_relevant = p_always_relevant;
	entities[id] = e;
	// A NetInterpolator next to the node shows the received states smoothly.
	for (int i = 0; i < p_node->get_child_count(); i++) {
		NetInterpolator *interp = Object::cast_to<NetInterpolator>(p_node->get_child(i));
		if (interp) {
			interp->set_properties(properties);
			interp->set_synchronizer_path(NodePath());
		}
	}
	return int(id);
}

void NetReplicator::unregister_entity(Node *p_node) {
	ERR_FAIL_NULL(p_node);
	const int id = get_entity_id(p_node);
	if (id >= 0) {
		entities.erase(uint32_t(id));
	}
}

int NetReplicator::get_entity_id(Node *p_node) const {
	ERR_FAIL_NULL_V(p_node, -1);
	for (const KeyValue<uint32_t, Entity> &E : entities) {
		if (E.value.node == p_node->get_instance_id()) {
			return int(E.key);
		}
	}
	return -1;
}

void NetReplicator::set_peer_view_position(int p_peer, const Variant &p_position) {
	Peer &p = peers[p_peer];
	p.has_view_position = true;
	p.view_position = p_position;
	p.view_entity = -1;
}

void NetReplicator::set_peer_view_entity(int p_peer, int p_entity_id) {
	Peer &p = peers[p_peer];
	p.view_entity = p_entity_id;
	p.has_view_position = false;
}

Array NetReplicator::_read_values(Node *p_node) const {
	const Vector<Vector<StringName>> paths = _property_paths();
	Array values;
	values.resize(paths.size());
	for (int i = 0; i < paths.size(); i++) {
		bool valid = false;
		values[i] = p_node->get_indexed(paths[i], &valid);
		if (!valid) {
			ERR_PRINT_ONCE(vformat("NetReplicator: property '%s' not found on '%s'.", properties[i], p_node->get_name()));
		} else if (schema.is_valid() && schema->get_field_type(i) == NetStateSchema::FIELD_WORLD_POSITION && values[i].get_type() == Variant::VECTOR3) {
			// A world position field on a Vector3 property (large worlds): send the exact position of the node.
			const Variant exact = NetWorld::exact_position(p_node, properties[i]);
			if (NetWorld::is_world_position(exact)) {
				values[i] = exact;
			}
		}
	}
	return values;
}

Variant NetReplicator::_read_position(Node *p_node) const {
	bool valid = false;
	const Variant v = p_node->get_indexed(NodePath(String(":") + position_property).get_as_property_path().get_subnames(), &valid);
	if (valid && v.get_type() == Variant::VECTOR3 && schema.is_valid()) {
		const int index = properties.find(position_property);
		if (index >= 0 && index < schema->get_field_count() && schema->get_field_type(index) == NetStateSchema::FIELD_WORLD_POSITION) {
			const Variant exact = NetWorld::exact_position(p_node, position_property);
			if (NetWorld::is_world_position(exact)) {
				return exact;
			}
		}
	}
	return valid ? v : Variant();
}

bool NetReplicator::_distance(const Variant &p_a, const Variant &p_b, double &r_distance) {
	if (p_a.get_type() == Variant::VECTOR3 && p_b.get_type() == Variant::VECTOR3) {
		r_distance = Vector3(p_a).distance_to(Vector3(p_b));
		return true;
	}
	if (p_a.get_type() == Variant::VECTOR2 && p_b.get_type() == Variant::VECTOR2) {
		r_distance = Vector2(p_a).distance_to(Vector2(p_b));
		return true;
	}
	if (p_a.get_type() == Variant::OBJECT && p_b.get_type() == Variant::OBJECT) {
		// Exact world positions.
		Object *a = p_a;
		if (a && a->has_method(SNAME("distance_to"))) {
			const Variant arg = p_b;
			const Variant *args[1] = { &arg };
			Callable::CallError err;
			const Variant d = a->callp(SNAME("distance_to"), args, 1, err);
			if (err.error == Callable::CallError::CALL_OK && (d.get_type() == Variant::FLOAT || d.get_type() == Variant::INT)) {
				r_distance = d;
				return true;
			}
		}
	}
	return false;
}

bool NetReplicator::_is_relevant(const Peer &p_peer, uint32_t p_id, const Variant &p_position, bool p_in_range) const {
	if (interest_radius <= 0.0) {
		return true;
	}
	const Entity *e = entities.getptr(p_id);
	if (!e || e->always_relevant) {
		return true;
	}
	Variant view;
	if (p_peer.has_view_position) {
		view = p_peer.view_position;
	} else if (p_peer.view_entity >= 0) {
		Node *n = _get_entity_node(uint32_t(p_peer.view_entity));
		if (n) {
			view = _read_position(n);
		}
	}
	if (view.get_type() == Variant::VECTOR3 && NetWorld::is_world_position(p_position)) {
		// The game gave a plain position and the entities are exact world positions: take it as seen from this computer's origin.
		view = NetWorld::to_world(NetWorld::find_origin(const_cast<NetReplicator *>(this)), view);
	}
	double d = 0.0;
	if (view.get_type() == Variant::NIL || !_distance(view, p_position, d)) {
		return true; // Without a known view point (or a comparable position) everything is sent.
	}
	// Leaving takes a little more than entering, so objects at the border do not flicker.
	return d <= interest_radius * (p_in_range ? 1.15 : 1.0);
}

void NetReplicator::_refresh_peers() {
	Ref<MultiplayerAPI> api = get_multiplayer();
	if (api.is_null()) {
		return;
	}
	const Vector<int> ids = api->get_peer_ids();
	for (int id : ids) {
		if (!peers.has(id)) {
			peers[id] = Peer();
		}
	}
	LocalVector<int> gone;
	for (const KeyValue<int, Peer> &E : peers) {
		if (!ids.has(E.key)) {
			gone.push_back(E.key);
		}
	}
	for (int id : gone) {
		peers.erase(id);
	}
}

void NetReplicator::_send_packet(int p_peer, Peer &p_state, const Ref<NetBitWriter> &p_writer, SentPacket &p_packet) {
	p_writer->write_bool(false); // End of the states.
	const PackedByteArray bytes = p_writer->get_bytes();
	p_state.sent.push_back(p_packet);
	while (p_state.sent.size() > uint32_t(MAX_PEER_SENT)) {
		p_state.sent.remove_at(0);
	}
	rpc_id(p_peer, SNAME("_net_state"), bytes);
	stat_bytes_sent += bytes.size();
	stat_packets_sent++;
}

void NetReplicator::_server_send(int64_t p_tick, int p_tick_rate) {
	ERR_FAIL_COND(schema.is_null());
	_refresh_peers();
	// Forget objects that were deleted.
	LocalVector<uint32_t> dead;
	for (const KeyValue<uint32_t, Entity> &E : entities) {
		if (!ObjectDB::get_instance(E.value.node)) {
			dead.push_back(E.key);
		}
	}
	for (uint32_t id : dead) {
		entities.erase(id);
	}

	struct Current {
		uint32_t id;
		Array values;
		Variant position;
	};
	LocalVector<Current> current;
	for (const KeyValue<uint32_t, Entity> &E : entities) {
		Node *n = Object::cast_to<Node>(ObjectDB::get_instance(E.value.node));
		if (!n || !n->is_inside_tree()) {
			continue;
		}
		Current c;
		c.id = E.key;
		c.values = _read_values(n);
		c.position = interest_radius > 0.0 ? _read_position(n) : Variant();
		current.push_back(c);
	}

	for (KeyValue<int, Peer> &P : peers) {
		Peer &peer = P.value;
		if (!NetSimulatedPeer::can_send_to(get_multiplayer()->get_multiplayer_peer(), P.key)) {
			continue; // Just kicked or leaving: nothing can be sent to it any more.
		}
		struct Candidate {
			uint32_t index;
			int64_t stale;
		};
		LocalVector<Candidate> todo;
		LocalVector<uint32_t> leaving;
		for (uint32_t i = 0; i < current.size(); i++) {
			PeerEntity &pe = peer.entities[current[i].id];
			const bool relevant = _is_relevant(peer, current[i].id, current[i].position, pe.in_range);
			if (!relevant) {
				if (pe.in_range) {
					pe.in_range = false;
					pe.acked_tick = 0;
					pe.acked_state.clear();
					pe.last_sent_tick = 0;
					pe.last_sent_state.clear();
					leaving.push_back(current[i].id);
				}
				continue;
			}
			// An object that did not change since the client confirmed it is not sent again (a short heartbeat
			// keeps it alive and lets a lost update repair itself).
			// Unconfirmed states are repeated sooner (four times per second) than confirmed ones (once per second).
			const int64_t quiet = pe.acked_tick == pe.last_sent_tick ? p_tick_rate : MAX(1, p_tick_rate / 4);
			if (pe.in_range && pe.last_sent_tick != 0 && p_tick - pe.last_sent_tick < quiet && schema->values_equal(current[i].values, pe.last_sent_state)) {
				stat_states_skipped++;
				continue;
			}
			Candidate c;
			c.index = i;
			c.stale = p_tick - pe.last_sent_tick;
			todo.push_back(c);
		}
		// Objects that were not sent for the longest time first, so a bandwidth limit starves nobody.
		todo.sort_custom<Comparator>();
		if (todo.is_empty() && leaving.is_empty()) {
			continue;
		}

		const double per_send = double(bandwidth_limit) / send_rate;
		peer.budget = MIN(peer.budget + per_send, MAX(per_send * 2.0, 200.0));
		const bool limited = bandwidth_limit > 0;
		double spent = 0.0;

		Ref<NetBitWriter> w;
		SentPacket packet;
		bool open = false;
		bool first_packet = true;
		auto begin_packet = [&]() {
			w.instantiate();
			packet = SentPacket();
			packet.seq = peer.next_seq++;
			packet.tick = p_tick;
			w->write_varint(packet.seq);
			w->write_varint(uint64_t(p_tick));
			// The list of objects that left the client's range goes into the first packet of the tick.
			const int n = first_packet ? int(MIN(leaving.size(), uint32_t(MAX_LEAVE))) : 0;
			w->write_varint(uint64_t(n));
			for (int k = 0; k < n; k++) {
				w->write_varint(leaving[k]);
			}
			first_packet = false;
			open = true;
		};
		if (!leaving.is_empty()) {
			begin_packet();
		}
		uint32_t sent_in_packet = 0;
		uint32_t sent_total = 0;
		for (const Candidate &c : todo) {
			const Current &cur = current[c.index];
			PeerEntity &pe = peer.entities[cur.id];
			// Delta against the confirmed state, if the client still has it.
			Array baseline;
			int64_t baseline_tick = 0;
			if (pe.acked_tick != 0 && !pe.acked_state.is_empty() && p_tick - pe.acked_tick <= max_baseline_age_ticks) {
				baseline = pe.acked_state;
				baseline_tick = pe.acked_tick;
			}
			Ref<NetBitWriter> rec;
			rec.instantiate();
			rec->write_bool(true);
			rec->write_varint(cur.id);
			rec->write_varint(uint64_t(baseline_tick));
			if (!schema->encode_into(rec.ptr(), cur.values, baseline)) {
				continue;
			}
			// Stop when the budget is used up (the first state of a send always goes, so nothing starves).
			if (limited && sent_total > 0 && spent + (open ? double((w->get_bit_count() + 7) / 8) : 0.0) + double((rec->get_bit_count() + 7) / 8) > peer.budget) {
				break;
			}
			if (open && (w->get_bit_count() + rec->get_bit_count() + 1 > int64_t(max_packet_bytes) * 8 || sent_in_packet >= uint32_t(MAX_ENTITIES_PER_PACKET))) {
				const int64_t before = stat_bytes_sent;
				_send_packet(P.key, peer, w, packet);
				spent += double(stat_bytes_sent - before);
				open = false;
				sent_in_packet = 0;
			}
			if (!open) {
				begin_packet();
			}
			w->append(rec.ptr());
			packet.ids.push_back(cur.id);
			packet.states.push_back(schema->quantize(cur.values));
			sent_in_packet++;
			sent_total++;
			stat_states_sent++;
			pe.last_sent_tick = p_tick;
			pe.last_sent_state = packet.states[packet.states.size() - 1];
			pe.in_range = true;
		}
		if (open) {
			const int64_t before = stat_bytes_sent;
			_send_packet(P.key, peer, w, packet);
			spent += double(stat_bytes_sent - before);
		}
		if (limited) {
			peer.budget = MAX(0.0, peer.budget - spent);
		}
	}
}

void NetReplicator::_net_ack(int64_t p_seq, int64_t p_mask, const PackedInt32Array &p_failed) {
	Ref<MultiplayerAPI> api = get_multiplayer();
	ERR_FAIL_COND(api.is_null());
	Peer *peer = peers.getptr(api->get_remote_sender_id());
	if (!peer || p_seq <= 0 || p_seq >= int64_t(peer->next_seq)) {
		return; // Not a packet we sent.
	}
	const uint32_t latest = uint32_t(p_seq);
	auto confirm = [&](uint32_t p_confirmed_seq) {
		for (const SentPacket &sp : peer->sent) {
			if (sp.seq != p_confirmed_seq) {
				continue;
			}
			for (uint32_t i = 0; i < sp.ids.size(); i++) {
				PeerEntity *pe = peer->entities.getptr(sp.ids[i]);
				// Only if the object is still in range and this is newer than what we know.
				if (pe && pe->in_range && sp.tick > pe->acked_tick) {
					pe->acked_tick = sp.tick;
					pe->acked_state = sp.states[i];
				}
			}
			return;
		}
	};
	confirm(latest);
	for (int i = 0; i < 32; i++) {
		if ((uint64_t(p_mask) >> i) & 1) {
			if (latest > uint32_t(i + 1)) {
				confirm(latest - 1 - i);
			}
		}
	}
	// The client could not read these (it lacks the state they were made against): send them in full next time.
	const int n = MIN(p_failed.size(), 64);
	for (int i = 0; i < n; i++) {
		PeerEntity *pe = peer->entities.getptr(uint32_t(p_failed[i]));
		if (pe) {
			pe->acked_tick = 0;
			pe->acked_state.clear();
		}
	}
}

void NetReplicator::_net_state(const PackedByteArray &p_packet) {
	if (schema.is_null() || NetClock::get_active() == nullptr) {
		return;
	}
	stat_bytes_received += p_packet.size();
	Ref<NetBitReader> r;
	r.instantiate();
	r->set_bytes(p_packet);
	const uint64_t seq = r->read_varint();
	const uint64_t tick = r->read_varint();
	const uint64_t leave_count = r->read_varint();
	if (!r->is_valid() || seq == 0 || seq > UINT32_MAX || tick > uint64_t(INT64_MAX >> 2) || leave_count > uint64_t(MAX_LEAVE)) {
		return;
	}
	LocalVector<uint32_t> leaves;
	for (uint64_t i = 0; i < leave_count; i++) {
		const uint64_t id = r->read_varint();
		if (id > INT32_MAX) {
			return;
		}
		leaves.push_back(uint32_t(id));
	}
	const double tick_rate = NetClock::get_active()->get_tick_rate();

	struct Decoded {
		uint32_t id;
		Array state;
	};
	LocalVector<Decoded> decoded;
	int count = 0;
	while (r->read_bool()) {
		if (!r->is_valid() || ++count > MAX_ENTITIES_PER_PACKET) {
			return;
		}
		const uint64_t id = r->read_varint();
		const uint64_t baseline_tick = r->read_varint();
		if (!r->is_valid() || id > INT32_MAX) {
			return;
		}
		RecvEntity &re = received[uint32_t(id)];
		Array baseline;
		if (baseline_tick != 0) {
			for (const RecvState &rs : re.ring) {
				if (rs.tick == int64_t(baseline_tick)) {
					baseline = rs.state;
					break;
				}
			}
		}
		const Array state = schema->decode_from(r.ptr(), baseline);
		if (!r->is_valid()) {
			return; // Damaged: nothing more can be trusted.
		}
		if (state.is_empty()) {
			failed_ids.push_back(int32_t(id));
			stat_states_failed++;
			continue;
		}
		Decoded d;
		d.id = uint32_t(id);
		d.state = state;
		decoded.push_back(d);
	}
	if (!r->is_valid()) {
		return;
	}
	// The packet is good: now it is used.
	if (seq > recv_latest_seq) {
		const uint64_t shift = seq - recv_latest_seq;
		recv_mask = shift >= 33 ? 0 : (shift == 0 ? recv_mask : ((recv_mask << shift) | (uint64_t(1) << (shift - 1))));
		recv_mask &= 0xFFFFFFFFULL;
		recv_latest_seq = uint32_t(seq);
	} else if (seq < recv_latest_seq && recv_latest_seq - seq <= 32) {
		recv_mask |= uint64_t(1) << (recv_latest_seq - seq - 1);
	}
	ack_pending = true;
	for (uint32_t id : leaves) {
		received.erase(id);
		emit_signal(SNAME("entity_left"), int(id));
	}
	for (const Decoded &d : decoded) {
		RecvEntity &re = received[d.id];
		RecvState rs;
		rs.tick = int64_t(tick);
		rs.state = d.state;
		re.ring.push_back(rs);
		while (re.ring.size() > uint32_t(RECV_RING)) {
			re.ring.remove_at(0);
		}
		stat_states_received++;
		_apply_state(d.id, int64_t(tick), d.state, tick_rate);
	}
}

void NetReplicator::_apply_state(uint32_t p_id, int64_t p_tick, const Array &p_state, double p_tick_rate) {
	Node *node = _get_entity_node(p_id);
	if (!node) {
		return; // Not spawned here (yet). The state stays in the ring as a baseline.
	}
	RecvEntity &re = received[p_id];
	if (p_tick <= re.last_applied_tick) {
		return; // An older packet that arrived late.
	}
	re.last_applied_tick = p_tick;
	NetInterpolator *interp = nullptr;
	for (int i = 0; i < node->get_child_count(); i++) {
		interp = Object::cast_to<NetInterpolator>(node->get_child(i));
		if (interp) {
			break;
		}
	}
	if (interp) {
		interp->push_values(p_state, double(p_tick) / p_tick_rate);
	} else {
		const Vector<Vector<StringName>> paths = _property_paths();
		for (int i = 0; i < paths.size() && i < p_state.size(); i++) {
			const Variant current = NetWorld::is_world_position(p_state[i]) ? node->get_indexed(paths[i]) : Variant();
			node->set_indexed(paths[i], NetWorld::value_for_property(node, current, p_state[i]));
		}
	}
	emit_signal(SNAME("entity_updated"), int(p_id), p_state);
}

void NetReplicator::_client_ack() {
	if (!ack_pending) {
		return;
	}
	ack_pending = false;
	PackedInt32Array failed;
	for (int32_t id : failed_ids) {
		failed.push_back(id);
	}
	failed_ids.clear();
	rpc_id(MultiplayerPeer::TARGET_PEER_SERVER, SNAME("_net_ack"), int64_t(recv_latest_seq), int64_t(recv_mask), failed);
}

Dictionary NetReplicator::get_statistics() const {
	Dictionary d;
	d["bytes_sent"] = stat_bytes_sent;
	d["packets_sent"] = stat_packets_sent;
	d["states_sent"] = stat_states_sent;
	d["states_skipped"] = stat_states_skipped;
	d["bytes_received"] = stat_bytes_received;
	d["states_received"] = stat_states_received;
	d["states_failed"] = stat_states_failed;
	return d;
}

void NetReplicator::reset_statistics() {
	stat_bytes_sent = stat_packets_sent = stat_states_sent = stat_states_skipped = 0;
	stat_bytes_received = stat_states_received = stat_states_failed = 0;
}

void NetReplicator::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			if (!Engine::get_singleton()->is_editor_hint()) {
				set_physics_process_internal(true);
			}
		} break;
		case NOTIFICATION_EXIT_TREE: {
			set_physics_process_internal(false);
		} break;
		case NOTIFICATION_INTERNAL_PHYSICS_PROCESS: {
			NetClock *clock = NetClock::get_active();
			if (!clock || schema.is_null()) {
				return;
			}
			Ref<MultiplayerAPI> api = get_multiplayer();
			if (api.is_null() || !api->has_multiplayer_peer()) {
				return;
			}
			if (api->get_multiplayer_peer()->get_connection_status() != MultiplayerPeer::CONNECTION_CONNECTED) {
				return;
			}
			const int64_t tick = clock->get_tick();
			if (clock->is_server_clock()) {
				const int every = MAX(1, int(Math::round(double(clock->get_tick_rate()) / send_rate)));
				if (tick - last_send_tick >= every) {
					last_send_tick = tick;
					_server_send(tick, clock->get_tick_rate());
				}
			} else if (tick != last_ack_tick) {
				last_ack_tick = tick;
				_client_ack();
			}
		} break;
	}
}
