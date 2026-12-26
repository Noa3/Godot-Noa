/**************************************************************************/
/*  net_rollback.h                                                        */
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
#include "core/templates/hash_set.h"
#include "core/templates/local_vector.h"
#include "scene/main/node.h"

// Rollback netcode for games that need every player to see the same exact game without waiting for the network, such
// as fighting games.
//
// Every computer runs the whole game. A player's own input is used at once (after a small fixed input delay), the
// inputs of the others are guessed (the same as their last one). When the real input of another player arrives and
// differs from the guess, the game goes back to the frame where it was wrong and plays the frames up to now again with
// the right inputs; the player sees at most a small jump. Nothing but the inputs travels. Because no server decides, this
// needs a game that is deterministic: the same state and the same inputs must give the same next state on every computer.
//
// The game gives its node (the parent of the NetRollback by default) four functions:
//   _net_gather_input() -> Dictionary        what the local player does now
//   _net_advance(inputs: Dictionary, delta)  one frame of the whole game; inputs is { peer_id: Dictionary }
//   _net_save_state() -> Variant             everything that matters for the game, as plain data
//   _net_load_state(state: Variant)          the reverse
class NetRollback : public Node {
	GDCLASS(NetRollback, Node);

	static constexpr int INPUTS_PER_PACKET = 8;
	static constexpr int MAX_FRAMES_AHEAD = 600;

	struct PlayerData {
		int id = 0;
		HashMap<int64_t, Array> inputs; // Real inputs by frame.
		int64_t contiguous = -1; // All frames up to this one are known.
		int64_t highest = -1;
	};

	struct FrameRecord {
		Variant state; // The game at the start of the frame.
		HashMap<int, Array> used; // The inputs the frame was played with.
	};

	NodePath target_path = NodePath("..");
	int input_delay = 2;
	int max_rollback_frames = 8;
	int checksum_interval = 60;
	double input_range = 1.0;

	bool running = false;
	int64_t start_tick = 0;
	int64_t frame = 0; // The next frame to play.
	int self_id = 0;
	LocalVector<int> player_ids;
	HashMap<int, PlayerData> players;
	HashMap<int64_t, FrameRecord> frames;
	Ref<NetStateSchema> input_schema;
	Array blank_input;
	int64_t rollback_from = -1; // Earliest frame whose guess turned out wrong, or -1.
	int64_t next_check_frame = 0;
	HashMap<int64_t, int64_t> local_hashes;
	HashMap<int64_t, int64_t> remote_hashes;
	bool stalled = false;
	HashSet<int> dropped;

	int64_t stat_rollbacks = 0;
	int64_t stat_resimulated = 0;
	int64_t stat_max_depth = 0;
	int64_t stat_stalled_frames = 0;
	int64_t stat_desyncs = 0;
	int64_t stat_rejected = 0;

	Node *_get_target() const;
	bool _ensure_schema();
	Array _gather_local();
	Array _input_for(int p_player, int64_t p_frame) const;
	Dictionary _inputs_to_dictionary(const HashMap<int, Array> &p_inputs) const;
	void _play_frame(int64_t p_frame, bool p_record_state);
	void _roll_back();
	void _send_inputs();
	void _prune();
	void _check_desync();
	int64_t _hash_state(const Variant &p_state) const;
	int64_t _min_contiguous() const;
	void _step();

	void _net_start(int64_t p_start_tick, const PackedInt32Array &p_players);
	void _net_input(const PackedByteArray &p_packet);
	void _net_check(int64_t p_frame, int64_t p_hash);

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	void set_target_path(const NodePath &p_path) { target_path = p_path; }
	NodePath get_target_path() const { return target_path; }
	void set_input_delay(int p_frames) { input_delay = CLAMP(p_frames, 0, 20); }
	int get_input_delay() const { return input_delay; }
	void set_max_rollback_frames(int p_frames) { max_rollback_frames = CLAMP(p_frames, 1, 60); }
	int get_max_rollback_frames() const { return max_rollback_frames; }
	void set_checksum_interval(int p_frames) { checksum_interval = CLAMP(p_frames, 0, 3600); }
	int get_checksum_interval() const { return checksum_interval; }
	void set_input_range(double p_range) { input_range = MAX(0.001, p_range); }
	double get_input_range() const { return input_range; }

	void start(double p_delay = 0.5);
	void stop();
	bool is_running() const { return running; }
	int64_t get_frame() const { return frame; }
	int64_t get_confirmed_frame() const { return running ? _min_contiguous() : -1; }
	bool is_stalled() const { return stalled; }
	PackedInt32Array get_players() const;
	Dictionary get_statistics() const;

	NetRollback();
};
