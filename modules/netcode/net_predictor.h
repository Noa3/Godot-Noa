/**************************************************************************/
/*  net_predictor.h                                                       */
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

// Makes the player's own character react at once, although the server decides what really happens.
//
// The character's script has two functions: _net_gather_input() returns what the player does this tick (a
// Dictionary), and _net_simulate(input, delta) moves the character by one tick. The client runs both at once
// (prediction) and sends the inputs to the server. The server runs the same function with the same inputs, the
// one and only truth, and sends back the state. If the client's guess was wrong, it goes back to the server's state
// and plays its inputs again from there (reconciliation), and the picture follows the correction smoothly.
class NetPredictor : public Node {
	GDCLASS(NetPredictor, Node);

public:
	static constexpr int MAX_HISTORY = 256;
	static constexpr int INPUTS_PER_PACKET = 6;
	static constexpr int MAX_AHEAD_TICKS = 60;

private:
	struct Frame {
		int64_t tick = 0;
		Array input;
		Array state_after;
	};

	NodePath target_path = NodePath("..");
	NodePath visual_path;
	int owner_peer = 0;
	PackedStringArray state_properties;
	Ref<NetStateSchema> state_schema;
	Ref<NetStateSchema> input_schema;
	double value_range = 2048.0;
	double input_range = 1.0;
	int state_send_interval = 2;
	double correction_smoothing = 0.12;
	double snap_distance = 4.0;
	double tolerance = 0.005;
	String position_property = "global_position";
	bool use_world_position = true;
	bool simulate_in_cell_frame = true;
	// Large worlds: the exact position of the character (a WorldPosition), kept next to the node, whose Vector3 is only
	// a view of it from this computer's origin.
	int world_index = -1;
	Variant exact_wp;
	ObjectID origin_id;
	bool wp_unplaced = false; // set_world_position() was called before the node could be put there.
	bool in_simulation = false; // Inside _net_simulate() the node is in the frame of its cell, not at its place.

	// Common.
	int64_t last_tick = -1;
	bool schemas_ready = false;
	bool input_schema_auto = false;

	// Client.
	LocalVector<Frame> history;
	int64_t last_ack_tick = -1;
	Vector3 visual_offset;
	bool visual_offset_is_2d = false;
	Vector3 visual_base;
	bool visual_base_known = false;
	int early_reports = 0;

	// Server.
	HashMap<int64_t, Array> input_buffer;
	Array last_input;
	int64_t last_processed_tick = -1;
	int64_t simulating_tick = -1; // The tick that _net_simulate() is playing right now (also during a replay).
	int64_t window_missed = 0;
	int64_t window_late = 0; // The most ticks an input of this window came too late.
	int64_t window_ticks = 0;

	int64_t stat_corrections = 0;
	int64_t stat_checked = 0;
	int64_t stat_replayed_ticks = 0;
	int64_t stat_missed_inputs = 0;
	int64_t stat_late_inputs = 0;
	int64_t stat_rejected_inputs = 0;
	double stat_last_error = 0.0;
	double stat_max_error = 0.0;

	Node *_get_target() const;
	int _get_owner() const;
	bool _ensure_schemas(const Dictionary &p_sample_input);
	void _build_state_schema(Node *p_target);
	Array _capture_state(Node *p_target);
	static bool _values_close(const Variant &p_a, const Variant &p_b, double p_tolerance);
	void _apply_state(Node *p_target, const Array &p_state);
	Node *_get_origin();
	String _position_name() const;
	bool _read_position(Node *p_target, Vector3 &r_local) const;
	void _write_position(Node *p_target, const Vector3 &p_local) const;
	void _world_sync(Node *p_target);
	void _world_place(Node *p_target);
	void _call_simulate(Node *p_target, const Array &p_input, double p_delta);
	Array _gather_input(Node *p_target);
	void _simulate(Node *p_target, const Array &p_input, double p_delta);
	void _client_tick(int64_t p_tick, double p_delta);
	void _server_tick(int64_t p_tick, double p_delta);
	void _send_inputs(int64_t p_tick);
	void _apply_visual_offset(double p_delta);
	void _set_visual_offset(const Vector3 &p_offset);

	void _net_input(const PackedByteArray &p_packet);
	void _net_state(int64_t p_tick, const PackedByteArray &p_bytes, int p_ahead, int p_missed, int p_late);

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	void set_target_path(const NodePath &p_path) { target_path = p_path; }
	NodePath get_target_path() const { return target_path; }
	void set_visual_path(const NodePath &p_path);
	NodePath get_visual_path() const { return visual_path; }
	void set_owner_peer(int p_peer) { owner_peer = MAX(0, p_peer); }
	int get_owner_peer() const { return owner_peer; }
	void set_state_properties(const PackedStringArray &p_properties);
	PackedStringArray get_state_properties() const { return state_properties; }
	void set_state_schema(const Ref<NetStateSchema> &p_schema);
	Ref<NetStateSchema> get_state_schema() const { return state_schema; }
	void set_input_schema(const Ref<NetStateSchema> &p_schema);
	Ref<NetStateSchema> get_input_schema() const { return input_schema; }
	void set_value_range(double p_range) { value_range = MAX(1.0, p_range); }
	double get_value_range() const { return value_range; }
	void set_input_range(double p_range) { input_range = MAX(0.001, p_range); }
	double get_input_range() const { return input_range; }
	void set_state_send_interval(int p_ticks) { state_send_interval = CLAMP(p_ticks, 1, 30); }
	int get_state_send_interval() const { return state_send_interval; }
	void set_correction_smoothing(double p_seconds) { correction_smoothing = MAX(0.0, p_seconds); }
	double get_correction_smoothing() const { return correction_smoothing; }
	void set_snap_distance(double p_distance) { snap_distance = MAX(0.0, p_distance); }
	double get_snap_distance() const { return snap_distance; }
	// The tick that _net_gather_input() / _net_simulate() is working on; -1 outside of them. After a stall several ticks are
	// played in one frame, then NetClock.get_tick() is the newest one for all of them: use this instead.
	int64_t get_simulating_tick() const { return simulating_tick; }
	void set_tolerance(double p_tolerance) { tolerance = MAX(0.0, p_tolerance); }
	double get_tolerance() const { return tolerance; }
	void set_position_property(const String &p_property) { position_property = p_property; }
	void set_use_world_position(bool p_enabled) { use_world_position = p_enabled; }
	bool is_using_world_position() const { return use_world_position; }
	void set_simulate_in_cell_frame(bool p_enabled) { simulate_in_cell_frame = p_enabled; }
	bool is_simulating_in_cell_frame() const { return simulate_in_cell_frame; }
	Node *get_target() const { return _get_target(); }
	// The exact position of the character in a large world (a WorldPosition), or null.
	Variant get_world_position();
	// Puts the character at an exact position (for example when it appears). Use this instead of setting the node's position
	// when the position is far from the zero point.
	void set_world_position(const Variant &p_position);
	String get_position_property() const { return position_property; }

	Dictionary get_statistics() const;
	void reset_statistics();

	NetPredictor();
};
