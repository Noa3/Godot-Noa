extends SceneTree
# Tests of TurnMatch and TurnSession without a network. Run with: run_local.sh GODOT_BINARY
const Duel = preload("duel_rules.gd")
var fails := 0
var checks := 0

func check(cond: bool, what: String) -> void:
	checks += 1
	if not cond:
		fails += 1
		print("FAIL: ", what)

func new_match(options := {}, deal_seed := 0) -> TurnMatch:
	var m := TurnMatch.new()
	m.rules = Duel.new()
	m.start([101, 102], options, deal_seed)
	return m

# Plays a whole game: each player plays the card at the given index of their own view hand.
func play_out(m: TurnMatch, pick := 0) -> void:
	var guard := 0
	while not m.is_finished() and guard < 100:
		guard += 1
		var p = m.get_active_players()[0]
		var hand: Array = m.get_view(p).hand
		var r := m.submit_move(p, {"type": "play", "card": hand[pick % hand.size()]})
		if not r.ok:
			print("unexpected: ", r)
			break

func _initialize() -> void:
	test_basic()
	test_hidden()
	test_idempotent()
	test_timer()
	test_save_restore()
	test_replay()
	test_sync_modes()
	test_session_offline()
	print("checks: %d, failed: %d" % [checks, fails])
	print("RESULT: ", "PASS" if fails == 0 else "FAIL")
	quit(0 if fails == 0 else 1)

func test_basic() -> void:
	var m := new_match()
	check(m.get_active_players() == [101], "player 101 starts")
	check(m.submit_move(102, {"type": "play", "card": 1}).error == "not_your_turn", "wrong player is refused")
	check(m.submit_move(555, {"type": "play", "card": 1}).error == "unknown_player", "stranger is refused")
	var r := m.submit_move(101, {"type": "play", "card": 99})
	check(r.error == "invalid" and r.message == "that card is not in your hand", "card not in hand is refused with the rules' message")
	check(m.get_seq() == 0, "refused moves are not logged")
	play_out(m)
	check(m.is_finished(), "match ends")
	check(m.get_seq() == 20, "ten plays each = 20 moves (%d)" % m.get_seq())
	check(m.get_result().has("score"), "result has a score")
	check(m.submit_move(101, {"type": "play", "card": 1}).error == "finished", "no move after the end")
	check(m.get_active_players().is_empty(), "nobody is active after the end")
	var m2 := new_match({}, 12345)
	var m3 := new_match({}, 12345)
	check(m2.get_view(101).hand == m3.get_view(101).hand and m2.get_view(102).hand == m3.get_view(102).hand, "same seed = same deal")
	var m4 := new_match({}, 54321)
	check(m2.get_view(101).hand != m4.get_view(101).hand or m2.get_view(102).hand != m4.get_view(102).hand, "other seed = other deal")

func test_hidden() -> void:
	var m := new_match()
	var hand0: Array = m.get_view(101).hand
	check(hand0.size() == 3, "hand has 3 cards")
	check(m.get_view(TurnMatch.SPECTATOR).hand.is_empty(), "spectator sees no hand")
	check(not m.get_view(102).has("decks") and not m.get_view(102).has("hands"), "the view carries no deck and no hands")
	m.submit_move(101, {"type": "play", "card": hand0[0]})
	var mine := m.get_events_for(101, 0)
	var theirs := m.get_events_for(102, 0)
	var spec := m.get_events_for(TurnMatch.SPECTATOR, 0)
	check(mine.size() == 2 and mine[1].type == "draw" and mine[1].has("card"), "the drawing player sees the drawn card")
	check(not mine[1].has("to") and not mine[1].has("public"), "routing keys are stripped")
	check(theirs.size() == 2 and theirs[1].type == "draw" and not theirs[1].has("card"), "the opponent sees only that a card was drawn")
	check(spec.size() == 2 and not spec[1].has("card"), "the spectator sees only that a card was drawn")
	check(theirs[0].card == hand0[0] and theirs[0].seq == 1, "the played card is public, and events carry their seq")
	# Nothing in the opponent's whole message may name the drawn card as a card of the drawing player.
	var sync := m.get_sync(102, 0)
	check(not ("hands" in str(sync)) and not ("decks" in str(sync)), "the opponent's sync has no hands or decks")

func test_idempotent() -> void:
	var m := new_match()
	var c: int = m.get_view(101).hand[0]
	var r1 := m.submit_move(101, {"type": "play", "card": c}, "abc", 0)
	check(r1.ok and not r1.duplicate and r1.seq == 1, "first send applies")
	var r2 := m.submit_move(101, {"type": "play", "card": c}, "abc", 0)
	check(r2.ok and r2.duplicate and r2.seq == 1, "the same move id is answered again, not applied again")
	check(m.get_seq() == 1, "log has one entry")
	var r3 := m.submit_move(102, {"type": "play", "card": m.get_view(102).hand[0]}, "x1", 0)
	check(r3.error == "stale", "a move sent against an old state is stale")
	var r4 := m.submit_move(102, {"type": "play", "card": m.get_view(102).hand[0]}, "x2", 1)
	check(r4.ok, "with the right expected seq it works")
	var long_id := "x".repeat(100)
	check(m.submit_move(101, {}, long_id).error == "bad_move", "too long move id")

func test_timer() -> void:
	var m := TurnMatch.new()
	m.rules = Duel.new()
	m.turn_time_limit = 30.0
	m.time_bank = 20.0
	m.set_time_override(1000.0)
	m.start([101, 102])
	check(is_equal_approx(m.get_time_left(101), 50.0), "turn limit plus bank (%f)" % m.get_time_left(101))
	m.set_time_override(1010.0)
	m.poll()
	check(m.get_seq() == 0, "no timeout yet")
	m.set_time_override(1049.0)
	m.poll()
	check(m.get_seq() == 0, "still in time (limit + bank)")
	var timed := [0]
	m.timed_out.connect(func(_p): timed[0] += 1)
	m.set_time_override(1051.0)
	m.poll()
	check(m.get_seq() == 1 and timed[0] == 1, "timeout move is played (seq %d)" % m.get_seq())
	check(m.get_log()[0].kind == "timeout_move", "logged as a timeout move")
	check(m.get_active_players() == [102], "turn passed on")
	check(is_equal_approx(m.get_time_left(102), 50.0), "the opponent starts with a fresh clock (%f)" % m.get_time_left(102))
	# 102 moves after 40 s: 10 s over the limit comes out of the bank (20 -> 10).
	m.set_time_override(1091.0)
	var c: int = m.get_view(102).hand[0]
	m.submit_move(102, {"type": "play", "card": c})
	m.set_time_override(1091.0)
	check(is_equal_approx(m.get_time_left(101), 30.0), "101 has only the turn limit, the bank was used up (%f)" % m.get_time_left(101))
	# 102 used 10 s of the bank.
	m.set_time_override(1100.0)
	m.submit_move(101, {"type": "play", "card": m.get_view(101).hand[0]})
	check(is_equal_approx(m.get_time_left(102), 40.0), "102 has 30 s + 10 s bank (%f)" % m.get_time_left(102))
	# No timeout move: forfeit.
	var f := TurnMatch.new()
	f.rules = Duel.new()
	f.turn_time_limit = 10.0
	f.set_time_override(0.0)
	f.start([101, 102], {"forfeit_on_timeout": true})
	f.set_time_override(11.0)
	f.poll()
	check(f.is_finished() and f.get_result().forfeit == 101 and f.get_result().reason == "timeout", "forfeit on timeout")
	check(f.get_log()[0].kind == "forfeit", "forfeit is a log entry")
	check(f.get_events_for(102, 0)[0].type == "forfeit", "the opponent hears of the forfeit")
	var g := new_match()
	check(g.forfeit(102).ok, "forfeit by a player who is waiting is allowed")
	check(g.is_finished() and g.get_result().forfeit == 102, "forfeit ends the match")

func test_save_restore() -> void:
	var m := new_match({}, 777)
	for i in 6:
		var p = m.get_active_players()[0]
		m.submit_move(p, {"type": "play", "card": m.get_view(p).hand[0]}, "id%d" % i)
	var bytes := var_to_bytes(m.to_dict())
	var restored := TurnMatch.from_dict(bytes_to_var(bytes), Duel.new())
	check(restored != null, "restores")
	check(restored.get_seq() == 6 and restored.get_active_players() == m.get_active_players(), "log and turn survive")
	check(restored.get_view(101) == m.get_view(101), "view survives")
	check(restored.get_commitment() == m.get_commitment(), "commitment survives")
	# The shuffled deck order and the random generator continue exactly.
	play_out(m)
	play_out(restored)
	check(restored.get_result() == m.get_result() and restored.get_seq() == m.get_seq(), "restored match ends the same way")
	check(restored.get_state() == m.get_state(), "same final state")
	# A move id seen before the save is still recognized after it.
	var m2 := new_match({}, 5)
	var c: int = m2.get_view(101).hand[0]
	m2.submit_move(101, {"type": "play", "card": c}, "keep")
	var r2 := TurnMatch.from_dict(m2.to_dict(), Duel.new())
	check(r2.submit_move(101, {"type": "play", "card": c}, "keep").duplicate, "duplicate detection survives a save")
	# Through the save system, if the module is built in.
	if Engine.has_singleton("SaveSystem"):
		var ss = Engine.get_singleton("SaveSystem")
		ss.save_slot("turn_match_test", m2.to_dict())
		var loaded = ss.load_slot("turn_match_test")
		check(loaded.is_ok(), "SaveSystem loads the saved match")
		var r3 := TurnMatch.from_dict(loaded.data, Duel.new())
		check(r3 != null and r3.get_state() == m2.get_state() and r3.get_commitment() == m2.get_commitment(), "match through SaveSystem is the same")
		ss.delete_slot("turn_match_test")
	else:
		print("(SaveSystem not built in; skipped)")
	# Damaged data is refused, not trusted.
	var bad := m2.to_dict()
	bad.log[0].seq = 7
	check(TurnMatch.from_dict(bad, Duel.new()) == null, "a log out of order is refused")
	var bad2 := m2.to_dict()
	bad2.erase("state")
	check(TurnMatch.from_dict(bad2, Duel.new()) == null, "missing state is refused")
	var bad3 := m2.to_dict()
	bad3.state = "nope"
	check(TurnMatch.from_dict(bad3, Duel.new()) == null, "wrong type is refused")
	# Time passes while saved: the deadline is in wall clock time.
	var t := TurnMatch.new()
	t.rules = Duel.new()
	t.turn_time_limit = 3600.0
	t.set_time_override(5000.0)
	t.start([101, 102])
	var tr := TurnMatch.from_dict(t.to_dict(), Duel.new())
	tr.set_time_override(5000.0 + 3601.0)
	tr.poll()
	check(tr.get_seq() == 1 and tr.get_log()[0].kind == "timeout_move", "a match restored after the deadline times out at once")

func test_replay() -> void:
	var m := new_match()
	play_out(m)
	var r := m.replay()
	check(r.ok and r.matches, "replay of a finished match matches (%s)" % str(r.get("error", "")))
	var half := m.replay(10)
	check(half.ok and half.seq == 10 and half.state.turn == 10, "replay up to move 10")
	check(m.reveal_seed().has("seed"), "seed is revealed after the end")
	var rv := m.reveal_seed()
	check(TurnMatch.verify_commitment(m.get_commitment(), rv.seed, rv.salt), "commitment matches the revealed seed")
	check(not TurnMatch.verify_commitment(m.get_commitment(), rv.seed + 1, rv.salt), "another seed does not match")
	var live := new_match()
	check(live.reveal_seed().is_empty(), "no reveal while running")
	# Tampering: change a card in the log, or a hidden card in the state.
	var d := m.to_dict()
	d.log[2].move.card = d.log[2].move.card + 100
	var tampered := TurnMatch.from_dict(d, Duel.new())
	var tr := tampered.replay()
	check(not tr.ok, "a changed move is found by replay (%s)" % str(tr.get("error", "")))
	var d2 := m.to_dict()
	d2.state.score[101] += 5
	var tr2 := TurnMatch.from_dict(d2, Duel.new()).replay()
	check(tr2.ok and not tr2.matches, "a changed state does not match the replay")
	# A client can rebuild the game from public data and the revealed seed.
	var audit := TurnMatch.new()
	audit.rules = Duel.new()
	audit.start([101, 102], {}, rv.seed)
	for e in m.get_events_for(TurnMatch.SPECTATOR, 0):
		if e.type == "play":
			audit.submit_move(e.player, {"type": "play", "card": e.card})
	check(audit.is_finished() and audit.get_result() == m.get_result(), "public plays + revealed seed rebuild the same result")

func test_sync_modes() -> void:
	var m := new_match()
	for i in 4:
		var p = m.get_active_players()[0]
		m.submit_move(p, {"type": "play", "card": m.get_view(p).hand[0]})
	check(m.get_sync(101, 4).mode == "current", "up to date")
	var s := m.get_sync(101, 2)
	check(s.mode == "events" and s.events.size() == 4 and s.from_seq == 2, "two moves behind = their events (%d)" % s.events.size())
	check(m.get_sync(101, -1).mode == "view", "new client gets the view")
	check(m.get_sync(101, 99).mode == "view", "a client claiming the future gets the view")
	m.snapshot_threshold = 1
	check(m.get_sync(101, 2).mode == "view", "too far behind gets the view")
	m.snapshot_threshold = 0
	check(m.get_sync(101, 3).mode == "view", "threshold 0 = always view")
	# Size of what travels.
	m.snapshot_threshold = 40
	var one := var_to_bytes(m.get_sync(101, 3)).size()
	var full := var_to_bytes(m.get_sync(101, -1)).size()
	print("bytes: one move update %d, full view %d" % [one, full])
	check(one > 0 and full > 0, "sizes")

func test_session_offline() -> void:
	# Hot seat or bot play with the same node: no peer, the player sits on the host.
	var s := TurnSession.new()
	s.name = "TurnSession"
	root.add_child(s)
	var m := TurnMatch.new()
	m.rules = Duel.new()
	m.start([1, 2])
	var got := {"events": 0, "synced": 0, "turns": 0, "acc": 0, "rej": 0, "done": 0}
	s.events_received.connect(func(ev, _seq): got.events += ev.size())
	s.synced.connect(func(_v, _seq): got.synced += 1)
	s.turn_changed.connect(func(_a, _t): got.turns += 1)
	s.move_accepted.connect(func(_id, _seq): got.acc += 1)
	s.move_rejected.connect(func(_id, _e, _m): got.rej += 1)
	s.match_finished.connect(func(_r): got.done += 1)
	s.host_match(m)
	s.join()
	check(s.is_joined_to_match() and got.synced == 1 and s.get_viewer() == 1, "host seat joined with a view")
	check(s.is_my_turn(), "host seat is first")
	check(s.get_view().hand.size() == 3, "own hand in the view")
	s.submit_move({"type": "play", "card": 99})
	check(got.rej == 1 and s.get_pending_count() == 0, "an invalid move comes back as rejected")
	s.submit_move({"type": "play", "card": s.get_view().hand[0]})
	check(got.acc == 1 and got.events == 2 and s.get_last_seq() == 1, "accepted, own events arrive (acc %d, events %d, seq %d)" % [got.acc, got.events, s.get_last_seq()])
	check(not s.is_my_turn(), "turn passed to the bot")
	# The bot (player 2) plays through the match object directly.
	var c: int = m.get_view(2).hand[0]
	m.submit_move(2, {"type": "play", "card": c})
	check(s.get_last_seq() == 2 and got.events >= 3, "moves of others arrive as events")
	while not m.is_finished():
		var p = m.get_active_players()[0]
		m.submit_move(p, {"type": "play", "card": m.get_view(p).hand[0]})
	check(got.done == 1 and s.is_finished() and s.get_revealed_seed().has("seed"), "finish and revealed seed arrive once")
	check(TurnMatch.verify_commitment(s.get_commitment() if s.get_commitment() != "" else m.get_commitment(), s.get_revealed_seed().seed, s.get_revealed_seed().salt), "the revealed seed fits the commitment")
