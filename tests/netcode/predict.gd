extends SceneTree
# NetPredictor test, one process: --role=server|client.
# Arguments after "--": --role= --port= --latency= --jitter= --loss= --seconds= --out= --predict=0|1
# The player (owner: the client) moves along a path made of its inputs. At 5 s the server pushes it by 3 units, at 8 s by 60
# units (something the client could not know). The log has the tick and position of every tick the player was simulated.

var args := {}
var role := "server"
var seconds := 14.0
var clock: NetClock
var player: Node2D
var pred: NetPredictor
var out: FileAccess
var start_wall := 0.0
var sim: NetSimulatedPeer
var pushed1 := false
var pushed2 := false

func _initialize():
	for a in OS.get_cmdline_user_args():
		var kv = a.trim_prefix("--").split("=")
		args[kv[0]] = kv[1] if kv.size() > 1 else "1"
	role = args.get("role", "server")
	seconds = float(args.get("seconds", "14"))
	Engine.max_fps = 60
	Engine.physics_ticks_per_second = 60
	var game := Node.new()
	game.name = "Game"
	root.add_child(game)
	clock = NetClock.new()
	clock.name = "NetClock"
	clock.tick_rate = 60
	clock.lead_ticks = -1
	game.add_child(clock)
	player = Node2D.new()
	player.name = "Player"
	player.set_script(load("res://player.gd"))
	player.clock = clock
	game.add_child(player)
	var visual := Node2D.new()
	visual.name = "Visual"
	player.add_child(visual)
	pred = NetPredictor.new()
	pred.name = "Pred"
	pred.state_properties = PackedStringArray(["position", "velocity"])
	pred.visual_path = NodePath("../Visual")
	pred.owner_peer = 0
	player.pred = pred
	player.old_labels = args.has("oldlabels")
	# Nobody plays the character before the client has joined: the predictor sleeps until then (otherwise the
	# server would move the character on its own and the client would start from another place).
	pred.process_mode = Node.PROCESS_MODE_DISABLED
	player.add_child(pred)
	out = FileAccess.open(args.get("out", "/tmp/predict_%s.log" % role), FileAccess.WRITE)
	player.log_file = out

	var enet := ENetMultiplayerPeer.new()
	var port := int(args.get("port", "27015"))
	if role == "server":
		enet.create_server(port, 4)
	else:
		enet.create_client("127.0.0.1", port)
	var peer: MultiplayerPeer = enet
	if float(args.get("latency", "0")) > 0.0 or float(args.get("loss", "0")) > 0.0:
		sim = NetSimulatedPeer.new()
		sim.peer = enet
		sim.latency = float(args.get("latency", "0"))
		sim.jitter = float(args.get("jitter", "0"))
		sim.loss = float(args.get("loss", "0"))
		sim.set_random_seed(7 if role == "server" else 11)
		peer = sim
	get_multiplayer().multiplayer_peer = peer
	# The first client that connects plays the character.
	if role == "server":
		get_multiplayer().peer_connected.connect(func(id):
			pred.owner_peer = id
			player.position = Vector2.ZERO
			player.velocity = Vector2.ZERO
			pred.process_mode = Node.PROCESS_MODE_INHERIT)
	get_multiplayer().connected_to_server.connect(func():
		pred.owner_peer = get_multiplayer().get_unique_id()
		pred.process_mode = Node.PROCESS_MODE_INHERIT)
	start_wall = Time.get_unix_time_from_system()

var physics_frames := 0
func _physics_process(_delta):
	physics_frames += 1
	# --stall=MS: the server frame takes that long about once a second (a busy machine); several ticks are then played in one frame.
	if role == "server" and args.has("stall") and physics_frames % 61 == 0:
		OS.delay_msec(int(args.stall))
	var el := Time.get_unix_time_from_system() - start_wall
	if role == "server":
		if not pushed1 and el > 5.0:
			pushed1 = true
			player.position += Vector2(3, 0)
		if not pushed2 and el > 8.0:
			pushed2 = true
			player.position += Vector2(60, 0)
	return false

var last_print := 0.0
func _process(_delta):
	var nowp := Time.get_unix_time_from_system() - start_wall
	if nowp - last_print >= 1.0:
		last_print = nowp
		var s := pred.get_statistics()
		print(role, " t=", int(nowp), " missed=", s.missed_inputs, " late=", s.late_inputs, " corr=", s.corrections, " checked=", s.checked, " lead_adj=", clock.lead_adjust)
	if Time.get_unix_time_from_system() - start_wall > seconds:
		print(role, " stats ", pred.get_statistics(), " lead_adjust=", clock.lead_adjust, " rtt=", snappedf(clock.get_rtt(), 0.001))
		out.flush()
		quit()
	return false
