/**************************************************************************/
/*  turn_session.h                                                        */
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

#include "turn_match.h"

#include "core/object/callable_mp.h"
#include "core/templates/hash_map.h"
#include "core/variant/typed_array.h"
#include "scene/main/node.h"

// The network side of a turn based match, on top of Godot's multiplayer. Add one TurnSession with the same name and
// path on the server and on every client. The server hosts a TurnMatch; clients join, send moves and receive what
// they are allowed to see. A game without a connection (hot seat, against a bot, a tutorial) uses the same node.
class TurnSession : public Node {
	GDCLASS(TurnSession, Node);

	struct Bucket {
		double tokens = 0.0;
		uint64_t last_usec = 0;
	};

	// Server.
	Ref<TurnMatch> turn_match;
	Callable join_authorizer;
	bool allow_spectators = false;
	int max_spectators = 32;
	double max_moves_per_second = 4.0;
	int max_move_bytes = 4096;
	double poll_interval = 1.0;
	double poll_accum = 0.0;
	HashMap<int, Variant> joined;
	HashMap<int, Bucket> buckets;

	// Client (also used by the host for its own seat).
	bool join_wanted = false;
	bool is_joined = false;
	bool auto_join = true;
	int64_t last_seq = -1;
	Variant viewer;
	Dictionary view;
	Dictionary join_credentials;
	Array active;
	double time_left = -1.0;
	uint64_t time_left_usec = 0;
	bool finished = false;
	bool finish_announced = false;
	Dictionary result;
	String commitment;
	Dictionary revealed;
	Dictionary pending; // move_id -> { move, expected_seq }
	Array pending_order;
	String id_nonce;
	uint64_t id_counter = 0;

	bool _is_hosting() const { return turn_match.is_valid(); }
	int _own_id() const;
	bool _connected_to_server() const;
	void _connect_api();

	// Server.
	void _on_move_applied(int64_t p_seq, const Variant &p_player, const Array &p_events);
	void _on_peer_disconnected(int p_peer);
	void _server_join(int p_peer, int64_t p_last_seq, const Dictionary &p_credentials);
	void _server_move(int p_peer, const Dictionary &p_move, const String &p_move_id, int64_t p_expected_seq);
	void _server_leave(int p_peer);
	bool _can_send_to(int p_peer) const;
	void _send_sync(int p_peer, const Dictionary &p_sync);
	void _send_ack(int p_peer, const String &p_move_id, const Dictionary &p_result);
	bool _take_token(int p_peer);

	// Client.
	void _send_join();
	void _send_move(const String &p_move_id);
	void _client_sync(const Dictionary &p_sync);
	void _client_ack(const String &p_move_id, bool p_ok, const String &p_error, const String &p_message, int64_t p_seq);
	void _on_connected_to_server();
	void _on_server_disconnected();

	// RPC endpoints (the names must match on all machines).
	void _ts_join(int64_t p_last_seq, const Dictionary &p_credentials);
	void _ts_move(const Dictionary &p_move, const String &p_move_id, int64_t p_expected_seq);
	void _ts_leave();
	void _ts_sync(const Dictionary &p_sync);
	void _ts_ack(const String &p_move_id, bool p_ok, const String &p_error, const String &p_message, int64_t p_seq);

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	void set_allow_spectators(bool p_allow) { allow_spectators = p_allow; }
	bool get_allow_spectators() const { return allow_spectators; }
	void set_max_spectators(int p_max) { max_spectators = MAX(0, p_max); }
	int get_max_spectators() const { return max_spectators; }
	void set_max_moves_per_second(double p_rate) { max_moves_per_second = MAX(0.1, p_rate); }
	double get_max_moves_per_second() const { return max_moves_per_second; }
	void set_max_move_bytes(int p_bytes) { max_move_bytes = MAX(16, p_bytes); }
	int get_max_move_bytes() const { return max_move_bytes; }
	void set_poll_interval(double p_seconds) { poll_interval = MAX(0.05, p_seconds); }
	double get_poll_interval() const { return poll_interval; }
	void set_auto_join(bool p_auto) { auto_join = p_auto; }
	bool is_auto_join() const { return auto_join; }
	void set_join_authorizer(const Callable &p_callable) { join_authorizer = p_callable; }
	Callable get_join_authorizer() const { return join_authorizer; }

	void host_match(const Ref<TurnMatch> &p_match);
	Ref<TurnMatch> get_hosted_match() const { return turn_match; }
	TypedArray<int> get_joined_peers() const;

	void join(const Dictionary &p_credentials = Dictionary());
	void leave();
	String submit_move(const Dictionary &p_move);

	bool is_joined_to_match() const { return is_joined; }
	int64_t get_last_seq() const { return last_seq; }
	Variant get_viewer() const { return viewer; }
	Dictionary get_view() const { return view; }
	Array get_active_players() const { return active.duplicate(); }
	bool is_my_turn() const { return is_joined && active.has(viewer); }
	double get_time_left() const;
	bool is_finished() const { return finished; }
	Dictionary get_result() const { return result; }
	String get_commitment() const { return commitment; }
	Dictionary get_revealed_seed() const { return revealed; }
	int get_pending_count() const { return pending.size(); }

	TurnSession();
};
