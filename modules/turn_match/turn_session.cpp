/**************************************************************************/
/*  turn_session.cpp                                                      */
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

#include "turn_session.h"

#include "core/core_globals.h"
#include "core/io/marshalls.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "scene/main/multiplayer_api.h"

TurnSession::TurnSession() {
	// Everything is reliable and in order: a turn based game sends little, and a lost move is not an option.
	Dictionary to_server;
	to_server["rpc_mode"] = MultiplayerAPI::RPC_MODE_ANY_PEER;
	to_server["transfer_mode"] = MultiplayerPeer::TRANSFER_MODE_RELIABLE;
	to_server["call_local"] = false;
	to_server["channel"] = 0;
	rpc_config(SNAME("_ts_join"), to_server);
	rpc_config(SNAME("_ts_move"), to_server);
	rpc_config(SNAME("_ts_leave"), to_server);
	Dictionary to_client = to_server.duplicate();
	to_client["rpc_mode"] = MultiplayerAPI::RPC_MODE_AUTHORITY;
	rpc_config(SNAME("_ts_sync"), to_client);
	rpc_config(SNAME("_ts_ack"), to_client);

	const uint64_t t = OS::get_singleton()->get_ticks_usec() ^ (uint64_t(OS::get_singleton()->get_process_id()) << 40);
	id_nonce = String::num_uint64(t * 0x9E3779B97F4A7C15ULL >> 24, 36);
	set_process(false);
}

int TurnSession::_own_id() const {
	Ref<MultiplayerAPI> api = get_multiplayer();
	return api.is_valid() ? api->get_unique_id() : 1;
}

bool TurnSession::_connected_to_server() const {
	Ref<MultiplayerAPI> api = get_multiplayer();
	if (api.is_null() || !api->has_multiplayer_peer()) {
		return false;
	}
	return api->get_multiplayer_peer()->get_connection_status() == MultiplayerPeer::CONNECTION_CONNECTED;
}

void TurnSession::_connect_api() {
	Ref<MultiplayerAPI> api = get_multiplayer();
	if (api.is_null()) {
		return;
	}
	const Callable disconnected = callable_mp(this, &TurnSession::_on_peer_disconnected);
	if (!api->is_connected(SNAME("peer_disconnected"), disconnected)) {
		api->connect(SNAME("peer_disconnected"), disconnected);
	}
	const Callable connected = callable_mp(this, &TurnSession::_on_connected_to_server);
	if (!api->is_connected(SNAME("connected_to_server"), connected)) {
		api->connect(SNAME("connected_to_server"), connected);
	}
	const Callable lost = callable_mp(this, &TurnSession::_on_server_disconnected);
	if (!api->is_connected(SNAME("server_disconnected"), lost)) {
		api->connect(SNAME("server_disconnected"), lost);
	}
}

void TurnSession::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			_connect_api();
		} break;
		case NOTIFICATION_PROCESS: {
			// Only runs while a hosted match has a turn timer; nothing else needs time to pass.
			poll_accum += get_process_delta_time();
			if (poll_accum >= poll_interval) {
				poll_accum = 0.0;
				if (turn_match.is_valid()) {
					turn_match->poll();
				}
			}
		} break;
	}
}

// ---- Server ----

void TurnSession::host_match(const Ref<TurnMatch> &p_match) {
	ERR_FAIL_COND_MSG(p_match.is_null(), "TurnSession.host_match: no match given.");
	ERR_FAIL_COND_MSG(!p_match->is_started(), "TurnSession.host_match: start() the match (or restore it) first.");
	if (turn_match.is_valid()) {
		turn_match->disconnect(SNAME("move_applied"), callable_mp(this, &TurnSession::_on_move_applied));
	}
	turn_match = p_match;
	turn_match->connect(SNAME("move_applied"), callable_mp(this, &TurnSession::_on_move_applied));
	joined.clear();
	buckets.clear();
	set_process(turn_match->get_turn_time_limit() > 0.0);
	if (turn_match->get_turn_time_limit() > 0.0) {
		turn_match->poll(); // A match restored after a pause may already be late.
	}
	if (auto_join && is_inside_tree() && join_wanted) {
		_send_join();
	}
}

TypedArray<int> TurnSession::get_joined_peers() const {
	TypedArray<int> out;
	for (const KeyValue<int, Variant> &kv : joined) {
		out.push_back(kv.key);
	}
	return out;
}

bool TurnSession::_take_token(int p_peer) {
	const uint64_t now = OS::get_singleton()->get_ticks_usec();
	const double capacity = MAX(2.0, max_moves_per_second * 2.0);
	Bucket &b = buckets[p_peer];
	if (b.last_usec == 0) {
		b.tokens = capacity;
	} else {
		b.tokens = MIN(capacity, b.tokens + double(now - b.last_usec) / 1000000.0 * max_moves_per_second);
	}
	b.last_usec = now;
	if (b.tokens < 1.0) {
		return false;
	}
	b.tokens -= 1.0;
	return true;
}

bool TurnSession::_can_send_to(int p_peer) const {
	// A peer that dropped out can still be listed for a moment (or, if kicked at once, for good); sending to it prints errors.
	Ref<MultiplayerAPI> api = get_multiplayer();
	if (api.is_null() || !api->has_multiplayer_peer()) {
		return false;
	}
	Ref<MultiplayerPeer> peer = api->get_multiplayer_peer();
	if (p_peer <= 1 || !peer->has_method(SNAME("get_peer"))) {
		return true;
	}
	const Variant id = p_peer;
	const Variant *args[1] = { &id };
	Callable::CallError ce;
	const bool printing = CoreGlobals::print_error_enabled;
	CoreGlobals::print_error_enabled = false;
	const Variant packet_peer = peer->callp(SNAME("get_peer"), args, 1, ce);
	CoreGlobals::print_error_enabled = printing;
	if (ce.error != Callable::CallError::CALL_OK) {
		return true;
	}
	Object *obj = Object::cast_to<Object>(packet_peer);
	if (!obj) {
		return false;
	}
	if (!obj->has_method(SNAME("is_active")) || !obj->has_method(SNAME("get_state"))) {
		return true;
	}
	// ENetPacketPeer.PeerState 5 is "connected"; anything later is disconnecting or gone.
	return bool(obj->call(SNAME("is_active"))) && int(obj->call(SNAME("get_state"))) == 5;
}

void TurnSession::_send_sync(int p_peer, const Dictionary &p_sync) {
	if (p_peer == _own_id()) {
		_client_sync(p_sync);
	} else if (_can_send_to(p_peer)) {
		rpc_id(p_peer, SNAME("_ts_sync"), p_sync);
	}
}

void TurnSession::_send_ack(int p_peer, const String &p_move_id, const Dictionary &p_result) {
	const bool ok = p_result.get("ok", false);
	const String error = p_result.get("error", String());
	const String message = p_result.get("message", String());
	const int64_t seq = p_result.get("seq", (int64_t)0);
	if (p_peer == _own_id()) {
		_client_ack(p_move_id, ok, error, message, seq);
	} else if (_can_send_to(p_peer)) {
		rpc_id(p_peer, SNAME("_ts_ack"), p_move_id, ok, error, message, seq);
	}
}

void TurnSession::_server_join(int p_peer, int64_t p_last_seq, const Dictionary &p_credentials) {
	if (turn_match.is_null()) {
		return;
	}
	Variant who;
	if (join_authorizer.is_valid()) {
		Variant a = p_peer;
		Variant b = p_credentials;
		const Variant *args[2] = { &a, &b };
		Callable::CallError ce;
		join_authorizer.callp(args, 2, who, ce);
		if (ce.error != Callable::CallError::CALL_OK) {
			who = Variant();
		}
	} else {
		who = p_peer;
	}
	const Array players = turn_match->get_players();
	Dictionary deny;
	if (who.get_type() == Variant::NIL) {
		deny["error"] = "denied";
	} else if (!players.has(who)) {
		// Somebody who is not in the match may only watch, and only if the game allows it.
		int spectators = 0;
		for (const KeyValue<int, Variant> &kv : joined) {
			if (kv.value.get_type() == Variant::INT && int64_t(kv.value) == TurnMatch::SPECTATOR) {
				spectators++;
			}
		}
		if (!allow_spectators) {
			deny["error"] = "not_a_player";
		} else if (spectators >= max_spectators) {
			deny["error"] = "full";
		} else {
			who = (int64_t)TurnMatch::SPECTATOR;
		}
	}
	if (!deny.is_empty()) {
		deny["mode"] = "denied";
		_send_sync(p_peer, deny);
		return;
	}
	joined[p_peer] = who;
	Dictionary sync = turn_match->get_sync(who, p_last_seq);
	sync["viewer"] = who;
	_send_sync(p_peer, sync);
	emit_signal(SNAME("peer_joined"), p_peer, who);
}

void TurnSession::_server_leave(int p_peer) {
	if (joined.has(p_peer)) {
		const Variant who = joined[p_peer];
		joined.erase(p_peer);
		emit_signal(SNAME("peer_left"), p_peer, who);
	}
}

void TurnSession::_on_peer_disconnected(int p_peer) {
	buckets.erase(p_peer);
	_server_leave(p_peer);
}

void TurnSession::_server_move(int p_peer, const Dictionary &p_move, const String &p_move_id, int64_t p_expected_seq) {
	if (turn_match.is_null()) {
		return;
	}
	Dictionary failure;
	failure["ok"] = false;
	failure["seq"] = turn_match->get_seq();
	if (!joined.has(p_peer)) {
		failure["error"] = "not_joined";
		_send_ack(p_peer, p_move_id, failure);
		return;
	}
	const Variant who = joined[p_peer];
	if (who.get_type() == Variant::INT && int64_t(who) == TurnMatch::SPECTATOR) {
		failure["error"] = "spectator";
		_send_ack(p_peer, p_move_id, failure);
		return;
	}
	if (!_take_token(p_peer)) {
		failure["error"] = "too_fast";
		_send_ack(p_peer, p_move_id, failure);
		return;
	}
	int len = 0;
	if (encode_variant(p_move, nullptr, len, false) != OK || len > max_move_bytes) {
		failure["error"] = "bad_move";
		failure["message"] = "The move is too large.";
		_send_ack(p_peer, p_move_id, failure);
		return;
	}
	// The move's author is the peer's seat, never something the message says about itself.
	Dictionary r = turn_match->submit_move(who, p_move, p_move_id, p_expected_seq);
	_send_ack(p_peer, p_move_id, r);
}

void TurnSession::_on_move_applied(int64_t p_seq, const Variant &p_player, const Array &p_events) {
	// Everybody who joined gets what happened, filtered for their own eyes. Spectators share one answer.
	Dictionary per_viewer;
	Vector<int> peers;
	for (const KeyValue<int, Variant> &kv : joined) {
		peers.push_back(kv.key);
	}
	for (int peer : peers) {
		const Variant who = joined[peer];
		Dictionary payload;
		if (per_viewer.has(who)) {
			payload = per_viewer[who];
		} else {
			payload = turn_match->get_sync(who, p_seq - 1);
			payload.erase("commitment");
			per_viewer[who] = payload;
		}
		_send_sync(peer, payload);
	}
}

// ---- Client ----

void TurnSession::join(const Dictionary &p_credentials) {
	join_wanted = true;
	join_credentials = p_credentials.duplicate(true);
	_connect_api();
	_send_join();
}

void TurnSession::leave() {
	join_wanted = false;
	finish_announced = false;
	if (_is_hosting()) {
		_server_leave(_own_id());
	} else if (_connected_to_server()) {
		rpc_id(MultiplayerPeer::TARGET_PEER_SERVER, SNAME("_ts_leave"));
	}
	is_joined = false;
	last_seq = -1;
	view = Dictionary();
	pending.clear();
	pending_order.clear();
}

void TurnSession::_send_join() {
	if (_is_hosting()) {
		_server_join(_own_id(), last_seq, join_credentials);
	} else if (_connected_to_server()) {
		rpc_id(MultiplayerPeer::TARGET_PEER_SERVER, SNAME("_ts_join"), last_seq, join_credentials);
	}
}

void TurnSession::_on_connected_to_server() {
	if (join_wanted && auto_join) {
		_send_join();
	}
}

void TurnSession::_on_server_disconnected() {
	is_joined = false;
	emit_signal(SNAME("connection_lost"));
}

String TurnSession::submit_move(const Dictionary &p_move) {
	ERR_FAIL_COND_V_MSG(pending.size() >= 16, String(), "TurnSession: too many moves are waiting for an answer.");
	const String id = id_nonce + "-" + String::num_uint64(++id_counter);
	Dictionary entry;
	entry["move"] = p_move.duplicate(true);
	entry["expected_seq"] = last_seq;
	pending[id] = entry;
	pending_order.push_back(id);
	if (is_joined) {
		_send_move(id);
	}
	return id;
}

void TurnSession::_send_move(const String &p_move_id) {
	if (!pending.has(p_move_id)) {
		return;
	}
	Dictionary entry = pending[p_move_id];
	if (_is_hosting()) {
		_server_move(_own_id(), entry["move"], p_move_id, entry["expected_seq"]);
	} else if (_connected_to_server()) {
		rpc_id(MultiplayerPeer::TARGET_PEER_SERVER, SNAME("_ts_move"), entry["move"], p_move_id, entry["expected_seq"]);
	}
}

double TurnSession::get_time_left() const {
	if (time_left < 0.0) {
		return -1.0;
	}
	return MAX(0.0, time_left - double(OS::get_singleton()->get_ticks_usec() - time_left_usec) / 1000000.0);
}

void TurnSession::_client_sync(const Dictionary &p_sync) {
	if (!p_sync.has("mode") || p_sync["mode"].get_type() != Variant::STRING) {
		return;
	}
	const String mode = p_sync["mode"];
	if (mode == "denied") {
		is_joined = false;
		emit_signal(SNAME("join_denied"), String(p_sync.get("error", "denied")));
		return;
	}
	if (!p_sync.has("seq") || p_sync["seq"].get_type() != Variant::INT) {
		return;
	}
	const int64_t seq = p_sync["seq"];
	bool request_resync = false;
	if (p_sync.has("viewer")) {
		viewer = p_sync["viewer"];
	}
	if (mode == "view") {
		view = p_sync.get("view", Dictionary());
		last_seq = seq;
		is_joined = true;
		emit_signal(SNAME("synced"), view, seq);
	} else if (mode == "events") {
		const int64_t from = p_sync.get("from_seq", (int64_t)-1);
		if (from > last_seq) {
			request_resync = true; // A gap: something before these events never arrived.
		} else if (seq > last_seq) {
			Array fresh;
			Array all = p_sync.get("events", Array());
			for (const Variant &ev : all) {
				if (ev.get_type() == Variant::DICTIONARY && int64_t(Dictionary(ev).get("seq", (int64_t)0)) > last_seq) {
					fresh.push_back(ev);
				}
			}
			last_seq = seq;
			is_joined = true;
			if (!fresh.is_empty()) {
				emit_signal(SNAME("events_received"), fresh, seq);
			}
		}
		is_joined = true;
	} else if (mode == "current") {
		is_joined = true;
		last_seq = seq;
	}
	if (request_resync) {
		_send_join();
		return;
	}
	if (p_sync.has("commitment")) {
		commitment = p_sync["commitment"];
	}
	active = p_sync.get("active", Array());
	time_left = p_sync.get("time_left", -1.0);
	time_left_usec = OS::get_singleton()->get_ticks_usec();
	finished = p_sync.get("finished", false);
	result = p_sync.get("result", Dictionary());
	if (p_sync.has("reveal") && p_sync["reveal"].get_type() == Variant::DICTIONARY) {
		revealed = p_sync["reveal"];
	}
	emit_signal(SNAME("turn_changed"), active, time_left);
	if (finished && !finish_announced) {
		finish_announced = true;
		emit_signal(SNAME("match_finished"), result);
	}
	// Right after joining (the answer to join() names the viewer), moves that were not answered before the connection
	// broke go out again; the server recognizes repeats by their id. Plain updates must not resend moves still in flight.
	if (p_sync.has("viewer")) {
		Array order = pending_order.duplicate();
		for (const Variant &id : order) {
			if (is_joined && pending.has(id)) {
				_send_move(id);
			}
		}
	}
}

void TurnSession::_client_ack(const String &p_move_id, bool p_ok, const String &p_error, const String &p_message, int64_t p_seq) {
	pending.erase(p_move_id);
	pending_order.erase(p_move_id);
	if (p_ok) {
		emit_signal(SNAME("move_accepted"), p_move_id, p_seq);
	} else {
		emit_signal(SNAME("move_rejected"), p_move_id, p_error, p_message);
	}
}

// ---- RPC endpoints ----

void TurnSession::_ts_join(int64_t p_last_seq, const Dictionary &p_credentials) {
	_server_join(get_multiplayer()->get_remote_sender_id(), p_last_seq, p_credentials);
}

void TurnSession::_ts_move(const Dictionary &p_move, const String &p_move_id, int64_t p_expected_seq) {
	_server_move(get_multiplayer()->get_remote_sender_id(), p_move, p_move_id, p_expected_seq);
}

void TurnSession::_ts_leave() {
	_server_leave(get_multiplayer()->get_remote_sender_id());
}

void TurnSession::_ts_sync(const Dictionary &p_sync) {
	_client_sync(p_sync);
}

void TurnSession::_ts_ack(const String &p_move_id, bool p_ok, const String &p_error, const String &p_message, int64_t p_seq) {
	_client_ack(p_move_id, p_ok, p_error, p_message, p_seq);
}

void TurnSession::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_allow_spectators", "allow"), &TurnSession::set_allow_spectators);
	ClassDB::bind_method(D_METHOD("get_allow_spectators"), &TurnSession::get_allow_spectators);
	ClassDB::bind_method(D_METHOD("set_max_spectators", "max"), &TurnSession::set_max_spectators);
	ClassDB::bind_method(D_METHOD("get_max_spectators"), &TurnSession::get_max_spectators);
	ClassDB::bind_method(D_METHOD("set_max_moves_per_second", "rate"), &TurnSession::set_max_moves_per_second);
	ClassDB::bind_method(D_METHOD("get_max_moves_per_second"), &TurnSession::get_max_moves_per_second);
	ClassDB::bind_method(D_METHOD("set_max_move_bytes", "bytes"), &TurnSession::set_max_move_bytes);
	ClassDB::bind_method(D_METHOD("get_max_move_bytes"), &TurnSession::get_max_move_bytes);
	ClassDB::bind_method(D_METHOD("set_poll_interval", "seconds"), &TurnSession::set_poll_interval);
	ClassDB::bind_method(D_METHOD("get_poll_interval"), &TurnSession::get_poll_interval);
	ClassDB::bind_method(D_METHOD("set_auto_join", "auto_join"), &TurnSession::set_auto_join);
	ClassDB::bind_method(D_METHOD("is_auto_join"), &TurnSession::is_auto_join);
	ClassDB::bind_method(D_METHOD("set_join_authorizer", "callable"), &TurnSession::set_join_authorizer);
	ClassDB::bind_method(D_METHOD("get_join_authorizer"), &TurnSession::get_join_authorizer);

	ClassDB::bind_method(D_METHOD("host_match", "match"), &TurnSession::host_match);
	ClassDB::bind_method(D_METHOD("get_hosted_match"), &TurnSession::get_hosted_match);
	ClassDB::bind_method(D_METHOD("get_joined_peers"), &TurnSession::get_joined_peers);

	ClassDB::bind_method(D_METHOD("join", "credentials"), &TurnSession::join, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("leave"), &TurnSession::leave);
	ClassDB::bind_method(D_METHOD("submit_move", "move"), &TurnSession::submit_move);

	ClassDB::bind_method(D_METHOD("is_joined_to_match"), &TurnSession::is_joined_to_match);
	ClassDB::bind_method(D_METHOD("get_last_seq"), &TurnSession::get_last_seq);
	ClassDB::bind_method(D_METHOD("get_viewer"), &TurnSession::get_viewer);
	ClassDB::bind_method(D_METHOD("get_view"), &TurnSession::get_view);
	ClassDB::bind_method(D_METHOD("get_active_players"), &TurnSession::get_active_players);
	ClassDB::bind_method(D_METHOD("is_my_turn"), &TurnSession::is_my_turn);
	ClassDB::bind_method(D_METHOD("get_time_left"), &TurnSession::get_time_left);
	ClassDB::bind_method(D_METHOD("is_finished"), &TurnSession::is_finished);
	ClassDB::bind_method(D_METHOD("get_result"), &TurnSession::get_result);
	ClassDB::bind_method(D_METHOD("get_commitment"), &TurnSession::get_commitment);
	ClassDB::bind_method(D_METHOD("get_revealed_seed"), &TurnSession::get_revealed_seed);
	ClassDB::bind_method(D_METHOD("get_pending_count"), &TurnSession::get_pending_count);

	ClassDB::bind_method(D_METHOD("_ts_join", "last_seq", "credentials"), &TurnSession::_ts_join);
	ClassDB::bind_method(D_METHOD("_ts_move", "move", "move_id", "expected_seq"), &TurnSession::_ts_move);
	ClassDB::bind_method(D_METHOD("_ts_leave"), &TurnSession::_ts_leave);
	ClassDB::bind_method(D_METHOD("_ts_sync", "sync"), &TurnSession::_ts_sync);
	ClassDB::bind_method(D_METHOD("_ts_ack", "move_id", "ok", "error", "message", "seq"), &TurnSession::_ts_ack);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "allow_spectators"), "set_allow_spectators", "get_allow_spectators");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_spectators", PROPERTY_HINT_RANGE, "0,10000,1,or_greater"), "set_max_spectators", "get_max_spectators");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_moves_per_second", PROPERTY_HINT_RANGE, "0.1,100,0.1,or_greater"), "set_max_moves_per_second", "get_max_moves_per_second");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_move_bytes", PROPERTY_HINT_RANGE, "16,1048576,1,or_greater,suffix:B"), "set_max_move_bytes", "get_max_move_bytes");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "poll_interval", PROPERTY_HINT_RANGE, "0.05,60,0.05,or_greater,suffix:s"), "set_poll_interval", "get_poll_interval");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_join"), "set_auto_join", "is_auto_join");
	ADD_PROPERTY(PropertyInfo(Variant::CALLABLE, "join_authorizer", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_join_authorizer", "get_join_authorizer");

	ADD_SIGNAL(MethodInfo("synced", PropertyInfo(Variant::DICTIONARY, "view"), PropertyInfo(Variant::INT, "seq")));
	ADD_SIGNAL(MethodInfo("events_received", PropertyInfo(Variant::ARRAY, "events"), PropertyInfo(Variant::INT, "seq")));
	ADD_SIGNAL(MethodInfo("turn_changed", PropertyInfo(Variant::ARRAY, "active_players"), PropertyInfo(Variant::FLOAT, "time_left")));
	ADD_SIGNAL(MethodInfo("match_finished", PropertyInfo(Variant::DICTIONARY, "result")));
	ADD_SIGNAL(MethodInfo("move_accepted", PropertyInfo(Variant::STRING, "move_id"), PropertyInfo(Variant::INT, "seq")));
	ADD_SIGNAL(MethodInfo("move_rejected", PropertyInfo(Variant::STRING, "move_id"), PropertyInfo(Variant::STRING, "error"), PropertyInfo(Variant::STRING, "message")));
	ADD_SIGNAL(MethodInfo("join_denied", PropertyInfo(Variant::STRING, "reason")));
	ADD_SIGNAL(MethodInfo("connection_lost"));
	ADD_SIGNAL(MethodInfo("peer_joined", PropertyInfo(Variant::INT, "peer"), PropertyInfo(Variant::NIL, "viewer", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NIL_IS_VARIANT)));
	ADD_SIGNAL(MethodInfo("peer_left", PropertyInfo(Variant::INT, "peer"), PropertyInfo(Variant::NIL, "viewer", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NIL_IS_VARIANT)));
}
