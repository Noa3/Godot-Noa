/**************************************************************************/
/*  net_rollback.cpp                                                      */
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

#include "net_rollback.h"

#include "net_bit_stream.h"
#include "net_clock.h"

#include "core/config/engine.h"
#include "core/io/marshalls.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/templates/hashfuncs.h"
#include "scene/main/multiplayer_api.h"

NetRollback::NetRollback() {
	Dictionary reliable;
	reliable["rpc_mode"] = MultiplayerAPI::RPC_MODE_AUTHORITY;
	reliable["transfer_mode"] = MultiplayerPeer::TRANSFER_MODE_RELIABLE;
	reliable["call_local"] = false;
	reliable["channel"] = 0;
	rpc_config(SNAME("_net_start"), reliable);
	Dictionary unreliable;
	unreliable["rpc_mode"] = MultiplayerAPI::RPC_MODE_ANY_PEER;
	unreliable["transfer_mode"] = MultiplayerPeer::TRANSFER_MODE_UNRELIABLE;
	unreliable["call_local"] = false;
	unreliable["channel"] = 0;
	rpc_config(SNAME("_net_input"), unreliable);
	rpc_config(SNAME("_net_check"), unreliable);
	set_physics_process_priority(-900);
}

void NetRollback::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_target_path", "path"), &NetRollback::set_target_path);
	ClassDB::bind_method(D_METHOD("get_target_path"), &NetRollback::get_target_path);
	ClassDB::bind_method(D_METHOD("set_input_delay", "frames"), &NetRollback::set_input_delay);
	ClassDB::bind_method(D_METHOD("get_input_delay"), &NetRollback::get_input_delay);
	ClassDB::bind_method(D_METHOD("set_max_rollback_frames", "frames"), &NetRollback::set_max_rollback_frames);
	ClassDB::bind_method(D_METHOD("get_max_rollback_frames"), &NetRollback::get_max_rollback_frames);
	ClassDB::bind_method(D_METHOD("set_checksum_interval", "frames"), &NetRollback::set_checksum_interval);
	ClassDB::bind_method(D_METHOD("get_checksum_interval"), &NetRollback::get_checksum_interval);
	ClassDB::bind_method(D_METHOD("set_input_range", "range"), &NetRollback::set_input_range);
	ClassDB::bind_method(D_METHOD("get_input_range"), &NetRollback::get_input_range);

	ClassDB::bind_method(D_METHOD("start", "delay"), &NetRollback::start, DEFVAL(0.5));
	ClassDB::bind_method(D_METHOD("stop"), &NetRollback::stop);
	ClassDB::bind_method(D_METHOD("is_running"), &NetRollback::is_running);
	ClassDB::bind_method(D_METHOD("get_frame"), &NetRollback::get_frame);
	ClassDB::bind_method(D_METHOD("get_confirmed_frame"), &NetRollback::get_confirmed_frame);
	ClassDB::bind_method(D_METHOD("is_stalled"), &NetRollback::is_stalled);
	ClassDB::bind_method(D_METHOD("get_players"), &NetRollback::get_players);
	ClassDB::bind_method(D_METHOD("get_statistics"), &NetRollback::get_statistics);
	ClassDB::bind_method(D_METHOD("_net_start", "start_tick", "players"), &NetRollback::_net_start);
	ClassDB::bind_method(D_METHOD("_net_input", "packet"), &NetRollback::_net_input);
	ClassDB::bind_method(D_METHOD("_net_check", "frame", "hash"), &NetRollback::_net_check);

	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "target_path", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Node"), "set_target_path", "get_target_path");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "input_delay", PROPERTY_HINT_RANGE, "0,20,1,suffix:frames"), "set_input_delay", "get_input_delay");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_rollback_frames", PROPERTY_HINT_RANGE, "1,60,1,suffix:frames"), "set_max_rollback_frames", "get_max_rollback_frames");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "checksum_interval", PROPERTY_HINT_RANGE, "0,3600,1,suffix:frames"), "set_checksum_interval", "get_checksum_interval");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "input_range", PROPERTY_HINT_RANGE, "0.001,1000,0.001,or_greater"), "set_input_range", "get_input_range");

	ADD_SIGNAL(MethodInfo("started"));
	ADD_SIGNAL(MethodInfo("rolled_back", PropertyInfo(Variant::INT, "from_frame"), PropertyInfo(Variant::INT, "frames")));
	ADD_SIGNAL(MethodInfo("desync_detected", PropertyInfo(Variant::INT, "frame")));
	ADD_SIGNAL(MethodInfo("player_dropped", PropertyInfo(Variant::INT, "peer_id")));
}

Node *NetRollback::_get_target() const {
	return is_inside_tree() ? get_node_or_null(target_path) : nullptr;
}

PackedInt32Array NetRollback::get_players() const {
	PackedInt32Array out;
	for (int id : player_ids) {
		out.push_back(id);
	}
	return out;
}

int64_t NetRollback::_min_contiguous() const {
	int64_t m = INT64_MAX;
	for (const KeyValue<int, PlayerData> &E : players) {
		m = MIN(m, E.value.contiguous);
	}
	return m == INT64_MAX ? -1 : m;
}

bool NetRollback::_ensure_schema() {
	if (input_schema.is_valid()) {
		return true;
	}
	Node *target = _get_target();
	ERR_FAIL_NULL_V_MSG(target, false, "NetRollback: target_path does not lead to a node.");
	ERR_FAIL_COND_V_MSG(!target->has_method(SNAME("_net_gather_input")) || !target->has_method(SNAME("_net_advance")) || !target->has_method(SNAME("_net_save_state")) || !target->has_method(SNAME("_net_load_state")), false,
			"NetRollback: the target needs the functions _net_gather_input(), _net_advance(inputs, delta), _net_save_state() and _net_load_state(state).");
	const Variant sample = target->call(SNAME("_net_gather_input"));
	ERR_FAIL_COND_V_MSG(sample.get_type() != Variant::DICTIONARY || Dictionary(sample).is_empty(), false, "NetRollback: _net_gather_input() must return a Dictionary with at least one entry.");
	input_schema = NetStateSchema::create_from_sample(sample, input_range);
	blank_input.clear();
	for (const Variant &key : Dictionary(sample).keys()) {
		Variant blank;
		Callable::CallError ce;
		Variant::construct(Dictionary(sample)[key].get_type(), blank, nullptr, 0, ce);
		blank_input.push_back(blank);
	}
	blank_input = input_schema->quantize(blank_input);
	return true;
}

Array NetRollback::_gather_local() {
	Node *target = _get_target();
	Array out;
	if (!target) {
		return blank_input;
	}
	const Variant v = target->call(SNAME("_net_gather_input"));
	if (v.get_type() != Variant::DICTIONARY) {
		return blank_input;
	}
	const Dictionary d = v;
	for (int i = 0; i < input_schema->get_field_count(); i++) {
		out.push_back(d.get(input_schema->get_field_name(i), blank_input[i]));
	}
	return input_schema->quantize(out);
}

Array NetRollback::_input_for(int p_player, int64_t p_frame) const {
	const PlayerData *pd = players.getptr(p_player);
	if (!pd || p_frame < input_delay) {
		return blank_input;
	}
	const Array *exact = pd->inputs.getptr(p_frame);
	if (exact) {
		return *exact;
	}
	// A guess: the player keeps doing what they did last.
	for (int64_t k = MIN(p_frame - 1, pd->highest); k >= MAX(pd->contiguous, int64_t(input_delay)); k--) {
		const Array *known = pd->inputs.getptr(k);
		if (known) {
			return *known;
		}
	}
	return blank_input;
}

Dictionary NetRollback::_inputs_to_dictionary(const HashMap<int, Array> &p_inputs) const {
	Dictionary all;
	for (int id : player_ids) {
		const Array *a = p_inputs.getptr(id);
		Dictionary d;
		for (int i = 0; i < input_schema->get_field_count(); i++) {
			d[input_schema->get_field_name(i)] = a && i < a->size() ? (*a)[i] : Variant();
		}
		all[id] = d;
	}
	return all;
}

void NetRollback::_play_frame(int64_t p_frame, bool p_record_state) {
	Node *target = _get_target();
	NetClock *clock = NetClock::get_active();
	if (!target || !clock) {
		return;
	}
	FrameRecord &rec = frames[p_frame];
	if (p_record_state) {
		rec.state = target->call(SNAME("_net_save_state"));
	}
	rec.used.clear();
	for (int id : player_ids) {
		rec.used[id] = _input_for(id, p_frame);
	}
	target->call(SNAME("_net_advance"), _inputs_to_dictionary(rec.used), 1.0 / clock->get_tick_rate());
}

void NetRollback::_roll_back() {
	const int64_t from = rollback_from;
	rollback_from = -1;
	Node *target = _get_target();
	FrameRecord *start = frames.getptr(from);
	if (!target || !start || from >= frame) {
		return;
	}
	const int64_t depth = frame - from;
	stat_rollbacks++;
	stat_resimulated += depth;
	stat_max_depth = MAX(stat_max_depth, depth);
	target->call(SNAME("_net_load_state"), start->state);
	for (int64_t f = from; f < frame; f++) {
		_play_frame(f, f > from);
	}
	emit_signal(SNAME("rolled_back"), from, depth);
}

void NetRollback::_send_inputs() {
	Ref<MultiplayerAPI> api = get_multiplayer();
	if (api.is_null() || !api->has_multiplayer_peer() || api->get_peer_ids().is_empty()) {
		return;
	}
	const PlayerData *me = players.getptr(self_id);
	if (!me || me->highest < input_delay) {
		return;
	}
	const int64_t newest = me->highest;
	const int count = int(MIN(int64_t(INPUTS_PER_PACKET), newest - input_delay + 1));
	Ref<NetBitWriter> w;
	w.instantiate();
	w->write_varint(uint64_t(newest));
	w->write_varint(uint64_t(count));
	for (int k = 0; k < count; k++) {
		const Array *a = me->inputs.getptr(newest - (count - 1 - k));
		input_schema->encode_into(w.ptr(), a ? *a : blank_input);
	}
	rpc(SNAME("_net_input"), w->get_bytes());
}

int64_t NetRollback::_hash_state(const Variant &p_state) const {
	int len = 0;
	if (encode_variant(p_state, nullptr, len, false) != OK || len <= 0) {
		return 0;
	}
	Vector<uint8_t> buf;
	buf.resize(len);
	encode_variant(p_state, buf.ptrw(), len, false);
	return int64_t(hash_murmur3_buffer(buf.ptr(), len));
}

void NetRollback::_check_desync() {
	if (checksum_interval <= 0 || rollback_from >= 0) {
		return;
	}
	const int64_t confirmed = _min_contiguous();
	while (next_check_frame <= confirmed && next_check_frame < frame) {
		const FrameRecord *rec = frames.getptr(next_check_frame);
		if (rec) {
			const int64_t h = _hash_state(rec->state);
			const int64_t *remote = remote_hashes.getptr(next_check_frame);
			if (remote) {
				if (*remote != h) {
					stat_desyncs++;
					emit_signal(SNAME("desync_detected"), next_check_frame);
				}
				remote_hashes.erase(next_check_frame);
			} else {
				local_hashes[next_check_frame] = h;
			}
			Ref<MultiplayerAPI> api = get_multiplayer();
			if (api.is_valid() && api->has_multiplayer_peer() && !api->get_peer_ids().is_empty()) {
				rpc(SNAME("_net_check"), next_check_frame, h);
			}
		}
		next_check_frame += checksum_interval;
	}
}

void NetRollback::_prune() {
	const int64_t keep_from = MIN(_min_contiguous(), next_check_frame) - 1;
	LocalVector<int64_t> old;
	for (const KeyValue<int64_t, FrameRecord> &E : frames) {
		if (E.key < keep_from) {
			old.push_back(E.key);
		}
	}
	for (int64_t f : old) {
		frames.erase(f);
	}
	for (KeyValue<int, PlayerData> &E : players) {
		old.clear();
		for (const KeyValue<int64_t, Array> &I : E.value.inputs) {
			if (I.key < keep_from) {
				old.push_back(I.key);
			}
		}
		for (int64_t f : old) {
			E.value.inputs.erase(f);
		}
	}
	// Hashes that were never answered (a lost packet) must not pile up.
	while (local_hashes.size() > 64) {
		int64_t oldest = INT64_MAX;
		for (const KeyValue<int64_t, int64_t> &E : local_hashes) {
			oldest = MIN(oldest, E.key);
		}
		local_hashes.erase(oldest);
	}
	while (remote_hashes.size() > 64) {
		int64_t oldest = INT64_MAX;
		for (const KeyValue<int64_t, int64_t> &E : remote_hashes) {
			oldest = MIN(oldest, E.key);
		}
		remote_hashes.erase(oldest);
	}
}

void NetRollback::_step() {
	// Called for every frame that is due. Returns nothing; sets `stalled` if it cannot go on.
	if (rollback_from >= 0) {
		_roll_back();
	}
	for (const KeyValue<int, PlayerData> &E : players) {
		if (E.key != self_id && frame - E.value.contiguous > max_rollback_frames) {
			stalled = true;
			stat_stalled_frames++;
			return;
		}
	}
	// The local player's input for this moment is used `input_delay` frames later, so that it is the same on
	// every computer by the time it counts.
	PlayerData &me = players[self_id];
	const Array in = _gather_local();
	me.inputs[frame + input_delay] = in;
	me.highest = frame + input_delay;
	me.contiguous = frame + input_delay;
	_play_frame(frame, true);
	frame++;
	_send_inputs();
	_check_desync();
	_prune();
}

void NetRollback::start(double p_delay) {
	ERR_FAIL_COND_MSG(!is_inside_tree(), "NetRollback: start() needs the node to be in the scene tree.");
	NetClock *clock = NetClock::get_active();
	ERR_FAIL_NULL_MSG(clock, "NetRollback: there is no NetClock. Add a NetClock node (with lead_ticks 0) on all computers.");
	Ref<MultiplayerAPI> api = get_multiplayer();
	const bool networked = api.is_valid() && api->has_multiplayer_peer();
	ERR_FAIL_COND_MSG(networked && !api->is_server(), "NetRollback: start() is called on the host (the server) only; it tells the others.");
	LocalVector<int> ids;
	ids.push_back(networked ? api->get_unique_id() : 1);
	if (networked) {
		for (int id : api->get_peer_ids()) {
			ids.push_back(id);
		}
	}
	ids.sort();
	PackedInt32Array list;
	for (int id : ids) {
		list.push_back(id);
	}
	const int64_t at = clock->get_server_tick() + int64_t(Math::ceil(MAX(0.0, p_delay) * clock->get_tick_rate()));
	if (networked && ids.size() > 1) {
		rpc(SNAME("_net_start"), at, list);
	}
	_net_start(at, list);
}

void NetRollback::_net_start(int64_t p_start_tick, const PackedInt32Array &p_players) {
	Ref<MultiplayerAPI> api = get_multiplayer();
	const int sender = api.is_valid() ? api->get_remote_sender_id() : 0;
	if (sender != 0 && sender != MultiplayerPeer::TARGET_PEER_SERVER) {
		return; // Only the host starts a match.
	}
	if (p_players.is_empty() || p_players.size() > 16) {
		return;
	}
	input_schema.unref();
	if (!_ensure_schema()) {
		return;
	}
	const bool networked = api.is_valid() && api->has_multiplayer_peer();
	self_id = networked ? api->get_unique_id() : 1;
	players.clear();
	player_ids.clear();
	for (int id : p_players) {
		PlayerData pd;
		pd.id = id;
		pd.contiguous = input_delay - 1;
		pd.highest = input_delay - 1;
		players[id] = pd;
		player_ids.push_back(id);
	}
	if (!players.has(self_id)) {
		ERR_PRINT("NetRollback: this computer is not in the list of players of the match.");
		players.clear();
		player_ids.clear();
		return;
	}
	frames.clear();
	local_hashes.clear();
	remote_hashes.clear();
	frame = 0;
	next_check_frame = 0;
	rollback_from = -1;
	start_tick = p_start_tick;
	stalled = false;
	stat_rollbacks = stat_resimulated = stat_max_depth = stat_stalled_frames = stat_desyncs = stat_rejected = 0;
	dropped.clear();
	running = true;
	emit_signal(SNAME("started"));
}

void NetRollback::stop() {
	running = false;
	frames.clear();
	players.clear();
	player_ids.clear();
	local_hashes.clear();
	remote_hashes.clear();
	rollback_from = -1;
}

void NetRollback::_net_input(const PackedByteArray &p_packet) {
	Ref<MultiplayerAPI> api = get_multiplayer();
	ERR_FAIL_COND(api.is_null());
	const int sender = api->get_remote_sender_id();
	PlayerData *pd = players.getptr(sender);
	if (!running || !pd || sender == self_id) {
		return;
	}
	Ref<NetBitReader> r;
	r.instantiate();
	r->set_bytes(p_packet);
	const uint64_t newest = r->read_varint();
	const uint64_t count = r->read_varint();
	if (!r->is_valid() || count == 0 || count > uint64_t(INPUTS_PER_PACKET) || newest > uint64_t(frame + MAX_FRAMES_AHEAD) || newest + 1 < count) {
		stat_rejected++;
		return;
	}
	for (uint64_t k = 0; k < count; k++) {
		const int64_t f = int64_t(newest) - int64_t(count - 1 - k);
		const Array in = input_schema->decode_from(r.ptr());
		if (!r->is_valid()) {
			stat_rejected++;
			return;
		}
		if (f < input_delay || in.size() != input_schema->get_field_count() || pd->inputs.has(f)) {
			continue;
		}
		pd->inputs[f] = in;
		pd->highest = MAX(pd->highest, f);
		if (f < frame) {
			const FrameRecord *rec = frames.getptr(f);
			const Array *used = rec ? rec->used.getptr(sender) : nullptr;
			if (used && !input_schema->values_equal(*used, in)) {
				rollback_from = rollback_from < 0 ? f : MIN(rollback_from, f);
			}
		}
	}
	while (pd->inputs.has(pd->contiguous + 1)) {
		pd->contiguous++;
	}
}

void NetRollback::_net_check(int64_t p_frame, int64_t p_hash) {
	Ref<MultiplayerAPI> api = get_multiplayer();
	if (!running || api.is_null() || !players.has(api->get_remote_sender_id())) {
		return;
	}
	const int64_t *mine = local_hashes.getptr(p_frame);
	if (mine) {
		if (*mine != p_hash) {
			stat_desyncs++;
			emit_signal(SNAME("desync_detected"), p_frame);
		}
		local_hashes.erase(p_frame);
	} else {
		remote_hashes[p_frame] = p_hash;
	}
}

Dictionary NetRollback::get_statistics() const {
	Dictionary d;
	d["rollbacks"] = stat_rollbacks;
	d["resimulated_frames"] = stat_resimulated;
	d["max_rollback_depth"] = stat_max_depth;
	d["stalled_frames"] = stat_stalled_frames;
	d["desyncs"] = stat_desyncs;
	d["rejected_packets"] = stat_rejected;
	d["frame"] = frame;
	return d;
}

void NetRollback::_notification(int p_what) {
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
			if (!running) {
				return;
			}
			NetClock *clock = NetClock::get_active();
			if (!clock || !clock->is_synchronized()) {
				return;
			}
			Ref<MultiplayerAPI> api = get_multiplayer();
			if (api.is_valid() && api->has_multiplayer_peer()) {
				// A player who left stops the match: nobody can say what they would have pressed.
				const Vector<int> peers = api->get_peer_ids();
				for (int id : player_ids) {
					if (id != self_id && !peers.has(id) && players.has(id) && !dropped.has(id)) {
						dropped.insert(id);
						emit_signal(SNAME("player_dropped"), id);
					}
				}
			}
			stalled = false;
			if (rollback_from >= 0) {
				_roll_back();
			}
			const int64_t due = clock->get_server_tick() - start_tick;
			int budget = 10; // After a hitch the game catches up over a few steps.
			const int64_t before = frame;
			while (frame <= due && budget-- > 0 && dropped.is_empty()) {
				const int64_t f = frame;
				_step();
				if (frame == f) {
					break; // Stalled.
				}
			}
			if (frame == before) {
				_send_inputs(); // Nothing new, but the others may have lost the last packet.
			}
		} break;
	}
}
