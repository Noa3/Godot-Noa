extends SceneTree
# Server and clients of a DuelRules match over ENet (run_net.sh starts one server and four clients).
# Roles: --role=server|alice|bob|watch|mallory, --port=
# alice: sends invalid moves and a flood at the start, then plays; loses the connection on her turn and has a move
#        waiting while offline (resent after rejoining). bob: sends a move out of turn, drops out right after one
#        of his moves and catches up with the events he missed. watch: spectator; checks that nothing hidden reaches
#        him, then rebuilds the match from public plays and the revealed seed. mallory: must be refused.
const Duel = preload("duel_rules.gd")
var role := "server"
var port := 27999
var session: TurnSession
var match_: TurnMatch
var t0 := 0
var hand: Array = []
var events_seen := 0
var rejects := {}
var offline_until := 0
var dropped := false
var queued_offline := false
var all_events: Array = []
var verdicts: Array = []
var done_at := 0
var quit_at := 0
var flooded := false
var play_after := 0
var out_of_turn_sent := false

func ms() -> int:
	return Time.get_ticks_msec() - t0

func say(s: String) -> void:
	if OS.get_environment("TM_DEBUG") != "":
		printerr("%s %d: %s" % [role, ms(), s])
	else:
		print("%s: %s" % [role, s])

func fail(s: String) -> void:
	verdicts.append(s)
	say("FAIL " + s)

func _initialize() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--role="):
			role = a.trim_prefix("--role=")
		elif a.begins_with("--port="):
			port = int(a.trim_prefix("--port="))
	t0 = Time.get_ticks_msec()
	var game := Node.new()
	game.name = "Game"
	root.add_child(game)
	session = TurnSession.new()
	session.name = "TurnSession"
	game.add_child(session)
	if role == "server":
		var e := ENetMultiplayerPeer.new()
		e.set_bind_ip("127.0.0.1") # the test server must not be reachable from other machines
		e.create_server(port, 8)
		get_multiplayer().multiplayer_peer = e
		match_ = TurnMatch.new()
		match_.rules = Duel.new()
		match_.start(["alice", "bob"])
		session.allow_spectators = true
		session.join_authorizer = func(_peer, cred):
			var n = cred.get("name", "")
			if n == "alice" or n == "bob":
				return n
			if n == "watch":
				return TurnMatch.SPECTATOR
			return null
		session.host_match(match_)
		if OS.get_environment("TM_DEBUG") != "":
			session.peer_joined.connect(func(p, v): say("peer_joined %d as %s" % [p, str(v)]))
			session.peer_left.connect(func(p, v): say("peer_left %d as %s" % [p, str(v)]))
		match_.finished.connect(func(r): say("match finished %s" % str(r)); done_at = ms())
	else:
		connect_to_server()
		session.events_received.connect(_on_events)
		session.synced.connect(func(v, _s): hand = v.hand.duplicate())
		session.move_rejected.connect(func(_id, e, _m): rejects[e] = rejects.get(e, 0) + 1)
		session.match_finished.connect(func(r): say("finished %s" % str(r)); done_at = ms())
		session.join_denied.connect(func(r): say("denied (%s)" % r); verdicts.append("denied:" + r))
		session.join({"name": role})

func connect_to_server() -> void:
	var e := ENetMultiplayerPeer.new()
	e.create_client("127.0.0.1", port)
	get_multiplayer().multiplayer_peer = e

func _on_events(events: Array, _seq: int) -> void:
	for e in events:
		events_seen += 1
		all_events.append(e)
		if e.type == "draw" and e.player == role and e.has("card"):
			hand.append(e.card)
		elif e.type == "draw" and e.player != role and e.has("card"):
			fail("saw a card that was drawn by the other player")
		elif e.type == "play" and e.player == role:
			hand.erase(e.card)

func _process(_delta: float) -> bool:
	if ms() > 40000:
		say("TIMEOUT")
		quit(1)
		return true
	if quit_at > 0 and ms() >= quit_at:
		finish()
		return true
	if done_at > 0 and quit_at == 0:
		# The clients leave one after the other: when several peers vanish in the same moment, the engine's multiplayer
		# server tells peers that are already gone about it and prints "Unable to send packet" (upstream behavior).
		var after := {"server": 5500, "alice": 600, "bob": 1800, "watch": 3000, "mallory": 0}
		quit_at = done_at + after.get(role, 800)
	if role == "server" or role == "mallory":
		if role == "mallory" and verdicts.size() > 0 and ms() > 6000:
			# She stays a while: a peer that vanishes while others are still joining makes the engine's multiplayer
			# server print "Unable to send packet" now and then (upstream behaviour, not this module).
			say("PASS" if verdicts[0] == "denied:denied" else "FAIL " + str(verdicts))
			quit()
			return true
		return false
	if offline_until > 0:
		if ms() >= offline_until:
			offline_until = 0
			connect_to_server()
			say("reconnecting as a new peer")
		return false
	if not session.is_joined_to_match():
		return false
	if role == "alice" and not flooded:
		flooded = true
		for i in 16:
			session.submit_move({"type": "play", "card": 999})
		play_after = ms() + 2500 # the burst allowance needs time to refill
		return false
	if ms() < play_after:
		return false
	if role == "bob" and not out_of_turn_sent and not session.is_my_turn():
		out_of_turn_sent = true
		session.submit_move({"type": "play", "card": hand[0]})
	if role == "watch":
		return false
	if session.is_finished() or hand.is_empty():
		return false
	if role == "bob" and bob_moved and not dropped and session.get_pending_count() == 0 and not session.is_my_turn() and session.get_last_seq() >= 9:
		dropped = true
		say("drops out right after his move (seq %d)" % session.get_last_seq())
		get_multiplayer().multiplayer_peer = null
		offline_until = ms() + 1500
		return false
	if session.is_my_turn() and session.get_pending_count() == 0:
		if role == "alice" and not dropped and session.get_last_seq() >= 6:
			dropped = true
			say("drops out on her turn (seq %d) with a move waiting" % session.get_last_seq())
			get_multiplayer().multiplayer_peer = null
			session.submit_move({"type": "play", "card": hand[0]})
			offline_until = ms() + 1500
			return false
		session.submit_move({"type": "play", "card": hand[0]})
		bob_moved = true
	return false

var bob_moved := false

func finish() -> void:
	if role == "server":
		say("PASS" if match_.is_finished() else "FAIL not finished")
		quit()
		return
	if not session.is_finished():
		fail("the match did not finish for this client")
	if role == "alice":
		if rejects.get("invalid", 0) < 1:
			fail("no 'invalid' rejection seen")
		if rejects.get("too_fast", 0) < 1:
			fail("the flood was not slowed down (%s)" % str(rejects))
		say("rejections: %s" % str(rejects))
	if role == "bob":
		if rejects.get("not_your_turn", 0) < 1:
			fail("no 'not_your_turn' rejection seen (%s)" % str(rejects))
	if role == "watch":
		var rv := session.get_revealed_seed()
		if rv.is_empty() or not TurnMatch.verify_commitment(session.get_commitment(), rv.seed, rv.salt):
			fail("the revealed seed does not fit the commitment")
		else:
			var audit := TurnMatch.new()
			audit.rules = Duel.new()
			audit.start(["alice", "bob"], {}, rv.seed)
			for e in all_events:
				if e.type == "play":
					audit.submit_move(e.player, {"type": "play", "card": e.card})
			if not audit.is_finished() or audit.get_result() != session.get_result():
				fail("rebuilding the match from public plays gave another result")
			else:
				say("audit ok (%d public events, rebuilt result equals)" % all_events.size())
		for e in all_events:
			if e.has("card") and e.type != "play":
				fail("a hidden card reached the spectator")
	say("PASS" if verdicts.is_empty() else "FAIL " + str(verdicts))
	quit(0 if verdicts.is_empty() else 1)
