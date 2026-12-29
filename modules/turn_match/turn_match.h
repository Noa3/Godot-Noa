/**************************************************************************/
/*  turn_match.h                                                          */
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

#include "turn_rules.h"

#include "core/math/random_number_generator.h"
#include "core/object/ref_counted.h"
#include "core/templates/local_vector.h"

// The server side of one turn based match: it holds the real game state, checks every move with the game's
// TurnRules, keeps the ordered move log, hides what a player must not see, runs the turn timers and can be saved
// and restored. It has no network code (see TurnSession for that), so it also works behind an HTTP server, in a
// bot, in a test, or for a match that is played over days.
class TurnMatch : public RefCounted {
	GDCLASS(TurnMatch, RefCounted);

public:
	enum {
		SPECTATOR = -1, // The viewer id of everybody who is not a player.
	};

	struct Entry {
		int64_t seq = 0;
		String kind; // "move", "timeout_move" or "forfeit".
		Variant player;
		Dictionary move;
		String move_id;
		Array events;
		double time = 0.0;
	};

private:
	Ref<TurnRules> rules;
	String match_id;
	double turn_time_limit = 0.0;
	double time_bank = 0.0;
	int snapshot_threshold = 40;

	bool started = false;
	bool finished = false;
	Array players;
	Dictionary options;
	Dictionary state;
	Dictionary result;
	uint64_t seed = 0;
	String salt;
	Ref<RandomNumberGenerator> rng;
	LocalVector<Entry> log;
	Array active;
	Dictionary turn_started; // Player -> time (unix seconds) at which the player's turn began.
	Dictionary bank_left; // Player -> seconds of banked time.
	Dictionary recent_ids; // Player -> Array of [move_id, seq], newest last.
	double time_override = -1.0;

	static constexpr int FORMAT_VERSION = 1;
	static constexpr int MAX_RECENT_IDS = 8;
	static constexpr int MAX_MOVE_ID_LENGTH = 64;

	double _now() const;
	Dictionary _fail(const String &p_code, const String &p_message = String()) const;
	void _refresh_turns(const Variant &p_mover, double p_now);
	Dictionary _commit(const String &p_kind, const Variant &p_player, const Dictionary &p_move, const String &p_move_id, const Array &p_events, double p_now);
	void _finish_from_state();
	void _do_forfeit(const Variant &p_player, const String &p_reason, double p_now);
	double _deadline_of(const Variant &p_player) const;
	bool _filter_event(const Dictionary &p_event, const Variant &p_viewer, Dictionary &r_out) const;
	Dictionary _entry_to_dict(const Entry &p_entry) const;

protected:
	static void _bind_methods();

public:
	void set_rules(const Ref<TurnRules> &p_rules);
	Ref<TurnRules> get_rules() const { return rules; }
	void set_match_id(const String &p_id) { match_id = p_id; }
	String get_match_id() const { return match_id; }
	void set_turn_time_limit(double p_seconds);
	double get_turn_time_limit() const { return turn_time_limit; }
	void set_time_bank(double p_seconds);
	double get_time_bank() const { return time_bank; }
	void set_snapshot_threshold(int p_events);
	int get_snapshot_threshold() const { return snapshot_threshold; }
	void set_time_override(double p_unix_time) { time_override = p_unix_time; }

	Error start(const Array &p_players, const Dictionary &p_options = Dictionary(), int64_t p_seed = 0);
	bool is_started() const { return started; }
	bool is_finished() const { return finished; }
	Dictionary get_result() const { return result; }
	Array get_players() const { return players.duplicate(true); }
	Array get_active_players() const { return active.duplicate(); }
	int64_t get_seq() const { return log.size(); }
	Dictionary get_state() const { return state; }

	Dictionary submit_move(const Variant &p_player, const Dictionary &p_move, const String &p_move_id = String(), int64_t p_expected_seq = -1);
	Dictionary forfeit(const Variant &p_player, const String &p_reason = "left");
	void poll();

	Array get_events_for(const Variant &p_viewer, int64_t p_from_seq = 0) const;
	Dictionary get_sync(const Variant &p_viewer, int64_t p_last_seq = -1) const;
	Dictionary get_view(const Variant &p_viewer) const;
	double get_time_left(const Variant &p_player) const;
	Array get_log() const;

	String get_commitment() const;
	Dictionary reveal_seed() const;
	static bool verify_commitment(const String &p_commitment, int64_t p_seed, const String &p_salt);
	Dictionary replay(int64_t p_until_seq = -1) const;
	static Array shuffled(const Array &p_array, const Ref<RandomNumberGenerator> &p_rng);

	Dictionary to_dict() const;
	static Ref<TurnMatch> from_dict(const Dictionary &p_data, const Ref<TurnRules> &p_rules);
};
