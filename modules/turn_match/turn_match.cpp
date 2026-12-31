/**************************************************************************/
/*  turn_match.cpp                                                        */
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

#include "turn_match.h"

#include "core/object/class_db.h"
#include "core/os/os.h"

double TurnMatch::_now() const {
	return time_override >= 0.0 ? time_override : OS::get_singleton()->get_unix_time();
}

Dictionary TurnMatch::_fail(const String &p_code, const String &p_message) const {
	Dictionary d;
	d["ok"] = false;
	d["error"] = p_code;
	d["message"] = p_message;
	d["seq"] = (int64_t)log.size();
	return d;
}

void TurnMatch::set_rules(const Ref<TurnRules> &p_rules) {
	ERR_FAIL_COND_MSG(started, "The rules cannot be changed after the match has started.");
	rules = p_rules;
}

void TurnMatch::set_turn_time_limit(double p_seconds) {
	turn_time_limit = MAX(0.0, p_seconds);
}

void TurnMatch::set_time_bank(double p_seconds) {
	ERR_FAIL_COND_MSG(started, "The time bank cannot be changed after the match has started.");
	time_bank = MAX(0.0, p_seconds);
}

void TurnMatch::set_snapshot_threshold(int p_events) {
	snapshot_threshold = MAX(0, p_events);
}

Error TurnMatch::start(const Array &p_players, const Dictionary &p_options, int64_t p_seed) {
	ERR_FAIL_COND_V_MSG(rules.is_null(), ERR_UNCONFIGURED, "TurnMatch: set the rules before start().");
	ERR_FAIL_COND_V_MSG(started, ERR_ALREADY_IN_USE, "TurnMatch: the match has already started.");
	ERR_FAIL_COND_V_MSG(p_players.is_empty(), ERR_INVALID_PARAMETER, "TurnMatch: a match needs at least one player.");
	for (int i = 0; i < p_players.size(); i++) {
		const Variant &p = p_players[i];
		ERR_FAIL_COND_V_MSG(p.get_type() == Variant::NIL, ERR_INVALID_PARAMETER, "TurnMatch: a player id must not be null.");
		ERR_FAIL_COND_V_MSG(p.get_type() == Variant::INT && int64_t(p) == SPECTATOR, ERR_INVALID_PARAMETER, "TurnMatch: the player id -1 is reserved for spectators.");
		for (int j = 0; j < i; j++) {
			ERR_FAIL_COND_V_MSG(p_players[j] == p, ERR_INVALID_PARAMETER, "TurnMatch: two players have the same id.");
		}
	}

	// The seed stays secret until the match is over; the commitment (a hash of seed and salt) can be published at once.
	uint8_t entropy[24];
	Error err = OS::get_singleton()->get_entropy(entropy, 24);
	ERR_FAIL_COND_V_MSG(err != OK, err, "TurnMatch: could not get random bytes from the system.");
	if (p_seed != 0) {
		seed = (uint64_t)p_seed;
	} else {
		memcpy(&seed, entropy, 8);
		if (seed == 0) {
			seed = 1;
		}
	}
	salt = String::hex_encode_buffer(entropy + 8, 16);

	rng.instantiate();
	rng->set_seed(seed);
	players = p_players.duplicate(true);
	options = p_options.duplicate(true);
	Dictionary initial;
	ERR_FAIL_COND_V(!rules->setup(players.duplicate(true), options.duplicate(true), rng, initial), ERR_CANT_CREATE);
	state = initial;
	started = true;
	finished = false;
	result = Dictionary();
	log.clear();

	const double now = _now();
	for (const Variant &p : players) {
		bank_left[p] = time_bank;
	}
	_finish_from_state();
	_refresh_turns(Variant(), now);
	return OK;
}

void TurnMatch::_finish_from_state() {
	if (finished) {
		return;
	}
	Dictionary r = rules->get_result(state);
	if (!r.is_empty()) {
		finished = true;
		result = r.duplicate(true);
	}
}

void TurnMatch::_refresh_turns(const Variant &p_mover, double p_now) {
	Array previous = active;
	Dictionary previous_started = turn_started;
	Array next;
	if (!finished) {
		Array wanted = rules->get_active_players(state);
		for (const Variant &p : wanted) {
			if (players.has(p) && !next.has(p)) {
				next.push_back(p);
			}
		}
	}
	Dictionary next_started;
	for (const Variant &p : next) {
		// Somebody who stays active (other than the one who just moved) keeps the clock that is already running.
		if (previous.has(p) && previous_started.has(p) && !(p_mover.get_type() != Variant::NIL && p == p_mover)) {
			next_started[p] = previous_started[p];
		} else {
			next_started[p] = p_now;
		}
	}
	active = next;
	turn_started = next_started;
}

double TurnMatch::_deadline_of(const Variant &p_player) const {
	if (turn_time_limit <= 0.0 || !turn_started.has(p_player)) {
		return -1.0;
	}
	return double(turn_started[p_player]) + turn_time_limit + double(bank_left.get(p_player, 0.0));
}

double TurnMatch::get_time_left(const Variant &p_player) const {
	const double deadline = _deadline_of(p_player);
	if (deadline < 0.0) {
		return -1.0;
	}
	return MAX(0.0, deadline - _now());
}

Dictionary TurnMatch::_commit(const String &p_kind, const Variant &p_player, const Dictionary &p_move, const String &p_move_id, const Array &p_events, double p_now) {
	Entry e;
	e.seq = (int64_t)log.size() + 1;
	e.kind = p_kind;
	e.player = p_player;
	e.move = p_move;
	e.move_id = p_move_id;
	e.events = p_events;
	e.time = p_now;

	if (p_kind != "forfeit" && turn_time_limit > 0.0 && turn_started.has(p_player)) {
		// Time used beyond the turn limit comes out of the player's bank.
		const double used = p_now - double(turn_started[p_player]);
		const double over = MAX(0.0, used - turn_time_limit);
		bank_left[p_player] = MAX(0.0, double(bank_left.get(p_player, 0.0)) - over);
	}
	if (!p_move_id.is_empty()) {
		Array ids = recent_ids.get(p_player, Array());
		Array pair;
		pair.push_back(p_move_id);
		pair.push_back(e.seq);
		ids.push_back(pair);
		while (ids.size() > MAX_RECENT_IDS) {
			ids.pop_front();
		}
		recent_ids[p_player] = ids;
	}
	log.push_back(e);
	if (p_kind != "forfeit") {
		_finish_from_state();
	}
	_refresh_turns(p_player, p_now);

	emit_signal(SNAME("move_applied"), e.seq, p_player, p_events.duplicate(true));
	if (finished) {
		emit_signal(SNAME("finished"), result);
	}
	Dictionary ok;
	ok["ok"] = true;
	ok["seq"] = e.seq;
	ok["duplicate"] = false;
	return ok;
}

Dictionary TurnMatch::submit_move(const Variant &p_player, const Dictionary &p_move, const String &p_move_id, int64_t p_expected_seq) {
	Dictionary failure;
	String code;
	String message;
	do {
		if (!started) {
			code = "not_started";
			break;
		}
		if (finished) {
			code = "finished";
			break;
		}
		if (!players.has(p_player)) {
			code = "unknown_player";
			break;
		}
		if (p_move_id.length() > MAX_MOVE_ID_LENGTH) {
			code = "bad_move";
			message = "The move id is too long.";
			break;
		}
		if (!p_move_id.is_empty()) {
			// A move that was already applied (the answer was lost, the player reconnected) is answered again, not repeated.
			Array ids = recent_ids.get(p_player, Array());
			for (const Variant &pair_v : ids) {
				Array pair = pair_v;
				if (pair.size() == 2 && String(pair[0]) == p_move_id) {
					Dictionary dup;
					dup["ok"] = true;
					dup["duplicate"] = true;
					dup["seq"] = pair[1];
					return dup;
				}
			}
		}
		if (p_expected_seq >= 0 && p_expected_seq != (int64_t)log.size()) {
			code = "stale";
			message = "The match has moved on since the player last saw it.";
			break;
		}
		if (!active.has(p_player)) {
			code = "not_your_turn";
			break;
		}
		message = rules->validate_move(state, p_player, p_move.duplicate(true));
		if (!message.is_empty()) {
			code = "invalid";
			break;
		}
	} while (false);
	if (!code.is_empty()) {
		emit_signal(SNAME("move_rejected"), p_player, code, message);
		return _fail(code, message);
	}

	Array events;
	Dictionary move_copy = p_move.duplicate(true);
	Array raw;
	if (!rules->apply_move(state, p_player, move_copy, rng, raw)) {
		return _fail("rules_error", "The rules could not apply the move.");
	}
	Array clean;
	for (const Variant &ev : raw) {
		if (ev.get_type() == Variant::DICTIONARY) {
			clean.push_back(Dictionary(ev).duplicate(true));
		} else {
			WARN_PRINT("TurnMatch: _apply_move() must return an array of dictionaries; one entry was skipped.");
		}
	}
	return _commit("move", p_player, p_move.duplicate(true), p_move_id, clean, _now());
}

void TurnMatch::_do_forfeit(const Variant &p_player, const String &p_reason, double p_now) {
	Dictionary event;
	event["type"] = "forfeit";
	event["player"] = p_player;
	event["reason"] = p_reason;
	Array events;
	events.push_back(event);
	Dictionary move;
	move["reason"] = p_reason;
	finished = true;
	Dictionary r;
	r["forfeit"] = p_player;
	r["reason"] = p_reason;
	result = r;
	_commit("forfeit", p_player, move, String(), events, p_now);
}

Dictionary TurnMatch::forfeit(const Variant &p_player, const String &p_reason) {
	if (!started) {
		return _fail("not_started");
	}
	if (finished) {
		return _fail("finished");
	}
	if (!players.has(p_player)) {
		return _fail("unknown_player");
	}
	_do_forfeit(p_player, p_reason, _now());
	Dictionary ok;
	ok["ok"] = true;
	ok["seq"] = (int64_t)log.size();
	return ok;
}

void TurnMatch::poll() {
	if (!started || finished || turn_time_limit <= 0.0) {
		return;
	}
	const double now = _now();
	for (int guard = 0; guard <= players.size() && !finished; guard++) {
		Variant late;
		bool found = false;
		for (const Variant &p : active) {
			const double deadline = _deadline_of(p);
			if (deadline >= 0.0 && deadline <= now) {
				late = p;
				found = true;
				break;
			}
		}
		if (!found) {
			return;
		}
		emit_signal(SNAME("timed_out"), late);
		Dictionary tm = rules->get_timeout_move(state, late);
		if (!tm.is_empty() && rules->validate_move(state, late, tm.duplicate(true)).is_empty()) {
			Array raw;
			Dictionary move_copy = tm.duplicate(true);
			if (rules->apply_move(state, late, move_copy, rng, raw)) {
				Array clean;
				for (const Variant &ev : raw) {
					if (ev.get_type() == Variant::DICTIONARY) {
						clean.push_back(Dictionary(ev).duplicate(true));
					}
				}
				_commit("timeout_move", late, tm.duplicate(true), String(), clean, now);
				continue;
			}
		}
		_do_forfeit(late, "timeout", now);
	}
}

bool TurnMatch::_filter_event(const Dictionary &p_event, const Variant &p_viewer, Dictionary &r_out) const {
	if (!p_event.has("to")) {
		r_out = p_event.duplicate(true);
		return true;
	}
	const Variant to = p_event["to"];
	bool mine = false;
	if (to.get_type() == Variant::ARRAY) {
		mine = Array(to).has(p_viewer);
	} else {
		mine = to == p_viewer;
	}
	if (mine) {
		r_out = p_event.duplicate(true);
		r_out.erase("to");
		r_out.erase("public");
		return true;
	}
	if (p_event.has("public") && p_event["public"].get_type() == Variant::DICTIONARY) {
		r_out = Dictionary(p_event["public"]).duplicate(true);
		return true;
	}
	return false;
}

Array TurnMatch::get_events_for(const Variant &p_viewer, int64_t p_from_seq) const {
	Array out;
	// The entry with sequence number n sits at index n - 1, so the first one wanted sits at index p_from_seq.
	for (int64_t i = MAX(p_from_seq, (int64_t)0); i < (int64_t)log.size(); i++) {
		const Entry &e = log[i];
		for (const Variant &ev : e.events) {
			Dictionary filtered;
			if (_filter_event(ev, p_viewer, filtered)) {
				filtered["seq"] = e.seq;
				out.push_back(filtered);
			}
		}
	}
	return out;
}

Dictionary TurnMatch::get_view(const Variant &p_viewer) const {
	ERR_FAIL_COND_V(rules.is_null() || !started, Dictionary());
	return rules->get_view(state, p_viewer);
}

Dictionary TurnMatch::get_sync(const Variant &p_viewer, int64_t p_last_seq) const {
	Dictionary d;
	const int64_t n = log.size();
	d["seq"] = n;
	d["finished"] = finished;
	d["result"] = result;
	d["active"] = active.duplicate();
	double left = -1.0;
	if (active.has(p_viewer)) {
		left = get_time_left(p_viewer);
	} else {
		for (const Variant &p : active) {
			const double t = get_time_left(p);
			if (t >= 0.0 && (left < 0.0 || t < left)) {
				left = t;
			}
		}
	}
	d["time_left"] = left;
	d["commitment"] = get_commitment();
	if (finished) {
		d["reveal"] = reveal_seed();
	}
	if (!started) {
		d["mode"] = "view";
		d["view"] = Dictionary();
		return d;
	}
	if (p_last_seq == n) {
		d["mode"] = "current";
	} else if (p_last_seq >= 0 && p_last_seq < n && snapshot_threshold > 0 && n - p_last_seq <= snapshot_threshold) {
		d["mode"] = "events";
		d["from_seq"] = p_last_seq;
		d["events"] = get_events_for(p_viewer, p_last_seq);
	} else {
		d["mode"] = "view";
		d["view"] = get_view(p_viewer);
	}
	return d;
}

Array TurnMatch::get_log() const {
	Array out;
	for (const Entry &e : log) {
		out.push_back(_entry_to_dict(e));
	}
	return out;
}

Dictionary TurnMatch::_entry_to_dict(const Entry &p_entry) const {
	Dictionary d;
	d["seq"] = p_entry.seq;
	d["kind"] = p_entry.kind;
	d["player"] = p_entry.player;
	d["move"] = p_entry.move.duplicate(true);
	d["move_id"] = p_entry.move_id;
	d["events"] = p_entry.events.duplicate(true);
	d["time"] = p_entry.time;
	return d;
}

String TurnMatch::get_commitment() const {
	if (!started) {
		return String();
	}
	return (String::num_uint64(seed) + ":" + salt).sha256_text();
}

Dictionary TurnMatch::reveal_seed() const {
	Dictionary d;
	if (started && finished) {
		d["seed"] = (int64_t)seed;
		d["salt"] = salt;
	}
	return d;
}

bool TurnMatch::verify_commitment(const String &p_commitment, int64_t p_seed, const String &p_salt) {
	return (String::num_uint64((uint64_t)p_seed) + ":" + p_salt).sha256_text() == p_commitment;
}

Array TurnMatch::shuffled(const Array &p_array, const Ref<RandomNumberGenerator> &p_rng) {
	ERR_FAIL_COND_V(p_rng.is_null(), p_array.duplicate());
	// Fisher-Yates from the end. Written out so that the order of draws from the generator never changes.
	Array out = p_array.duplicate();
	for (int i = out.size() - 1; i > 0; i--) {
		const int j = (int)p_rng->randi_range(0, i);
		const Variant tmp = out[i];
		out[i] = out[j];
		out[j] = tmp;
	}
	return out;
}

Dictionary TurnMatch::replay(int64_t p_until_seq) const {
	Dictionary out;
	ERR_FAIL_COND_V_MSG(!started || rules.is_null(), out, "TurnMatch: nothing to replay before start().");
	Ref<RandomNumberGenerator> r;
	r.instantiate();
	r->set_seed(seed);
	Dictionary st;
	if (!rules->setup(players.duplicate(true), options.duplicate(true), r, st)) {
		out["ok"] = false;
		out["error"] = "setup_failed";
		return out;
	}
	const int64_t until = p_until_seq < 0 ? (int64_t)log.size() : MIN(p_until_seq, (int64_t)log.size());
	for (const Entry &e : log) {
		if (e.seq > until) {
			break;
		}
		if (e.kind == "forfeit") {
			continue; // A forfeit changes no game state; it only ends the match.
		}
		String why = rules->validate_move(st, e.player, e.move.duplicate(true));
		Array raw;
		Dictionary move_copy = e.move.duplicate(true);
		if (!why.is_empty() && e.kind == "move") {
			out["ok"] = false;
			out["error"] = vformat("move %d is not valid when replayed: %s", e.seq, why);
			return out;
		}
		rules->apply_move(st, e.player, move_copy, r, raw);
		Array clean;
		for (const Variant &ev : raw) {
			if (ev.get_type() == Variant::DICTIONARY) {
				clean.push_back(Dictionary(ev).duplicate(true));
			}
		}
		if (Variant(clean) != Variant(e.events)) {
			out["ok"] = false;
			out["error"] = vformat("the events of move %d differ when replayed (the rules are not deterministic)", e.seq);
			return out;
		}
	}
	out["ok"] = true;
	out["seq"] = until;
	out["state"] = st;
	out["matches"] = until == (int64_t)log.size() ? Variant(Variant(st) == Variant(state)) : Variant();
	return out;
}

Dictionary TurnMatch::to_dict() const {
	Dictionary d;
	d["format"] = FORMAT_VERSION;
	d["match_id"] = match_id;
	d["turn_time_limit"] = turn_time_limit;
	d["time_bank"] = time_bank;
	d["started"] = started;
	d["finished"] = finished;
	d["players"] = players.duplicate(true);
	d["options"] = options.duplicate(true);
	d["state"] = state.duplicate(true);
	d["result"] = result.duplicate(true);
	d["seed"] = (int64_t)seed;
	d["salt"] = salt;
	d["rng_state"] = (int64_t)(rng.is_valid() ? rng->get_state() : 0);
	Array entries;
	for (const Entry &e : log) {
		entries.push_back(_entry_to_dict(e));
	}
	d["log"] = entries;
	d["turn_started"] = turn_started.duplicate(true);
	d["bank_left"] = bank_left.duplicate(true);
	d["recent_ids"] = recent_ids.duplicate(true);
	return d;
}

Ref<TurnMatch> TurnMatch::from_dict(const Dictionary &p_data, const Ref<TurnRules> &p_rules) {
	ERR_FAIL_COND_V_MSG(p_rules.is_null(), Ref<TurnMatch>(), "TurnMatch.from_dict: the rules are needed.");
	// The data may come from a file the player can edit: check what is used before trusting it.
	static const char *required[] = { "format", "players", "state", "seed", "salt", "rng_state", "log", "started", "finished" };
	for (const char *key : required) {
		ERR_FAIL_COND_V_MSG(!p_data.has(key), Ref<TurnMatch>(), vformat("TurnMatch.from_dict: the data has no '%s'.", key));
	}
	ERR_FAIL_COND_V_MSG(p_data["format"].get_type() != Variant::INT || int(p_data["format"]) != FORMAT_VERSION, Ref<TurnMatch>(), "TurnMatch.from_dict: unknown data format.");
	ERR_FAIL_COND_V_MSG(p_data["players"].get_type() != Variant::ARRAY || p_data["state"].get_type() != Variant::DICTIONARY || p_data["log"].get_type() != Variant::ARRAY, Ref<TurnMatch>(), "TurnMatch.from_dict: the data has wrong types.");
	ERR_FAIL_COND_V_MSG(p_data["seed"].get_type() != Variant::INT || p_data["rng_state"].get_type() != Variant::INT || p_data["salt"].get_type() != Variant::STRING, Ref<TurnMatch>(), "TurnMatch.from_dict: the data has wrong types.");

	Ref<TurnMatch> m;
	m.instantiate();
	m->rules = p_rules;
	m->match_id = p_data.get("match_id", String());
	m->turn_time_limit = MAX(0.0, double(p_data.get("turn_time_limit", 0.0)));
	m->time_bank = MAX(0.0, double(p_data.get("time_bank", 0.0)));
	m->started = p_data["started"];
	m->finished = p_data["finished"];
	m->players = Array(p_data["players"]).duplicate(true);
	m->options = Dictionary(p_data.get("options", Dictionary())).duplicate(true);
	m->state = Dictionary(p_data["state"]).duplicate(true);
	m->result = Dictionary(p_data.get("result", Dictionary())).duplicate(true);
	m->seed = (uint64_t)(int64_t)p_data["seed"];
	m->salt = p_data["salt"];
	m->rng.instantiate();
	m->rng->set_seed(m->seed);
	m->rng->set_state((uint64_t)(int64_t)p_data["rng_state"]);
	m->turn_started = Dictionary(p_data.get("turn_started", Dictionary())).duplicate(true);
	m->bank_left = Dictionary(p_data.get("bank_left", Dictionary())).duplicate(true);
	m->recent_ids = Dictionary(p_data.get("recent_ids", Dictionary())).duplicate(true);
	Array entries = p_data["log"];
	int64_t expected = 1;
	for (const Variant &ev : entries) {
		ERR_FAIL_COND_V_MSG(ev.get_type() != Variant::DICTIONARY, Ref<TurnMatch>(), "TurnMatch.from_dict: a log entry is not a dictionary.");
		Dictionary d = ev;
		ERR_FAIL_COND_V_MSG(!d.has("seq") || !d.has("kind") || !d.has("player") || !d.has("move") || !d.has("events"), Ref<TurnMatch>(), "TurnMatch.from_dict: a log entry is incomplete.");
		ERR_FAIL_COND_V_MSG(d["seq"].get_type() != Variant::INT || int64_t(d["seq"]) != expected, Ref<TurnMatch>(), "TurnMatch.from_dict: the log is not in order.");
		ERR_FAIL_COND_V_MSG(d["kind"].get_type() != Variant::STRING || d["move"].get_type() != Variant::DICTIONARY || d["events"].get_type() != Variant::ARRAY, Ref<TurnMatch>(), "TurnMatch.from_dict: a log entry has wrong types.");
		Entry e;
		e.seq = expected++;
		e.kind = d["kind"];
		e.player = d["player"];
		e.move = Dictionary(d["move"]).duplicate(true);
		e.move_id = d.get("move_id", String());
		e.events = Array(d["events"]).duplicate(true);
		e.time = d.get("time", 0.0);
		m->log.push_back(e);
	}
	m->active.clear();
	if (m->started && !m->finished) {
		Array wanted = m->rules->get_active_players(m->state);
		for (const Variant &p : wanted) {
			if (m->players.has(p) && !m->active.has(p)) {
				m->active.push_back(p);
			}
		}
		// Somebody who is active but has no running clock (older data) starts now.
		for (const Variant &p : m->active) {
			if (!m->turn_started.has(p)) {
				m->turn_started[p] = m->_now();
			}
		}
	}
	return m;
}

void TurnMatch::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_rules", "rules"), &TurnMatch::set_rules);
	ClassDB::bind_method(D_METHOD("get_rules"), &TurnMatch::get_rules);
	ClassDB::bind_method(D_METHOD("set_match_id", "id"), &TurnMatch::set_match_id);
	ClassDB::bind_method(D_METHOD("get_match_id"), &TurnMatch::get_match_id);
	ClassDB::bind_method(D_METHOD("set_turn_time_limit", "seconds"), &TurnMatch::set_turn_time_limit);
	ClassDB::bind_method(D_METHOD("get_turn_time_limit"), &TurnMatch::get_turn_time_limit);
	ClassDB::bind_method(D_METHOD("set_time_bank", "seconds"), &TurnMatch::set_time_bank);
	ClassDB::bind_method(D_METHOD("get_time_bank"), &TurnMatch::get_time_bank);
	ClassDB::bind_method(D_METHOD("set_snapshot_threshold", "events"), &TurnMatch::set_snapshot_threshold);
	ClassDB::bind_method(D_METHOD("get_snapshot_threshold"), &TurnMatch::get_snapshot_threshold);
	ClassDB::bind_method(D_METHOD("set_time_override", "unix_time"), &TurnMatch::set_time_override);

	ClassDB::bind_method(D_METHOD("start", "players", "options", "seed"), &TurnMatch::start, DEFVAL(Dictionary()), DEFVAL(0));
	ClassDB::bind_method(D_METHOD("is_started"), &TurnMatch::is_started);
	ClassDB::bind_method(D_METHOD("is_finished"), &TurnMatch::is_finished);
	ClassDB::bind_method(D_METHOD("get_result"), &TurnMatch::get_result);
	ClassDB::bind_method(D_METHOD("get_players"), &TurnMatch::get_players);
	ClassDB::bind_method(D_METHOD("get_active_players"), &TurnMatch::get_active_players);
	ClassDB::bind_method(D_METHOD("get_seq"), &TurnMatch::get_seq);
	ClassDB::bind_method(D_METHOD("get_state"), &TurnMatch::get_state);

	ClassDB::bind_method(D_METHOD("submit_move", "player", "move", "move_id", "expected_seq"), &TurnMatch::submit_move, DEFVAL(String()), DEFVAL(-1));
	ClassDB::bind_method(D_METHOD("forfeit", "player", "reason"), &TurnMatch::forfeit, DEFVAL("left"));
	ClassDB::bind_method(D_METHOD("poll"), &TurnMatch::poll);

	ClassDB::bind_method(D_METHOD("get_events_for", "viewer", "from_seq"), &TurnMatch::get_events_for, DEFVAL(0));
	ClassDB::bind_method(D_METHOD("get_sync", "viewer", "last_seq"), &TurnMatch::get_sync, DEFVAL(-1));
	ClassDB::bind_method(D_METHOD("get_view", "viewer"), &TurnMatch::get_view);
	ClassDB::bind_method(D_METHOD("get_time_left", "player"), &TurnMatch::get_time_left);
	ClassDB::bind_method(D_METHOD("get_log"), &TurnMatch::get_log);

	ClassDB::bind_method(D_METHOD("get_commitment"), &TurnMatch::get_commitment);
	ClassDB::bind_method(D_METHOD("reveal_seed"), &TurnMatch::reveal_seed);
	ClassDB::bind_static_method("TurnMatch", D_METHOD("verify_commitment", "commitment", "seed", "salt"), &TurnMatch::verify_commitment);
	ClassDB::bind_method(D_METHOD("replay", "until_seq"), &TurnMatch::replay, DEFVAL(-1));
	ClassDB::bind_static_method("TurnMatch", D_METHOD("shuffled", "array", "rng"), &TurnMatch::shuffled);

	ClassDB::bind_method(D_METHOD("to_dict"), &TurnMatch::to_dict);
	ClassDB::bind_static_method("TurnMatch", D_METHOD("from_dict", "data", "rules"), &TurnMatch::from_dict);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "rules", PROPERTY_HINT_RESOURCE_TYPE, "TurnRules", PROPERTY_USAGE_NONE), "set_rules", "get_rules");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "match_id"), "set_match_id", "get_match_id");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "turn_time_limit", PROPERTY_HINT_RANGE, "0,86400,1,or_greater,suffix:s"), "set_turn_time_limit", "get_turn_time_limit");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "time_bank", PROPERTY_HINT_RANGE, "0,86400,1,or_greater,suffix:s"), "set_time_bank", "get_time_bank");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "snapshot_threshold", PROPERTY_HINT_RANGE, "0,1000,1,or_greater"), "set_snapshot_threshold", "get_snapshot_threshold");

	BIND_CONSTANT(SPECTATOR);

	ADD_SIGNAL(MethodInfo("move_applied", PropertyInfo(Variant::INT, "seq"), PropertyInfo(Variant::NIL, "player", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NIL_IS_VARIANT), PropertyInfo(Variant::ARRAY, "events")));
	ADD_SIGNAL(MethodInfo("move_rejected", PropertyInfo(Variant::NIL, "player", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NIL_IS_VARIANT), PropertyInfo(Variant::STRING, "error"), PropertyInfo(Variant::STRING, "message")));
	ADD_SIGNAL(MethodInfo("timed_out", PropertyInfo(Variant::NIL, "player", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NIL_IS_VARIANT)));
	ADD_SIGNAL(MethodInfo("finished", PropertyInfo(Variant::DICTIONARY, "result")));
}
