/**************************************************************************/
/*  net_replicator.h                                                      */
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

#include "net_state_schema.h"

#include "core/templates/hash_map.h"
#include "core/templates/local_vector.h"
#include "scene/main/node.h"

// Sends the state of many objects from the server to every client in few bytes.
//
// Each client gets only what it needs: objects near it (interest), as a difference to the last state the client
// confirmed (delta), packed to the exactness the schema asks for (quantization), within a bandwidth budget.
// Add one replicator with the same name and path on the server and the clients, give it a schema and the matching
// property names, and register each object (a node at the same path on both sides) with register_entity().
class NetReplicator : public Node {
	GDCLASS(NetReplicator, Node);

public:
	static constexpr int MAX_PEER_SENT = 128;
	static constexpr int RECV_RING = 32;
	static constexpr int MAX_LEAVE = 64;
	static constexpr int MAX_ENTITIES_PER_PACKET = 1024;

private:
	struct Entity {
		ObjectID node;
		bool always_relevant = false;
	};

	struct SentPacket {
		uint32_t seq = 0;
		int64_t tick = 0;
		LocalVector<uint32_t> ids;
		LocalVector<Array> states;
	};

	struct PeerEntity {
		int64_t acked_tick = 0;
		Array acked_state;
		Array last_sent_state;
		int64_t last_sent_tick = 0;
		bool in_range = false;
	};

	struct Peer {
		uint32_t next_seq = 1;
		HashMap<uint32_t, PeerEntity> entities;
		LocalVector<SentPacket> sent;
		bool has_view_position = false;
		Variant view_position;
		int64_t view_entity = -1;
		double budget = 0.0;
	};

	struct RecvState {
		int64_t tick = 0;
		Array state;
	};

	struct RecvEntity {
		LocalVector<RecvState> ring;
		int64_t last_applied_tick = 0;
	};

	Ref<NetStateSchema> schema;
	PackedStringArray properties;
	int send_rate = 20;
	double interest_radius = 0.0;
	String position_property = "position";
	int bandwidth_limit = 0;
	int max_packet_bytes = 1100;
	int max_baseline_age_ticks = 90;

	HashMap<uint32_t, Entity> entities;
	HashMap<int, Peer> peers;
	int64_t last_send_tick = -1000000;

	HashMap<uint32_t, RecvEntity> received;
	uint32_t recv_latest_seq = 0;
	uint64_t recv_mask = 0;
	bool ack_pending = false;
	LocalVector<int32_t> failed_ids;
	int64_t last_ack_tick = -1;

	int64_t stat_bytes_sent = 0;
	int64_t stat_packets_sent = 0;
	int64_t stat_states_sent = 0;
	int64_t stat_states_skipped = 0;
	int64_t stat_bytes_received = 0;
	int64_t stat_states_received = 0;
	int64_t stat_states_failed = 0;

	struct Comparator {
		template <typename T>
		bool operator()(const T &p_a, const T &p_b) const {
			return p_a.stale == p_b.stale ? p_a.index < p_b.index : p_a.stale > p_b.stale;
		}
	};

	Vector<Vector<StringName>> _property_paths() const;
	Node *_get_entity_node(uint32_t p_id) const;
	Array _read_values(Node *p_node) const;
	Variant _read_position(Node *p_node) const;
	static bool _distance(const Variant &p_a, const Variant &p_b, double &r_distance);
	bool _is_relevant(const Peer &p_peer, uint32_t p_id, const Variant &p_position, bool p_in_range) const;
	void _server_send(int64_t p_tick, int p_tick_rate);
	void _send_packet(int p_peer, Peer &p_state, const Ref<NetBitWriter> &p_writer, SentPacket &p_packet);
	void _apply_state(uint32_t p_id, int64_t p_tick, const Array &p_state, double p_tick_rate);
	void _client_ack();
	void _refresh_peers();

	void _net_state(const PackedByteArray &p_packet);
	void _net_ack(int64_t p_seq, int64_t p_mask, const PackedInt32Array &p_failed);

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	void set_schema(const Ref<NetStateSchema> &p_schema);
	Ref<NetStateSchema> get_schema() const { return schema; }
	void set_properties(const PackedStringArray &p_properties);
	PackedStringArray get_properties() const { return properties; }
	void set_send_rate(int p_rate);
	int get_send_rate() const { return send_rate; }
	void set_interest_radius(double p_radius);
	double get_interest_radius() const { return interest_radius; }
	void set_position_property(const String &p_property);
	String get_position_property() const { return position_property; }
	void set_bandwidth_limit(int p_bytes_per_second);
	int get_bandwidth_limit() const { return bandwidth_limit; }
	void set_max_packet_bytes(int p_bytes);
	int get_max_packet_bytes() const { return max_packet_bytes; }

	int register_entity(Node *p_node, int p_id = -1, bool p_always_relevant = false);
	void unregister_entity(Node *p_node);
	int get_entity_id(Node *p_node) const;
	void set_peer_view_position(int p_peer, const Variant &p_position);
	void set_peer_view_entity(int p_peer, int p_entity_id);
	Dictionary get_statistics() const;
	void reset_statistics();

	NetReplicator();
};
